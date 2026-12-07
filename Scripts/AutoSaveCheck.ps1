<#
.SYNOPSIS
    Check that a packaged Development AQUARIA keeps the player's progress by itself (M34).
.DESCRIPTION
    Runs the package's game four times, rendering offscreen, saving by itself every 10 s
    (-AquariaAutoSaveSeconds=10), each with console commands given with -ExecCmds (Aquaria.AutoSave
    is in development builds only), and reads its log and save folder:
      1. A first start, with no save: a new aquarium. It saves on the timer twice, then quits as
         closing its window does, saving on the way out.
      2. The next start goes on from that save (the same game time), and saves again on quitting.
      3. The next start goes on from it, then starts a new aquarium: the save and its backup are set
         aside (quick.set-aside.json and quick.set-aside.backup.json), the map opens again, and
         the new aquarium says what it set aside. The game is then stopped, as a crash would.
      4. The next start finds no save (the one set aside is not loaded again): a new aquarium,
         saved on quitting.
      5. Two copies at once: the first goes on from the save; the second, started while the first
         runs (its log in Saved\Logs\AutoSaveCheck-second.log), finds the save folder held, so it
         neither loads the save nor saves by itself, while the first goes on saving.
    No run may log a warning or an error of the game's (LogAquaria).

    Each run lasts until its log shows its last expected line or it quits by itself (or a time
    limit); a token on each run's command line tells its log from the last run's. The package's
    save folder (Aquaria\Saved\SaveGames\Aquaria) is copied first to Saved\AutoSaveCheck\<time>
    and emptied, so the first run starts with no save, and put back afterwards whatever happens:
    the files the runs wrote are removed and the ones there before copied back. The copy is
    removed once every file is back as it was, and kept (and named) otherwise. It refuses a
    Shipping package (it has no console commands) and a package whose game is already running.
.EXAMPLE
    .\Scripts\AutoSaveCheck.ps1 -Exe Saved\Packaged\Development\Windows\Aquaria.exe
