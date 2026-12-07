<#
.SYNOPSIS
    Write the golden save and settings files of one commit's versions, with that commit's own code (M30).
.DESCRIPTION
    A golden file is a save or settings file written by an older build of the game and kept in
    Source\Aquaria\Private\Tests\Fixtures (Saves\save_vNN.json, Settings\settings_vNN.json).
    Aquaria.Save.GoldenFiles and Aquaria.Settings.GoldenFiles read each one with today's code.
    When a version changes, commit the change, run this with -Commit HEAD (and -What for the kind
    that changed) and commit the file it adds. Docs\TECHNICAL_ARCHITECTURE.md, "Golden files",
    lists the commits that wrote the files there.

    It makes a git worktree of -Commit in a short folder (-WorkDir, under %TEMP% by default) and
    appends the writers in Scripts\Golden to that worktree's tests:
      Save:     GoldenSaveWriter.inc to AquariaSaveTests.cpp (saves exist since M4). It writes
                that version's test save (AquariaSaveTests::MakeSave) through its codec and storage.
      Settings: GoldenSettingsWriter.inc to AquariaSettingsTests.cpp (settings exist since M24). It
                writes the settings with each one stepped from its default, as its game writes them.
    Then it builds the worktree's editor with that commit's own Scripts\Build.ps1 and runs the
    writers with its own Scripts\RunTests.ps1.

    It never replaces a golden file. One that exists is kept and compared: the same bytes are
    reported as unchanged; different ones (another commit of the same version wrote it, with other
    test data) are reported and kept, and the files still missing are written all the same. It
    removes the worktree and its output folder afterwards (only a worktree it made, or reused after
    checking it is this commit's) unless -Keep. A worktree's first build compiles the game's modules from nothing: two
    minutes or more. Do not build or run the editor in the repository while it runs.
.EXAMPLE
    .\Scripts\MakeGoldenFiles.ps1 -Commit 518d90e
.EXAMPLE
    .\Scripts\MakeGoldenFiles.ps1 -Commit 790a6f3 -What Settings
#>
param(
    [Parameter(Mandatory = $true)]
    [string]$Commit,
    [ValidateSet('Save', 'Settings')]
    [string[]]$What = @('Save', 'Settings'),
    [string]$WorkDir = (Join-Path $env:TEMP 'aquaria-golden'),
    [switch]$Keep,
    [string]$EngineDir
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Common.ps1')

$root = Split-Path (Get-AquariaProjectFile)
$fixtures = Join-Path $root 'Source\Aquaria\Private\Tests\Fixtures'

# Runs a native program, its stderr taken as text: Windows PowerShell would make the first stderr
# line (git's progress, for one) a terminating error under 'Stop'. $LASTEXITCODE is the program's.
function Invoke-Native([scriptblock]$Command) {
    $previous = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try { & $Command 2>&1 | ForEach-Object { "$_" } }
    finally { $ErrorActionPreference = $previous }
}

$sha = Invoke-Native { git -C $root rev-parse --short=7 "$Commit^{commit}" }
if ($LASTEXITCODE -ne 0 -or -not $sha) {
    throw "$Commit is not a commit of this repository."
}
$sha = "$sha".Trim()

# What each kind needs: the header that holds its version, the test file its writer joins, the
# writer, the file the writer writes and the folder and name of its golden file.
$kinds = @{
    Save     = @{ Header = 'Source/Aquaria/Public/Save/AquariaSaveCodec.h'; Pattern = 'CurrentSchemaVersion\s*=\s*(\d+)'; Tests = 'Source\Aquaria\Private\Tests\AquariaSaveTests.cpp'
                  Writer = 'GoldenSaveWriter.inc'; Marker = 'AQUARIA golden save writer'; Output = 'golden.json'; Folder = 'Saves'; Name = 'save_v{0:D2}.json'; Since = 'M4 (518d90e)' }
    Settings = @{ Header = 'Source/Aquaria/Public/Settings/AquariaSettings.h'; Pattern = 'inline constexpr int32 SchemaVersion\s*=\s*(\d+)'; Tests = 'Source\Aquaria\Private\Tests\AquariaSettingsTests.cpp'
                  Writer = 'GoldenSettingsWriter.inc'; Marker = 'AQUARIA golden settings writer'; Output = 'settings.json'; Folder = 'Settings'; Name = 'settings_v{0:D2}.json'; Since = 'M24 (1ae87f5)' }
}
$jobs = @()
foreach ($kind in $What) {
    $spec = $kinds[$kind]
    $header = Invoke-Native { git -C $root show "${sha}:$($spec.Header)" }
    $match = [regex]::Match(($header -join "`n"), $spec.Pattern)
    if ($LASTEXITCODE -ne 0 -or -not $match.Success) {
        throw "Commit $sha has no $kind version ($($spec.Header)): it began in $($spec.Since)."
    }
    $version = [int]$match.Groups[1].Value
    $golden = Join-Path (Join-Path $fixtures $spec.Folder) ($spec.Name -f $version)
    Write-Host "Commit $sha writes $kind version $version; its golden file: $golden"
    $jobs += @{ Kind = $kind; Spec = $spec; Version = $version; Golden = $golden }
}

# One absolute folder for git, PowerShell and .NET alike (they resolve a relative one differently).
if (-not [System.IO.Path]::IsPathRooted($WorkDir)) {
    $WorkDir = Join-Path (Get-Location).Path $WorkDir
}
$WorkDir = [System.IO.Path]::GetFullPath($WorkDir)
$tree = Join-Path $WorkDir $sha
$out = Join-Path $WorkDir "$sha-out"
# Set once the worktree is known to be this run's to remove: made here, or checked to be this commit's.
$ownsTree = $false
try {
    if (Test-Path -LiteralPath $tree) {
        # A worktree kept from an earlier run (-Keep) is reused if it is this commit's, clean.
        $head = Invoke-Native { git -C $tree rev-parse --short=7 HEAD }
        if ($LASTEXITCODE -ne 0 -or "$head".Trim() -ne $sha) {
            throw "$tree exists and is not a worktree of $sha; remove it or choose another -WorkDir."
        }
        $ownsTree = $true
        Write-Host "Reusing the worktree in $tree"
    }
    else {
        New-Item -ItemType Directory -Force -Path $WorkDir | Out-Null
        Invoke-Native { git -C $root worktree add --detach $tree $sha } | ForEach-Object { Write-Host "  $_" }
        if ($LASTEXITCODE -ne 0) { throw "git worktree add failed for $sha." }
        $ownsTree = $true
    }

    $utf8 = New-Object System.Text.UTF8Encoding($false)
    foreach ($job in $jobs) {
        # The commit's own test file, then today's writer: a reused worktree may hold an older one.
        $testsPath = $job.Spec.Tests -replace '\\', '/'
        Invoke-Native { git -C $tree checkout -- $testsPath } | ForEach-Object { Write-Host "  $_" }
        if ($LASTEXITCODE -ne 0) { throw "Could not restore $testsPath in $tree." }
        $tests = Join-Path $tree $job.Spec.Tests
        [System.IO.File]::AppendAllText($tests, [System.IO.File]::ReadAllText((Join-Path $PSScriptRoot "Golden\$($job.Spec.Writer)")), $utf8)
    }

    Write-Host "Building $sha's editor (its own Scripts\Build.ps1)"
    $buildArgs = @('-ExecutionPolicy', 'Bypass', '-File', (Join-Path $tree 'Scripts\Build.ps1'))
    if ($EngineDir) { $buildArgs += @('-EngineDir', $EngineDir) }
    Invoke-Native { powershell @buildArgs } | Select-String -Pattern 'error|Result:' | ForEach-Object { Write-Host "  $($_.Line)" }
    if ($LASTEXITCODE -ne 0) { throw "The build of $sha failed." }

    if (Test-Path -LiteralPath $out) {
        Remove-Item -LiteralPath $out -Recurse -Force
    }
    New-Item -ItemType Directory -Force -Path $out | Out-Null
    $filter = if ($jobs.Count -eq 1) { "Aquaria.GoldenWriter.$($jobs[0].Kind)" } else { 'Aquaria.GoldenWriter' }
    Write-Host "Writing (its own Scripts\RunTests.ps1 -Filter $filter)"
    $env:AQUARIA_GOLDEN_OUT = $out
    try {
        $testArgs = @('-ExecutionPolicy', 'Bypass', '-File', (Join-Path $tree 'Scripts\RunTests.ps1'), '-Filter', $filter)
        if ($EngineDir) { $testArgs += @('-EngineDir', $EngineDir) }
        Invoke-Native { powershell @testArgs } | Select-String -Pattern 'Tests run:|FAIL' | ForEach-Object { Write-Host "  $($_.Line)" }
        $testExit = $LASTEXITCODE
    }
    finally {
        Remove-Item Env:\AQUARIA_GOLDEN_OUT -ErrorAction SilentlyContinue
    }
    if ($testExit -ne 0) {
        throw "The writers failed (exit code $testExit; see $tree\Saved\Logs\RunTests.log; -Keep keeps it)."
    }

    $missing = @()
    foreach ($job in $jobs) {
        $written = Join-Path $out $job.Spec.Output
        if (-not (Test-Path -LiteralPath $written)) {
            $missing += "the $($job.Kind) writer wrote no $written"
            continue
        }
        $bytes = [System.IO.File]::ReadAllBytes($written)
        if (Test-Path -LiteralPath $job.Golden) {
            if ([System.Linq.Enumerable]::SequenceEqual([byte[]][System.IO.File]::ReadAllBytes($job.Golden), [byte[]]$bytes)) {
                Write-Host "OK: $($job.Golden) is unchanged."
            }
            else {
                # Kept: a golden file never changes. Another commit of this version wrote it, with
                # other test data (the format is the version's); -Keep keeps this one to compare.
                Write-Host "Kept: $($job.Golden), which $sha writes differently (other test data, the same version $($job.Version)); it is not replaced."
            }
        }
        else {
            New-Item -ItemType Directory -Force -Path (Split-Path $job.Golden) | Out-Null
            [System.IO.File]::WriteAllBytes($job.Golden, $bytes)
            Write-Host ("OK: wrote {0} ({1:N0} bytes)." -f $job.Golden, $bytes.Length)
        }
    }
    if ($missing.Count -gt 0) {
        throw "FAILED: $($missing -join '; ')."
    }
}
finally {
    if (-not $Keep -and $ownsTree) {
        if (Test-Path -LiteralPath $tree) {
            # git removes only a worktree of this repository, its build output included.
            Invoke-Native { git -C $root worktree remove --force $tree } | ForEach-Object { Write-Host "  $_" }
            if ($LASTEXITCODE -ne 0) { Write-Host "  Could not remove the worktree $tree; remove it with: git worktree remove --force `"$tree`"" }
        }
    }
    if (-not $Keep -and (Test-Path -LiteralPath $out)) {
        Remove-Item -LiteralPath $out -Recurse -Force -ErrorAction SilentlyContinue
    }
}
