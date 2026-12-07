<#
.SYNOPSIS
    Check the packages a release is made from (M36), and with -Zip make the release archive.
.DESCRIPTION
    Reads the Development and Shipping packages that Scripts\Package.ps1 made (by default in
    Saved\Packaged\Development and Saved\Packaged\Shipping; -Development and -Shipping take the
    -Out given to it) and checks each:
      - package.json: Package.ps1 made it from the commit checked out now, with no uncommitted
        changes, at the version in Config\DefaultGame.ini;
      - both executables (the starter Aquaria.exe and the game's own) carry the project's name,
        version, company and copyright, and every image of Build\Windows\Application.ico;
      - the player guide beside the game is Docs\PLAYER_GUIDE.md, byte for byte; the Visual C++
        runtime's installer and the effect materials are in it;
      - Shipping: no .pdb in the package, and its symbols kept beside it (Symbols);
      - it runs (Scripts\SmokeTest.ps1, 60 s; -SkipSmokeTest leaves this out). The Development
        game's log must give the version and find the guide beside the game. A Shipping game
        writes no log, and keeps what it writes in %LOCALAPPDATA%\Aquaria\Saved.
    It also checks the working tree: no uncommitted changes and no untracked files (ignored ones,
    such as Saved, do not count).

    -AllowUncommitted reports uncommitted changes, in the tree or in a package's build, as warnings,
    not failures: for trying the release steps out, never for a release.

    With -Zip, once every check passes, it archives the Shipping package as
    Saved\Release\AQUARIA-<version>-Windows.zip (one folder, AQUARIA-<version>, inside), and writes
    its SHA-256 beside it. It refuses to replace an archive already there.

    Its report (report.json) goes to Saved\Release\Check-<date-time>. It exits 1 if any check fails.
    Do not build, package or run the editor while it runs.
.EXAMPLE
    .\Scripts\ReleaseCheck.ps1
.EXAMPLE
    .\Scripts\ReleaseCheck.ps1 -Zip
#>
param(
    [string]$Development,
    [string]$Shipping,
    [switch]$SkipSmokeTest,
    [switch]$AllowUncommitted,
    [switch]$Zip
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Common.ps1')
. (Join-Path $PSScriptRoot 'ReleaseTools.ps1')

$root = Split-Path (Get-AquariaProjectFile)
$identity = Get-AquariaIdentity -Root $root
$icon = Join-Path $root 'Build\Windows\Application.ico'
$guideSource = Join-Path $root 'Docs\PLAYER_GUIDE.md'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$reportDir = Join-Path $root "Saved\Release\Check-$stamp"
New-Item -ItemType Directory -Force -Path $reportDir | Out-Null

$results = New-Object System.Collections.Generic.List[object]
function Add-Result([string]$Scope, [string]$Check, [bool]$Ok, [string]$Detail = '', [switch]$Warning) {
    $state = if ($Ok) { 'ok' } elseif ($Warning) { 'warning' } else { 'failed' }
    $results.Add([pscustomobject]@{ scope = $Scope; check = $Check; result = $state; detail = $Detail })
    $mark = switch ($state) { 'ok' { '  ok  ' } 'warning' { '  warn' } default { '  FAIL' } }
    Write-Host ("{0} {1}: {2}{3}" -f $mark, $Scope, $Check, $(if ($Detail) { " ($Detail)" } else { '' }))
}
function Resolve-Out([string]$Path, [string]$Configuration) {
    if (-not $Path) { $Path = "Saved\Packaged\$Configuration" }
    if (-not [System.IO.Path]::IsPathRooted($Path)) { $Path = Join-Path $root $Path }
    # Full and plain (no "..", no trailing separator): the archive's entry names are cut from it.
    [System.IO.Path]::GetFullPath($Path).TrimEnd('\', '/')
}

Write-Host "Release check of $($identity.ProjectName) $($identity.ProjectVersion) (report: $reportDir)"

# The source: what is checked out, and whether the working tree differs from it.
$source = Get-AquariaCommit -Root $root
Add-Result 'source' 'the commit is known' ([bool]$source.Commit) $(if ($source.Commit) { $source.Commit.Substring(0, 7) } else { $source.Error })
Add-Result 'source' 'no uncommitted changes or untracked files' (-not $source.Dirty) $(if ($source.Dirty) { 'git status shows changes' } else { '' }) -Warning:$AllowUncommitted
$versionOk = $identity.ProjectVersion -match '^\d+\.\d+\.\d+$'
Add-Result 'source' 'the version is major.minor.patch' $versionOk $identity.ProjectVersion
Add-Result 'source' 'the company and copyright are set' ($identity.CompanyName -and $identity.CopyrightNotice -and $identity.CompanyName -notmatch 'Epic Games') "$($identity.CompanyName); $($identity.CopyrightNotice)"
Add-Result 'source' 'the icon exists' (Test-Path -LiteralPath $icon) $icon

$packages = [ordered]@{ Development = (Resolve-Out $Development 'Development'); Shipping = (Resolve-Out $Shipping 'Shipping') }
foreach ($configuration in $packages.Keys) {
    $out = $packages[$configuration]
    $package = Join-Path $out 'Windows'
    $scope = $configuration
    $starter = Join-Path $package 'Aquaria.exe'
    if (-not (Test-Path -LiteralPath $starter)) {
        Add-Result $scope 'the package exists' $false "no ${starter}: run Scripts\Package.ps1 -Configuration $configuration"
        continue
    }
    Add-Result $scope 'the package exists' $true $package

    # What Package.ps1 recorded.
    $recordPath = Join-Path $out 'package.json'
    $record = $null
    if (Test-Path -LiteralPath $recordPath) {
        $record = Get-Content -LiteralPath $recordPath -Raw | ConvertFrom-Json
    }
    Add-Result $scope 'Package.ps1 recorded it (package.json)' ($null -ne $record) $recordPath
    if ($record) {
        Add-Result $scope 'its configuration' ($record.configuration -eq $configuration) $record.configuration
        Add-Result $scope 'its version is the project''s' ($record.version -eq $identity.ProjectVersion) $record.version
        $short = if ($record.commit) { "$($record.commit)".Substring(0, [Math]::Min(7, "$($record.commit)".Length)) } else { 'none' }
        Add-Result $scope 'built from the commit checked out' ($record.commit -and $record.commit -eq $source.Commit) "$short, packaged $($record.packaged_at)"
        Add-Result $scope 'built with no uncommitted changes' (-not $record.uncommitted_changes) $(if ($record.uncommitted_changes) { 'the working tree had changes when it was packaged' } else { '' }) -Warning:$AllowUncommitted
    }

    # The executables.
    $gameExe = Get-AquariaGameExe -Package $package -Configuration $configuration
    foreach ($exe in @(@{ Path = $starter; Role = 'the starter' }, @{ Path = $gameExe; Role = 'the game' })) {
        $problems = @(Test-AquariaExe -Path $exe.Path -Identity $identity -Icon $icon)
        Add-Result $scope "$($exe.Role) ($(Split-Path $exe.Path -Leaf)): name, version, company, copyright and icon" ($problems.Count -eq 0) ($problems -join '; ')
    }

    # What goes beside the game.
    $guide = Join-Path $package 'PLAYER_GUIDE.txt'
    $guideOk = (Test-Path -LiteralPath $guide) -and (Get-FileHash -LiteralPath $guide).Hash -eq (Get-FileHash -LiteralPath $guideSource).Hash
    Add-Result $scope 'the player guide is Docs\PLAYER_GUIDE.md' $guideOk $guide
    Add-Result $scope 'the Visual C++ runtime installer is in it' (Test-Path -LiteralPath (Join-Path $package 'Engine\Extras\Redist\en-us\vc_redist.x64.exe'))
    $manifest = Join-Path $package 'Manifest_UFSFiles_Win64.txt'
    $effects = (Test-Path -LiteralPath $manifest) -and @('M_AquariaCaustics', 'M_AquariaGlass' | Where-Object { -not (Select-String -LiteralPath $manifest -SimpleMatch -Quiet "Aquaria/Content/Aquaria/Effects/$_.uasset") }).Count -eq 0
    Add-Result $scope 'the effect materials are in it' $effects

    if ($configuration -eq 'Shipping') {
        $pdbs = @(Get-ChildItem -LiteralPath $package -Recurse -File -Filter '*.pdb' -ErrorAction SilentlyContinue)
        Add-Result $scope 'no debug symbols in it' ($pdbs.Count -eq 0) $(if ($pdbs.Count) { "$($pdbs.Count) .pdb, such as $($pdbs[0].FullName)" } else { '' })
        Add-Result $scope 'its symbols are kept beside it' (Test-Path -LiteralPath (Join-Path $out 'Symbols\Aquaria-Win64-Shipping.pdb')) (Join-Path $out 'Symbols')
    }

    # It runs.
    if (-not $SkipSmokeTest) {
        $smokeLog = Join-Path $reportDir "SmokeTest-$configuration.txt"
        # Windows PowerShell turns a child's stderr into error records under *>: with 'Stop' the first
        # would end this script, with no result and no report.
        $previousPreference = $ErrorActionPreference
        $ErrorActionPreference = 'Continue'
        try {
            & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'SmokeTest.ps1') -Exe $starter *> $smokeLog
            $smokeExit = $LASTEXITCODE
        }
        finally {
            $ErrorActionPreference = $previousPreference
        }
        Add-Result $scope 'it runs for 60 s without a crash (SmokeTest.ps1)' ($smokeExit -eq 0) "exit $smokeExit; $smokeLog"
        if ($configuration -eq 'Development') {
            $gameLog = Join-Path $package 'Aquaria\Saved\Logs\Aquaria.log'
            $lines = if (Test-Path -LiteralPath $gameLog) { Get-Content -LiteralPath $gameLog } else { @() }
            $versionLine = "[AQUARIA] Version: $($identity.ProjectName) $($identity.ProjectVersion) (Development)"
            Add-Result $scope 'the game logs its version' (@($lines | Where-Object { $_.Contains($versionLine) }).Count -gt 0) $versionLine
            $expectedGuide = ($guide -replace '\\', '/')
            $guideLine = @($lines | Where-Object { $_ -match '\[AQUARIA\] Help: the player guide is (.+)$' } | ForEach-Object { $Matches[1].Trim() }) | Select-Object -Last 1
            Add-Result $scope 'the game finds the guide beside it' ("$guideLine" -ieq $expectedGuide) "$guideLine"
        }
    }
}

$failed = @($results | Where-Object { $_.result -eq 'failed' })
$warned = @($results | Where-Object { $_.result -eq 'warning' })

# The archive: only when every check passed.
$archive = $null
if ($Zip) {
    $archive = Join-Path $root "Saved\Release\$($identity.ProjectName)-$($identity.ProjectVersion)-Windows.zip"
    if ($failed.Count -gt 0) {
        Add-Result 'release' 'the archive' $false 'not made: a check failed'
    }
    elseif ($warned.Count -gt 0) {
        Add-Result 'release' 'the archive' $false 'not made from uncommitted changes (-AllowUncommitted)'
    }
    elseif (Test-Path -LiteralPath $archive) {
        Add-Result 'release' 'the archive' $false "$archive exists already; not replacing it"
    }
    else {
        Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
        $package = Join-Path $packages['Shipping'] 'Windows'
        $folder = "$($identity.ProjectName)-$($identity.ProjectVersion)"
        $partial = "$archive.partial"
        Remove-Item -LiteralPath $partial -Force -ErrorAction SilentlyContinue
        $zipFile = [System.IO.Compression.ZipFile]::Open($partial, [System.IO.Compression.ZipArchiveMode]::Create)
        try {
            $ownSaved = Join-Path $package 'Aquaria\Saved'
            foreach ($file in Get-ChildItem -LiteralPath $package -Recurse -File) {
                if ($file.FullName.StartsWith($ownSaved + '\', [System.StringComparison]::OrdinalIgnoreCase)) { continue }
                $relative = $file.FullName.Substring($package.Length + 1) -replace '\\', '/'
                [void][System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zipFile, $file.FullName, "$folder/$relative", [System.IO.Compression.CompressionLevel]::Optimal)
            }
        }
        finally {
            $zipFile.Dispose()
        }
        Move-Item -LiteralPath $partial -Destination $archive
        $hash = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash
        Set-Content -LiteralPath "$archive.sha256" -Value "$hash  $(Split-Path $archive -Leaf)" -Encoding ASCII
        Add-Result 'release' 'the archive' $true ("{0} ({1:N0} MB), SHA-256 {2}" -f $archive, ((Get-Item -LiteralPath $archive).Length / 1MB), $hash)
    }
    $failed = @($results | Where-Object { $_.result -eq 'failed' })
}

$report = [ordered]@{
    project = $identity.ProjectName
    version = $identity.ProjectVersion
    commit = $source.Commit
    checked_at = (Get-Date).ToString('o')
    passed = ($failed.Count -eq 0)
    warnings = $warned.Count
    archive = $archive
    results = $results
}
$report | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $reportDir 'report.json') -Encoding UTF8

if ($failed.Count -gt 0) {
    Write-Host "FAILED: $($failed.Count) check(s) failed; report in $reportDir."
    exit 1
}
$note = if ($warned.Count -gt 0) { " with $($warned.Count) warning(s) (-AllowUncommitted): not a release" } else { '' }
Write-Host "OK: $($results.Count) checks passed$note; report in $reportDir."
exit 0
