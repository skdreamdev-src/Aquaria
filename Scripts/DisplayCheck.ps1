<#
.SYNOPSIS
    Check the window mode and resolution settings in a packaged Development AQUARIA (M31).
.DESCRIPTION
    Runs the package's game four times, rendering offscreen, each with console commands given with
    -ExecCmds (Aquaria.Display is in development builds only) and -AquariaNoAutoSave (M34: no run
    goes on from a save or writes one), and reads its log and files. The
    first run starts from the default settings (borderless):
      1. A change not kept: windowed, at the largest window. The engine must take it, and it must
         go back by itself, 15 s later, to the borderless display the game started with.
      2. The game closed while a change waits: windowed again, then quit at once. The settings file
         and the engine's user settings (GameUserSettings.ini, which the engine saves as it closes)
         must still hold borderless, the display kept.
      3. A change kept: fullscreen at the largest resolution, kept at once. Both files must hold it.
      4. A start with it, then the engine's fullscreen toggle (Alt+Enter, F11) twice: the game must
         apply that fullscreen display when its window opens; the toggle must go to a window, then
         back to a full-screen mode at the screen's own resolution, each kept in both files.
    Wherever a size is logged, the engine's and the viewport's must be the one asked for (at start,
    when the window has just opened, the viewport is not sized yet: a status line checks it then).
    Offscreen the engine has no real window (a null one, whose screen here is 1280 x 720): this
    checks what the game asks of the engine and what the engine then records (its system resolution
    and its viewport's size), not what a monitor shows. Docs\RELEASE_CHECKLIST.md has the checks to
    make by hand on a screen.

    Each run lasts until its log shows its last expected line (or a time limit); the game is then
    stopped, as offscreen it has no window to close, except in run 2, where it quits by itself. A
    token on each run's command line tells its log from the last run's.

    The package's settings.json and GameUserSettings.ini are copied first, removed so the first
    run starts from the defaults, and put back afterwards whatever happens (a file that was not
    there is removed again). It refuses a Shipping package (it has no console commands) and a
    package whose game is already running.
.EXAMPLE
    .\Scripts\DisplayCheck.ps1 -Exe Saved\Packaged\Development\Windows\Aquaria.exe
#>
param(
    [Parameter(Mandatory = $true)]
    [string]$Exe,
    # The longest a run may take to show its last expected line, seconds.
    [int]$TimeoutSeconds = 120
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Common.ps1')

$root = Split-Path (Get-AquariaProjectFile)
$gameExe = if ([System.IO.Path]::IsPathRooted($Exe)) { $Exe } else { Join-Path $root $Exe }
if (-not (Test-Path -LiteralPath $gameExe)) {
    throw "No game at $gameExe (Scripts\Package.ps1 makes one)."
}
$gameExe = (Resolve-Path -LiteralPath $gameExe).Path
$packageDir = Split-Path $gameExe
$binaries = Join-Path $packageDir 'Aquaria\Binaries\Win64'
if (-not (Test-Path -LiteralPath $binaries)) {
    throw "$gameExe is not a package's starter: there is no Aquaria\Binaries\Win64 beside it. Give <package>\Aquaria.exe."
}
if (Test-Path -LiteralPath (Join-Path $binaries 'Aquaria-Win64-Shipping.exe')) {
    throw "$gameExe is a Shipping package: it has no console commands to drive the check. Package Development."
}
$already = @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith($binaries + '\', [System.StringComparison]::OrdinalIgnoreCase) })
if ($already.Count -gt 0) {
    throw ("A game from this package is already running (pid {0}). Close it first." -f (($already | ForEach-Object { $_.Id }) -join ', '))
}

$saved = Join-Path $packageDir 'Aquaria\Saved'
$log = Join-Path $saved 'Logs\Aquaria.log'
$settingsFile = Join-Path $saved 'Settings\settings.json'
$userSettingsFile = Join-Path $saved 'Config\Windows\GameUserSettings.ini'
$kept = @{}
foreach ($file in @($settingsFile, $userSettingsFile)) {
    # Assigned in each branch: an if's output would unroll the bytes (and an empty file's to nothing).
    if (Test-Path -LiteralPath $file) { $kept[$file] = [System.IO.File]::ReadAllBytes($file) }
    else { $kept[$file] = $null }
}

# Only a child run from the package's binaries: Windows reuses process ids, and a process whose
# parent has exited keeps that parent's id, so another program may name the starter's id as its
# parent.
function Get-GameProcess([int]$StarterId) {
    @(Get-CimInstance Win32_Process -Filter "ParentProcessId = $StarterId" -ErrorAction SilentlyContinue |
        Where-Object { $_.ExecutablePath -and $_.ExecutablePath.StartsWith($binaries + '\', [System.StringComparison]::OrdinalIgnoreCase) } |
        ForEach-Object { Get-Process -Id $_.ProcessId -ErrorAction SilentlyContinue })
}

# The log's text if it is this run's (it holds the run's token), else $null. The game holds the
# log open for writing: it is read sharing that.
function Read-RunLog([string]$Token) {
    if (-not (Test-Path -LiteralPath $log)) { return $null }
    try {
        $stream = [System.IO.File]::Open($log, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, [System.IO.FileShare]::ReadWrite -bor [System.IO.FileShare]::Delete)
    }
    catch { return $null }
    try {
        $text = (New-Object System.IO.StreamReader($stream, [System.Text.Encoding]::UTF8, $true)).ReadToEnd()
    }
    finally { $stream.Dispose() }
    if ($text.Contains($Token)) { return $text }
    return $null
}

function Stop-Run($Starter) {
    foreach ($game in @(Get-GameProcess $Starter.Id)) {
        if (-not $game.HasExited) { Stop-Process -Id $game.Id -Force -ErrorAction SilentlyContinue }
    }
    if (-not $Starter.HasExited -and -not $Starter.WaitForExit(20000)) {
        Stop-Process -Id $Starter.Id -Force -ErrorAction SilentlyContinue
    }
}

# Runs the game with $Commands until its log matches $Done (or, with -Quits, until it has quit by
# itself), then stops it; returns its log's text.
function Invoke-Run([string]$Name, [string]$Commands, [string]$Done, [switch]$Quits) {
    $token = 'AquariaDisplayCheck' + [guid]::NewGuid().ToString('N')
    Write-Host "Run '$Name': -ExecCmds=`"$Commands`""
    $starter = Start-Process -FilePath $gameExe -ArgumentList '-RenderOffscreen', '-nosound', '-unattended', '-AquariaNoAutoSave', "-ExecCmds=`"$Commands`"", "-$token" -PassThru
    $text = $null
    try {
        $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
        while ((Get-Date) -lt $deadline) {
            Start-Sleep -Milliseconds 500
            if ($Quits) {
                if ($starter.HasExited) { break }
                continue
            }
            $text = Read-RunLog $token
            if ($text -and [regex]::IsMatch($text, $Done)) { break }
        }
        if ($Quits -and -not $starter.HasExited) {
            $script:problems += "run '$Name': the game did not quit within $TimeoutSeconds s"
        }
    }
    finally {
        Stop-Run $starter
    }
    $text = Read-RunLog $token
    if (-not $text) {
        throw "Run '$Name' wrote no log at $log (or not this run's)."
    }
    if (-not $Quits -and -not [regex]::IsMatch($text, $Done)) {
        $script:problems += "run '$Name': its log never showed '$Done' within $TimeoutSeconds s"
    }
    return $text
}

$script:problems = @()
# Each pattern must match the log, in order. Returns the last match, or $null if any pattern did
# not match. The times sign in sizes is matched by \S; backreferences (\1) make the engine's and
# the viewport's sizes the ones asked for.
function Test-Lines([string]$Name, [string]$Text, [string[]]$Patterns) {
    $at = 0
    $last = $null
    $allFound = $true
    foreach ($pattern in $Patterns) {
        $match = [regex]::new($pattern).Match($Text, $at)
        if (-not $match.Success) {
            $script:problems += "run '$Name': no line matching '$pattern' (in order)"
            $allFound = $false
            continue
        }
        $line = $Text.Substring($match.Index, [Math]::Min(240, $Text.Length - $match.Index)).Split("`n")[0].Trim()
        Write-Host "  found: $line"
        $at = $match.Index + $match.Length
        $last = $match
    }
    if ($allFound) { return $last }
    return $null
}

function Test-Absent([string]$Name, [string]$Text, [string]$Pattern) {
    if ([regex]::IsMatch($Text, $Pattern)) { $script:problems += "run '$Name': a line matches '$Pattern', which must not be there" }
    else { Write-Host "  absent, as it must be: $Pattern" }
}

function Test-File([string]$Name, [string]$Path, [string[]]$Patterns) {
    if (-not (Test-Path -LiteralPath $Path)) {
        $script:problems += "run '$Name': no $Path"
        return
    }
    $text = [System.IO.File]::ReadAllText($Path)
    foreach ($pattern in $Patterns) {
        if ($text -match $pattern) { Write-Host "  $([System.IO.Path]::GetFileName($Path)) has $pattern" }
        else { $script:problems += "run '$Name': $Path has no '$pattern'" }
    }
}

# The engine's numbers for the window modes (EWindowMode) and the settings file's words.
$engineMode = @{ Fullscreen = 0; Borderless = 1; Windowed = 2 }
$fileMode = @{ Fullscreen = 'fullscreen'; Borderless = 'borderless'; Windowed = 'windowed' }

try {
    # The first run starts from the default settings: borderless.
    foreach ($file in @($kept.Keys)) {
        if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file -Force }
    }
    $text = Invoke-Run 'not kept' 'Aquaria.Display, Aquaria.Display windowed largest' 'Display: back to Borderless, '
    $null = Test-Lines 'not kept' $text @(
        'Display: the screen is \d+ \S \d+, \d+ resolutions listed',
        'Display: at start, Borderless, (\d+) \S (\d+); the engine has Borderless, \1 \S \2; the viewport is \d+x\d+\.',
        '\[AQUARIA\] Display status: settings Borderless, (\d+) \S (\d+) \(resolution largest\); kept; engine Borderless, \1 \S \2; viewport \1x\2;',
        'Display: trying Windowed, (\d+) \S (\d+); the engine has Windowed, \1 \S \2; the viewport is \1x\2\.',
        '\[AQUARIA\] Display set windowed largest: changed',
        '\[AQUARIA\] Display status: settings Windowed, (\d+) \S (\d+) \(resolution largest\); waiting 1[45] s to be kept, else back to Borderless[^;]*; engine Windowed, \1 \S \2; viewport \1x\2;',
        'Display: not kept within 15 s\.',
        'Display: trying Borderless, (\d+) \S (\d+); the engine has Borderless, \1 \S \2; the viewport is \1x\2\.',
        'Display: back to Borderless, ')

    $text = Invoke-Run 'closed while waiting' 'Aquaria.Display windowed largest, quit' '' -Quits
    $null = Test-Lines 'closed while waiting' $text @(
        'Display: at start, Borderless, ',
        'Display: trying Windowed, (\d+) \S (\d+); the engine has Windowed, \1 \S \2; the viewport is \1x\2\.',
        '\[AQUARIA\] Display status: settings Windowed, [^;]*; waiting 1[45] s to be kept, else back to Borderless',
        'Closing by request')
    Test-Absent 'closed while waiting' $text 'Display: Windowed, [^\r\n]* kept\.'
    Test-File 'closed while waiting' $settingsFile @('"window_mode": "borderless"')
    Test-File 'closed while waiting' $userSettingsFile @('(?m)^FullscreenMode=1\b', '(?m)^LastConfirmedFullscreenMode=1\b')

    $text = Invoke-Run 'kept' 'Aquaria.Display fullscreen largest, Aquaria.Display keep' '\[AQUARIA\] Display status: '
    $status = Test-Lines 'kept' $text @(
        'Display: trying Fullscreen, (\d+) \S (\d+); the engine has Fullscreen, \1 \S \2; the viewport is \1x\2\.',
        'Display: Fullscreen, \d+ \S \d+ kept\.',
        '\[AQUARIA\] Display keep: kept',
        '\[AQUARIA\] Display status: settings Fullscreen, (\d+) \S (\d+) \(resolution largest\); kept; engine Fullscreen, \1 \S \2; viewport \1x\2;')
    $width = if ($status) { $status.Groups[1].Value } else { 'NONE' }
    $height = if ($status) { $status.Groups[2].Value } else { 'NONE' }
    Test-File 'kept' $settingsFile @('"window_mode": "fullscreen"', '"resolution": "largest"')
    Test-File 'kept' $userSettingsFile @('(?m)^FullscreenMode=0\b', '(?m)^LastConfirmedFullscreenMode=0\b', "(?m)^ResolutionSizeX=$width\b", "(?m)^ResolutionSizeY=$height\b")

    $text = Invoke-Run 'start, then Alt+Enter twice' 'Aquaria.Display, fullscreen, Aquaria.Display, fullscreen, Aquaria.Display' '(?s)Display status: .*Display status: .*Display status: '
    $back = Test-Lines 'start, then Alt+Enter twice' $text @(
        "Display: at start, Fullscreen, $width \S $height; the engine has Fullscreen, $width \S $height; the viewport is \d+x\d+\.",
        "\[AQUARIA\] Display status: settings Fullscreen, $width \S $height \(resolution largest\); kept; engine Fullscreen, $width \S $height; viewport ${width}x$height;",
        'Display: switched with Alt\+Enter or F11 to Windowed, (\d+) \S (\d+), kept\.',
        '\[AQUARIA\] Display status: settings Windowed, (\d+) \S (\d+) \(resolution largest\); kept; engine Windowed, \1 \S \2; viewport \1x\2;',
        'Display: switched with Alt\+Enter or F11 to (Fullscreen|Borderless), (\d+) \S (\d+), kept\.',
        '\[AQUARIA\] Display status: settings (Fullscreen|Borderless), (\d+) \S (\d+) \(resolution largest\); kept; engine \1, \2 \S \3; viewport \2x\3;')
    # The engine toggles to exclusive Fullscreen or to Borderless, as r.FullScreenMode and the window allow.
    $mode = if ($back) { $back.Groups[1].Value } else { 'Fullscreen' }
    Test-File 'start, then Alt+Enter twice' $settingsFile @("`"window_mode`": `"$($fileMode[$mode])`"", '"resolution": "largest"')
    Test-File 'start, then Alt+Enter twice' $userSettingsFile @("(?m)^FullscreenMode=$($engineMode[$mode])\b", "(?m)^LastConfirmedFullscreenMode=$($engineMode[$mode])\b")
}
finally {
    foreach ($file in @($kept.Keys)) {
        if ($null -ne $kept[$file]) {
            [System.IO.File]::WriteAllBytes($file, [byte[]]$kept[$file])
        }
        elseif (Test-Path -LiteralPath $file) {
            Remove-Item -LiteralPath $file -Force
        }
    }
    Write-Host "Put back the package's settings.json and GameUserSettings.ini as they were."
}

if ($script:problems.Count -gt 0) {
    Write-Host "FAILED:"
    $script:problems | ForEach-Object { Write-Host "  - $_" }
    exit 1
}
Write-Host "OK: the display was applied at start; a change not kept went back by itself; the game closed while a change waited kept the display before; one kept was saved and applied at the next start; the fullscreen toggle was followed and kept."
exit 0
