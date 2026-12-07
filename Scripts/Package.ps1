<#
.SYNOPSIS
    Package AQUARIA for Windows (M29): build, cook, stage, pak and archive the game.
.DESCRIPTION
    Runs Unreal's BuildCookRun for Win64 in the configuration asked, archiving the game into -Out
    (by default Saved\Packaged\<Configuration>; the game is <Out>\Windows\Aquaria.exe). UAT's own
    output is written to Saved\Logs\Package-<Configuration>.log.

    UAT archives over what the folder holds without removing anything, so files of an earlier
    package would stay in the new one: the script refuses an <Out>\Windows that is not empty.
    -Clean deletes it first, and only if it holds an AQUARIA package (a Development package keeps
    its saves and settings in Windows\Aquaria\Saved: they go with it).

    A Shipping package leaves out the debug symbols (players do not need its 200+ MB .pdb); the
    script copies them to <Out>\Symbols, beside the package, to read crash reports from it.

    It copies Docs\PLAYER_GUIDE.md beside the game as <Out>\Windows\PLAYER_GUIDE.txt (M35), where
    the game's Help panel (F1) finds it and opens it in the player's text editor.

    The package includes the Visual C++ runtime's installer (-prereqs, M36): the starter runs it on
    a PC without the runtime. UAT gives the starter (<Out>\Windows\Aquaria.exe) the project's icon
    (Build\Windows\Application.ico) but the engine's version information; the script gives it the
    game executable's, which the build makes from Config\DefaultGame.ini (ProjectName,
    ProjectVersion, CompanyName, CopyrightNotice).

    Then it checks the package: UAT's exit code, the game's executable, that the content the game
    loads by path rather than by reference is in it (the effect materials in /Game/Aquaria/Effects,
    which Config\DefaultGame.ini cooks always), that the player guide is beside the game, the same
    file as Docs\PLAYER_GUIDE.md, that both executables carry the project's name, version, company,
    copyright and every image of its icon, that the runtime's installer is in it, and that a
    Shipping package holds no .pdb. It exits 1 if any check fails.

    It records what it packaged in <Out>\package.json: the version, the configuration, the commit
    it was built from and whether the working tree had uncommitted changes or untracked files. Scripts\ReleaseCheck.ps1
    reads it.

    A Development package keeps the log, the console and the capture run
    (Scripts\Capture.ps1 -Exe <Out>\Windows\Aquaria.exe), and keeps its saves and settings in
    <Out>\Windows\Aquaria\Saved. A Shipping package has none of the three, and keeps its saves and
    settings in %LOCALAPPDATA%\Aquaria\Saved (the engine treats a Shipping desktop game as
    installed): Scripts\SmokeTest.ps1 checks it runs.

    The first package cooks every asset and compiles the shaders it needs: many minutes. Do not
    build or run the editor while it runs.
.EXAMPLE
    .\Scripts\Package.ps1
.EXAMPLE
    .\Scripts\Package.ps1 -Configuration Shipping -Clean