#>
param(
    [Parameter(Mandatory = $true)]
    [string]$Exe,
    # The longest a run may take to show its last expected line or quit, seconds.
    [int]$TimeoutSeconds = 180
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
$saves = Join-Path $saved 'SaveGames\Aquaria'
$latest = Join-Path $saves 'quick.json'
$backup = Join-Path $saves 'quick.backup.json'
$asideLatest = Join-Path $saves 'quick.set-aside.json'
$asideBackup = Join-Path $saves 'quick.set-aside.backup.json'

# The package's saves are copied to disk before anything changes, and put back from that copy,
# which is removed only once every file is back as it was: a run that is cut short leaves them
# there.
$keptDir = Join-Path $root ('Saved\AutoSaveCheck\' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
$kept = @()
if (Test-Path -LiteralPath $saves) {
    $kept = @(Get-ChildItem -LiteralPath $saves -File)
}
if ($kept.Count -gt 0) {
    New-Item -ItemType Directory -Force -Path $keptDir | Out-Null
    foreach ($file in $kept) {
        Copy-Item -LiteralPath $file.FullName -Destination (Join-Path $keptDir $file.Name)
        if ((Get-FileHash -LiteralPath $file.FullName).Hash -ne (Get-FileHash -LiteralPath (Join-Path $keptDir $file.Name)).Hash) {
            throw "Could not copy $($file.FullName) to $keptDir; nothing was changed."
        }
    }
    Write-Host "Kept a copy of the package's saves ($($kept.Count) file(s)) in $keptDir."
}
$secondLog = Join-Path $saved 'Logs\AutoSaveCheck-second.log'

function Get-GameProcess([int]$StarterId) {
    @(Get-CimInstance Win32_Process -Filter "ParentProcessId = $StarterId" -ErrorAction SilentlyContinue |
        Where-Object { $_.ExecutablePath -and $_.ExecutablePath.StartsWith($binaries + '\', [System.StringComparison]::OrdinalIgnoreCase) } |
        ForEach-Object { Get-Process -Id $_.ProcessId -ErrorAction SilentlyContinue })
}

function Read-RunLog([string]$Token, [string]$Path = $log) {
    if (-not (Test-Path -LiteralPath $Path)) { return $null }
    try {
        $stream = [System.IO.File]::Open($Path, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, [System.IO.FileShare]::ReadWrite -bor [System.IO.FileShare]::Delete)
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

$script:problems = @()

# Starts the game with $Commands (and its log at $LogPath, when given); returns its starter process
# and the token on its command line.
function Start-Game([string]$Commands, [string]$LogPath = '') {
    $token = 'AquariaAutoSaveCheck' + [guid]::NewGuid().ToString('N')
    $arguments = @('-RenderOffscreen', '-nosound', '-unattended', '-AquariaAutoSaveSeconds=10', "-ExecCmds=`"$Commands`"", "-$token")
    if ($LogPath) { $arguments += "-abslog=`"$LogPath`"" }
    $starter = Start-Process -FilePath $gameExe -ArgumentList $arguments -PassThru
    return @{ Starter = $starter; Token = $token }
}

# Waits until the game's log at $Path matches $Done (or, with -Quits, until it has quit by itself);
# returns false if it did not within the time limit.
function Wait-Game($Game, [string]$Done, [switch]$Quits, [string]$Path = $log) {
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    while ((Get-Date) -lt $deadline) {
        Start-Sleep -Milliseconds 500
        if ($Quits) {
            if ($Game.Starter.HasExited) { return $true }
            continue
        }
        $text = Read-RunLog $Game.Token $Path
        if ($text -and [regex]::IsMatch($text, $Done)) { return $true }
    }
    return $false
}

# Runs the game with $Commands until its log matches $Done (or, with -Quits, until it has quit by
# itself), then stops it; returns its log's text.
function Invoke-Run([string]$Name, [string]$Commands, [string]$Done, [switch]$Quits, [string]$LogPath = '') {
    $path = if ($LogPath) { $LogPath } else { $log }
    Write-Host "Run '$Name': -ExecCmds=`"$Commands`""
    $game = Start-Game $Commands $LogPath
    try {
        $finished = Wait-Game $game $Done -Quits:$Quits -Path $path
        if ($Quits -and -not $finished) {
            $script:problems += "run '$Name': the game did not quit within $TimeoutSeconds s"
        }
    }
    finally {
        Stop-Run $game.Starter
    }
    $text = Read-RunLog $game.Token $path
    if (-not $text) {
        throw "Run '$Name' wrote no log at $path (or not this run's)."
    }
    if (-not $Quits -and -not [regex]::IsMatch($text, $Done)) {
        $script:problems += "run '$Name': its log never showed '$Done' within $TimeoutSeconds s"
    }
    Test-Absent $Name $text 'LogAquaria: (Warning|Error):'
    return $text
}

# Each pattern must match the log, in order. Returns the matches (or $null for one not found).
function Test-Lines([string]$Name, [string]$Text, [string[]]$Patterns) {
    $at = 0
    $results = @()
    foreach ($pattern in $Patterns) {
        $match = [regex]::new($pattern).Match($Text, $at)
        if (-not $match.Success) {
            $script:problems += "run '$Name': no line matching '$pattern' (in order)"
            $results += $null
            continue
        }
        $line = $Text.Substring($match.Index, [Math]::Min(240, $Text.Length - $match.Index)).Split("`n")[0].Trim()
        Write-Host "  found: $line"
        $at = $match.Index + $match.Length
        $results += $match
    }
    return ,$results
}

function Test-Absent([string]$Name, [string]$Text, [string]$Pattern) {
    if ([regex]::IsMatch($Text, $Pattern)) { $script:problems += "run '$Name': a line matches '$Pattern', which must not be there" }
    else { Write-Host "  absent, as it must be: $Pattern" }
}

function Test-Files([string]$Name, [string[]]$There, [string[]]$NotThere) {
    foreach ($path in $There) {
        if (Test-Path -LiteralPath $path) { Write-Host "  there: $([System.IO.Path]::GetFileName($path))" }
        else { $script:problems += "run '$Name': no $path" }
    }
    foreach ($path in $NotThere) {
        if (Test-Path -LiteralPath $path) { $script:problems += "run '$Name': $path is there, and must not be" }
        else { Write-Host "  not there, as it must be: $([System.IO.Path]::GetFileName($path))" }
    }
}

# The game seconds a match's first group holds, or -1.
function Get-Seconds($Match) {
    if ($Match) { return [double]$Match.Groups[1].Value }
    return -1
}

try {
    if (Test-Path -LiteralPath $saves) {
        Get-ChildItem -LiteralPath $saves -File | Remove-Item -Force
    }

    $text = Invoke-Run 'first start' 'Aquaria.AutoSave status 2, Aquaria.AutoSave quit 25' '' -Quits
    $found = Test-Lines 'first start' $text @(
        '\[AQUARIA\] AutoSave: started a new aquarium \(no save in ',
        '\[AQUARIA\] AutoSave status: on; every 10 s; started yes; continued no;',
        '\[AQUARIA\] AutoSave: saved after 10 s, at ',
        '\[AQUARIA\] AutoSave: saved after 10 s, at ',
        '\[AQUARIA\] AutoSave quit: quitting\.',
        '\[AQUARIA\] AutoSave: saved on quitting, at [^(\r\n]+\((\d+) game seconds\)')
    $firstQuit = Get-Seconds $found[5]
    Test-Files 'first start' @($latest, $backup) @()

    $text = Invoke-Run 'goes on' 'Aquaria.AutoSave status 2, Aquaria.AutoSave quit 6' '' -Quits
    $found = Test-Lines 'goes on' $text @(
        '\[AQUARIA\] AutoSave: continued the save from [^(\r\n]+\((\d+) game seconds\)',
        '\[AQUARIA\] AutoSave status: on; every 10 s; started yes; continued yes;',
        '\[AQUARIA\] AutoSave quit: quitting\.',
        '\[AQUARIA\] AutoSave: saved on quitting, at [^(\r\n]+\((\d+) game seconds\)')
    $continued = Get-Seconds $found[0]
    if ($firstQuit -lt 0 -or $continued -ne $firstQuit) {
        $script:problems += "run 'goes on': it went on from $continued game seconds, not the $firstQuit saved on quitting"
    }
    elseif ((Get-Seconds $found[3]) -le $continued) {
        $script:problems += "run 'goes on': the save on quitting holds no later time than the one it went on from"
    }
    else {
        Write-Host "  went on from the $continued game seconds saved on quitting the run before"
    }
    Test-Files 'goes on' @($latest, $backup) @()

    $text = Invoke-Run 'a new aquarium' 'Aquaria.AutoSave new 4' '\[AQUARIA\] AutoSave: started a new aquarium on request'
    $null = Test-Lines 'a new aquarium' $text @(
        '\[AQUARIA\] AutoSave: continued the save from ',
        '\[AQUARIA\] AutoSave: starting a new aquarium; set aside .*quick\.set-aside\.json and .*quick\.set-aside\.backup\.json\.',
        '\[AQUARIA\] AutoSave new: opening the map again',
        '\[AQUARIA\] AutoSave: started a new aquarium on request \(the one before set aside as quick\.set-aside\.json\)\.')
    Test-Files 'a new aquarium' @($asideLatest, $asideBackup) @($latest, $backup)

    $text = Invoke-Run 'after the new one' 'Aquaria.AutoSave quit 5' '' -Quits
    $null = Test-Lines 'after the new one' $text @(
        '\[AQUARIA\] AutoSave: started a new aquarium \(no save in ',
        '\[AQUARIA\] AutoSave: saved on quitting, at ')
    Test-Absent 'after the new one' $text 'AutoSave: continued'
    Test-Files 'after the new one' @($latest, $asideLatest, $asideBackup) @()

    # 5. Two copies at once: the first goes on from the save; the second, started while the first
    #    runs, neither loads it nor saves by itself.
    Write-Host "Run 'two copies': the first, -ExecCmds=`"Aquaria.AutoSave quit 90`""
    $first = Start-Game 'Aquaria.AutoSave quit 90'
    try {
        if (-not (Wait-Game $first '\[AQUARIA\] AutoSave: continued the save from ')) {
            $script:problems += "run 'two copies': the first copy did not go on from the save within $TimeoutSeconds s"
        }
        # The first saves its own aquarium every 10 s meanwhile, so quick.json changes: the second
        # copy's log says it neither loaded nor saved.
        $text = Invoke-Run 'two copies' 'Aquaria.AutoSave status 2, Aquaria.AutoSave quit 6' '' -Quits -LogPath $secondLog
        $null = Test-Lines 'two copies' $text @(
            '\[AQUARIA\] AutoSave: off: another copy of the game saves to ',
            '\[AQUARIA\] AutoSave status: off \(another copy of the game\); every 10 s; started yes; continued no;',
            '\[AQUARIA\] AutoSave quit: quitting\.')
        Test-Absent 'two copies' $text 'AutoSave: (continued|saved)'
    }
    finally {
        Stop-Run $first.Starter
    }
    $text = Read-RunLog $first.Token
    if ($text) {
        $null = Test-Lines 'two copies (the first)' $text @(
            '\[AQUARIA\] AutoSave: continued the save from ',
            '\[AQUARIA\] AutoSave: saved after 10 s, at ')
        Test-Absent 'two copies (the first)' $text 'LogAquaria: (Warning|Error):'
    }
    else { $script:problems += "run 'two copies': the first copy wrote no log at $log" }
}
finally {
    # Put back from the copy on disk; keep the copy unless every file is back as it was.
    $notBack = @()
    try {
        if (Test-Path -LiteralPath $saves) {
            Get-ChildItem -LiteralPath $saves -File | Remove-Item -Force -ErrorAction Stop
        }
    }
    catch { $notBack += "could not empty $saves ($_)" }
    if ($kept.Count -gt 0) {
        try { New-Item -ItemType Directory -Force -Path $saves | Out-Null } catch { $notBack += "could not make $saves ($_)" }
        foreach ($file in $kept) {
            $copy = Join-Path $keptDir $file.Name
            $target = Join-Path $saves $file.Name
            try {
                Copy-Item -LiteralPath $copy -Destination $target -Force -ErrorAction Stop
                if ((Get-FileHash -LiteralPath $target).Hash -ne (Get-FileHash -LiteralPath $copy).Hash) { $notBack += "$target differs from its copy" }
            }
            catch { $notBack += "could not put back $target ($_)" }
        }
    }
    if ($notBack.Count -eq 0) {
        if ($kept.Count -gt 0) { Remove-Item -LiteralPath $keptDir -Recurse -Force -ErrorAction SilentlyContinue }
        Write-Host "Put back the package's saves as they were ($($kept.Count) file(s))."
    }
    else {
        $script:problems += $notBack
        $script:problems += "the package's saves are kept in ${keptDir}; copy them back into $saves"
    }
}

if ($script:problems.Count -gt 0) {
    Write-Host "FAILED:"
    $script:problems | ForEach-Object { Write-Host "  - $_" }
    exit 1
}
Write-Host "OK: a first start began a new aquarium and saved it on the timer and on quitting; the next start went on from that save; a new aquarium set the saves aside and began again; the start after it began new; a second copy neither loaded nor saved while the first went on saving."
exit 0