#>
param(
    [ValidateSet('Development', 'Shipping')]
    [string]$Configuration = 'Development',
    [string]$Out,
    [switch]$Clean,
    [string]$EngineDir
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Common.ps1')
. (Join-Path $PSScriptRoot 'ReleaseTools.ps1')

$engine = Resolve-AquariaEngine $EngineDir
$project = Get-AquariaProjectFile
$root = Split-Path $project
if (-not $Out) {
    $Out = Join-Path $root "Saved\Packaged\$Configuration"
}
elseif (-not [System.IO.Path]::IsPathRooted($Out)) {
    $Out = Join-Path $root $Out
}
# A trailing backslash would escape the quote around "-archivedirectory=<Out>" on UAT's command line.
$Out = $Out.TrimEnd('\', '/')
$package = Join-Path $Out 'Windows'
$logFile = Join-Path $root "Saved\Logs\Package-$Configuration.log"
New-Item -ItemType Directory -Force -Path (Split-Path $logFile) | Out-Null

if (Test-Path -LiteralPath $package) {
    if (@(Get-ChildItem -LiteralPath $package -Force).Count -gt 0) {
        if (-not $Clean) {
            throw "$package is not empty: UAT would archive over it and keep its old files. Pass -Clean to delete it first, or choose another -Out."
        }
        # Delete only what is plainly an AQUARIA package: its starter and the game's folder.
        $isPackage = (Test-Path -LiteralPath (Join-Path $package 'Aquaria.exe')) -and (Test-Path -LiteralPath (Join-Path $package 'Aquaria'))
        if (-not $isPackage) {
            throw "$package does not hold an AQUARIA package (no Aquaria.exe and Aquaria folder); not deleting it. Choose another -Out."
        }
        Write-Host "Deleting the earlier package in $package (-Clean)"
        Remove-Item -LiteralPath $package -Recurse -Force
    }
}
$symbols = Join-Path $Out 'Symbols'
# What is packaged (M36): the commit UAT builds from, recorded beside the package as package.json.
$identity = Get-AquariaIdentity -Root $root
$source = Get-AquariaCommit -Root $root
$startedAt = Get-Date
# An earlier package's record must not outlive it: it is written again only if this one succeeds.
$recordPath = Join-Path $Out 'package.json'
Remove-Item -LiteralPath $recordPath -Force -ErrorAction SilentlyContinue

$uat = Join-Path $engine 'Engine\Build\BatchFiles\RunUAT.bat'
$uatArgs = @(
    'BuildCookRun', "-project=$project", '-noP4', '-platform=Win64', "-clientconfig=$Configuration",
    '-build', '-cook', '-stage', '-pak', '-archive', "-archivedirectory=$Out", '-unattended', '-utf8output',
    # The Visual C++ runtime's installer (M36). On a PC without the runtime, the starter offers to
    # install it, then runs it (it asks for administrator rights).
    '-prereqs'
)
if ($Configuration -eq 'Shipping') {
    $uatArgs += '-nodebuginfo'
}
Write-Host "Packaging $Configuration into $Out (log: $logFile)"
$startTime = Get-Date
# UAT writes a great deal: all of it goes to the log (UTF-8; Windows PowerShell's Tee-Object would
# write UTF-16), and only its outcome lines to the console. Lines UAT writes to stderr arrive as
# error records: with 'Stop' the first one would end the script (and UAT) halfway, so they are
# taken as text.
$writer = New-Object System.IO.StreamWriter($logFile, $false, (New-Object System.Text.UTF8Encoding($false)))
$previousPreference = $ErrorActionPreference
$ErrorActionPreference = 'Continue'
try {
    & $uat @uatArgs 2>&1 | ForEach-Object {
        $line = "$_"
        $writer.WriteLine($line)
        if ($line -match 'BUILD SUCCESSFUL|BUILD FAILED|AutomationTool exiting|Error:') {
            Write-Host "  $line"
        }
    }
    $uatExit = $LASTEXITCODE
}
finally {
    $ErrorActionPreference = $previousPreference
    $writer.Dispose()
}
$minutes = ((Get-Date) - $startTime).TotalMinutes
Write-Host ("UAT exit code {0} after {1:N1} min" -f $uatExit, $minutes)

$problems = @()
if ($uatExit -ne 0) {
    $problems += "UAT exited with code $uatExit"
}
$gameExe = Join-Path $package 'Aquaria.exe'
if (-not (Test-Path -LiteralPath $gameExe)) {
    $problems += "no game at $gameExe"
}
# The effect materials are loaded by path (soft references), so only DirectoriesToAlwaysCook cooks
# them. The cook writes to the engine's store (Zen), not to loose files: the staged manifest lists
# what went into the package.
$manifest = Join-Path $package 'Manifest_UFSFiles_Win64.txt'
if (-not (Test-Path -LiteralPath $manifest)) {
    $problems += "no staged manifest at $manifest"
}
else {
    $staged = Get-Content -LiteralPath $manifest
    foreach ($asset in @('M_AquariaCaustics', 'M_AquariaGlass')) {
        if (-not ($staged | Select-String -SimpleMatch -Quiet "Aquaria/Content/Aquaria/Effects/$asset.uasset")) {
            $problems += "$asset is not in the package (Manifest_UFSFiles_Win64.txt)"
        }
    }
}
# The player guide (M35) beside the game, where its Help panel looks for it (FPaths::RootDir) and
# where a player finds it. A .txt opens in any text editor; the Markdown reads as plain text.
$guideSource = Join-Path $root 'Docs\PLAYER_GUIDE.md'
$guide = Join-Path $package 'PLAYER_GUIDE.txt'
if ($uatExit -eq 0 -and (Test-Path -LiteralPath $package)) {
    if (-not (Test-Path -LiteralPath $guideSource)) {
        $problems += "no player guide at $guideSource"
    }
    else {
        Copy-Item -LiteralPath $guideSource -Destination $guide -Force
        if (-not (Test-Path -LiteralPath $guide) -or (Get-FileHash -LiteralPath $guide).Hash -ne (Get-FileHash -LiteralPath $guideSource).Hash) {
            $problems += "the player guide was not copied to $guide"
        }
    }
}
# The executables' identity (M36). UAT gives the starter (Aquaria.exe) the project's icon but keeps
# the engine's version information on it: it gets the game executable's, which the build made from
# Config\DefaultGame.ini. Then both must carry the project's name, version, company, copyright and icon.
$starter = Join-Path $package 'Aquaria.exe'
$gameExe = Get-AquariaGameExe -Package $package -Configuration $Configuration
$icon = Join-Path $root 'Build\Windows\Application.ico'
if ($uatExit -eq 0 -and (Test-Path -LiteralPath $starter) -and (Test-Path -LiteralPath $gameExe)) {
    try {
        [AquariaResources]::CopyVersion($gameExe, $starter)
    }
    catch {
        $problems += "the starter's version information could not be set: $($_.Exception.Message)"
    }
    foreach ($exe in @($starter, $gameExe)) {
        $problems += @(Test-AquariaExe -Path $exe -Identity $identity -Icon $icon)
    }
}
elseif ($uatExit -eq 0) {
    $problems += "the executables' identity was not checked: no $(if (-not (Test-Path -LiteralPath $starter)) { $starter } else { $gameExe })"
}
$redist = Join-Path $package 'Engine\Extras\Redist\en-us\vc_redist.x64.exe'
if ($uatExit -eq 0 -and -not (Test-Path -LiteralPath $redist)) {
    $problems += "no Visual C++ runtime installer at $redist (-prereqs)"
}
if ($Configuration -eq 'Shipping' -and $uatExit -eq 0) {
    $debugFiles = @(Get-ChildItem -LiteralPath $package -Recurse -File -Filter '*.pdb' -ErrorAction SilentlyContinue)
    if ($debugFiles.Count -gt 0) {
        $problems += "the Shipping package holds $($debugFiles.Count) .pdb file(s), such as $($debugFiles[0].FullName)"
    }
    # The symbols of the executable just built (UAT built it in the project's Binaries).
    $pdb = Join-Path $root 'Binaries\Win64\Aquaria-Win64-Shipping.pdb'
    if (Test-Path -LiteralPath $pdb) {
        New-Item -ItemType Directory -Force -Path $symbols | Out-Null
        Copy-Item -LiteralPath $pdb -Destination $symbols -Force
    }
    else {
        $problems += "no symbols at $pdb to keep"
    }
}

if ($problems.Count -gt 0) {
    Write-Host "FAILED: $($problems -join '; ')."
    exit 1
}
# The package itself: not what a Development game has since written into its own Saved folder.
$ownSaved = Join-Path $package 'Aquaria\Saved'
$size = (Get-ChildItem -LiteralPath $package -Recurse -File | Where-Object { -not $_.FullName.StartsWith($ownSaved + '\', [System.StringComparison]::OrdinalIgnoreCase) } | Measure-Object -Property Length -Sum).Sum / 1MB
$kept = if ($Configuration -eq 'Shipping') { "; its symbols are in $symbols" } else { '' }
$record = [ordered]@{
    schema = 1
    project = $identity.ProjectName
    version = $identity.ProjectVersion
    configuration = $Configuration
    commit = $source.Commit
    uncommitted_changes = $source.Dirty
    packaged_at = $startedAt.ToString('o')
    package = $package
    size_mb = [math]::Round($size, 1)
}
$record | ConvertTo-Json | Set-Content -LiteralPath $recordPath -Encoding UTF8
$from = if ($source.Commit) { $source.Commit.Substring(0, 7) + $(if ($source.Dirty) { ' with uncommitted changes' } else { '' }) } else { "an unknown commit ($($source.Error))" }
Write-Host ("OK: {0} {1} {2} package in {3} ({4:N0} MB), from {5}; the effect materials, the player guide and the runtime installer are in it, and both executables carry the version and icon{6}. Recorded in {7}." -f $identity.ProjectName, $identity.ProjectVersion, $Configuration, $package, $size, $from, $kept, $recordPath)
exit 0
