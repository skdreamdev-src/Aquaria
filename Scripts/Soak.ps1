<#
.SYNOPSIS
    Run a packaged Development AQUARIA for a long time, fast, and check that it stays sound (M32).
.DESCRIPTION
    Starts the package's game rendering offscreen at 1280x720 with -AquariaSoak=<Out>.
    UAquariaSoakSubsystem fills the room with -Tanks aquariums and runs the simulation at -Speed
    game seconds a real second (21600, the game's fastest, is 6 game hours) for -Minutes real
    minutes. Meanwhile it looks after the aquariums as a careful player would (feeding, dead fish,
    water changes, media, plants, glass, service; -NoCare leaves them alone), moves through the
    panels, the aquariums and the views, and saves and loads every -SaveDays game days, into
    <Out>\Saves (never the player's saves). Every -SampleSeconds it samples the memory, the
    objects, the frame rate and the fish, and checks every aquarium's state. It counts every
    warning and error logged meanwhile. Then it judges the run, writes report.json, logs
    "[AQUARIA] Soak OK" (or FAILED) and quits.

    The frame rate it samples is not judged. It reads the frame limit (60 by default) only while
    Windows gives the game the 1 ms timer it asks for. Windows 11 need not, for a process the user
    can neither see nor hear: with the screen switched off (found in M38), the engine's frame
    limiter sleeps 15.6 ms at a time and the rate reads about 48 FPS, though a frame needs far less.

    This runner refuses to start while a game from the same package runs. It samples the game
    process from outside every 30 s into process.csv: its memory, handles and threads. It waits
    up to -Minutes plus 15 minutes, then stops the game it started and nothing else. It copies the
    log to <Out>\soak.log, and exits 1 unless all of these hold:
      - the game exited with code 0 (a crash after the engine closed its log is reported, not counted);
      - the log has "[AQUARIA] Soak OK" and report.json says the run succeeded;
      - no crash report was written (<package>\Aquaria\Saved\Crashes);
      - the game's handles and threads did not grow from the run's second quarter to its last
        (by more than 1000 handles or 25%, 20 threads or 25%);
      - the log's lines outside the game's own count (before it began counting and after it
        stopped) hold no error, and no warning but those this script accepts ($accepted, each with
        its reason).
    It deletes nothing.

    A Shipping game has no soak run: package Development (Scripts\Package.ps1).
.EXAMPLE
    .\Scripts\Soak.ps1 -Minutes 5 -Out Saved\Soak\short
.EXAMPLE
    .\Scripts\Soak.ps1 -Minutes 60
#>
param(
    # The package's starter, <package>\Aquaria.exe, of a Development package.
    [string]$Exe = 'Saved\Packaged\Development\Windows\Aquaria.exe',
    [string]$Out,
    [ValidateRange(1, 1440)]
    [double]$Minutes = 60,
    [ValidateRange(1, 4)]
    [int]$Tanks = 4,
    [ValidateRange(1, 21600)]
    [double]$Speed = 21600,
    [ValidateRange(5, 300)]
    [double]$SampleSeconds = 15,
    [ValidateRange(0, 365)]
    [int]$SaveDays = 30,
    [switch]$NoCare
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Common.ps1')

# Warnings accepted outside the game's own count, and why. Each is matched as a regular expression
# against the line after its time stamp.
$accepted = @(
    @{ Pattern = '^LogRHI: Warning: Out of date driver found\.'; Reason = "the graphics driver of the machine that runs it is older than the engine suggests (an open item: update it)" },
    @{ Pattern = '^LogRHI: Warning: Running with bad GPU drivers but warning dialog will not be shown'; Reason = 'the same driver: -unattended leaves out the dialog the engine would show' }
)

$root = Split-Path (Get-AquariaProjectFile)
$gameExe = if ([System.IO.Path]::IsPathRooted($Exe)) { $Exe } else { Join-Path $root $Exe }
if (-not (Test-Path -LiteralPath $gameExe)) {
    throw "No game at $gameExe (Scripts\Package.ps1 makes one)."
}
$gameExe = (Resolve-Path -LiteralPath $gameExe).Path
$binaries = Join-Path (Split-Path $gameExe) 'Aquaria\Binaries\Win64'
if (-not (Test-Path -LiteralPath $binaries)) {
    throw "$gameExe is not a package's starter: there is no Aquaria\Binaries\Win64 beside it. Give <package>\Aquaria.exe."
}
if (Test-Path -LiteralPath (Join-Path $binaries 'Aquaria-Win64-Shipping.exe')) {
    throw "$gameExe is a Shipping game, which has no soak run (it would never quit); package Development."
}
$saved = Join-Path (Split-Path $gameExe) 'Aquaria\Saved'
$crashes = Join-Path $saved 'Crashes'

$already = @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith($binaries + '\', [System.StringComparison]::OrdinalIgnoreCase) })
if ($already.Count -gt 0) {
    throw ("A game from this package is already running (pid {0}). Close it first." -f (($already | ForEach-Object { $_.Id }) -join ', '))
}

if (-not $Out) {
    $Out = Join-Path $root ('Saved\Soak\' + (Get-Date -Format 'yyyyMMdd-HHmm'))
}
elseif (-not [System.IO.Path]::IsPathRooted($Out)) {
    $Out = Join-Path $root $Out
}
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$logFile = Join-Path $root 'Saved\Logs\Soak.log'
$csv = Join-Path $Out 'process.csv'

# The game is the starter's child (the starter waits for it): only a child run from the package's
# binaries, as Windows reuses process ids and a process whose parent has exited keeps that
# parent's id, so another program may name the starter's id as its parent.
function Get-GameProcess([int]$StarterId) {
    @(Get-CimInstance Win32_Process -Filter "ParentProcessId = $StarterId" -ErrorAction SilentlyContinue |
        Where-Object { $_.ExecutablePath -and $_.ExecutablePath.StartsWith($binaries + '\', [System.StringComparison]::OrdinalIgnoreCase) } |
        ForEach-Object { Get-Process -Id $_.ProcessId -ErrorAction SilentlyContinue })
}

# The median of a list of numbers.
function Get-Median([double[]]$Values) {
    $sorted = @($Values | Sort-Object)
    $n = $sorted.Count
    if ($n -eq 0) { return 0 }
    if ($n % 2 -eq 1) { return $sorted[[int][math]::Floor($n / 2)] }
    return ($sorted[$n / 2 - 1] + $sorted[$n / 2]) / 2
}

# Growth from the second quarter's median to the last's, or $null with fewer than 8 values.
function Get-Growth([double[]]$Values) {
    if ($Values.Count -lt 8) { return $null }
    $quarter = [int][math]::Floor($Values.Count / 4)
    $from = Get-Median $Values[$quarter..(2 * $quarter - 1)]
    $to = Get-Median $Values[($Values.Count - $quarter)..($Values.Count - 1)]
    return @{ From = $from; To = $to }
}

# Quoted when it holds a space: Start-Process passes its arguments as one line.
function Format-Argument([string]$Name, [string]$Value) {
    if ($Value -match '\s') { return "$Name=`"$Value`"" }
    return "$Name=$Value"
}

$gameArgs = @(
    '-RenderOffscreen', '-windowed', '-ResX=1280', '-ResY=720', '-ForceRes', '-unattended', '-nopause', '-nosplash', '-nosound',
    (Format-Argument '-abslog' $logFile), (Format-Argument '-AquariaSoak' $Out),
    "-AquariaSoakMinutes=$Minutes", "-AquariaSoakTanks=$Tanks", "-AquariaSoakSpeed=$Speed",
    "-AquariaSoakSampleSeconds=$SampleSeconds", "-AquariaSoakSaveDays=$SaveDays", "-AquariaSoakCare=$(if ($NoCare) { 0 } else { 1 })"
) -join ' '

$startTime = Get-Date
$timeoutSeconds = $Minutes * 60 + 900
$problems = @()
$samples = @()
Write-Host ("Soaking {0} for {1} min ({2} aquarium(s), {3} game seconds a second) into {4}" -f $gameExe, $Minutes, $Tanks, $Speed, $Out)
$starter = Start-Process -FilePath $gameExe -ArgumentList $gameArgs -PassThru
# Kept so the exit code can be read once it has exited.
$null = $starter.Handle
$timedOut = $false
try {
    'seconds,working_set_mb,private_mb,handles,threads' | Set-Content -LiteralPath $csv -Encoding ascii
    while (-not $starter.HasExited) {
        $elapsed = ((Get-Date) - $startTime).TotalSeconds
        if ($elapsed -gt $timeoutSeconds) {
            $timedOut = $true
            break
        }
        foreach ($game in @(Get-GameProcess $starter.Id)) {
            $game.Refresh()
            if (-not $game.HasExited) {
                $sample = [pscustomobject]@{
                    Seconds = [math]::Round($elapsed); WorkingSetMb = [math]::Round($game.WorkingSet64 / 1MB, 1); PrivateMb = [math]::Round($game.PrivateMemorySize64 / 1MB, 1)
                    Handles = $game.HandleCount; Threads = $game.Threads.Count
                }
                $samples += $sample
                ('{0},{1},{2},{3},{4}' -f $sample.Seconds, $sample.WorkingSetMb, $sample.PrivateMb, $sample.Handles, $sample.Threads) | Add-Content -LiteralPath $csv -Encoding ascii
            }
        }
        $null = $starter.WaitForExit(30000)
    }
}
finally {
    # Also after Ctrl+C, an error or the time out: nothing this run started is left running.
    foreach ($game in @(Get-GameProcess $starter.Id)) {
        if (-not $game.HasExited) {
            Stop-Process -Id $game.Id -Force -ErrorAction SilentlyContinue
        }
    }
    if (-not $starter.HasExited -and -not $starter.WaitForExit(20000)) {
        Stop-Process -Id $starter.Id -Force -ErrorAction SilentlyContinue
    }
}
if ($timedOut) {
    $problems += "the game had not finished after $([math]::Round($timeoutSeconds / 60)) min; it was stopped"
}
$exitCode = if ($starter.HasExited) { $starter.ExitCode } else { $null }
Write-Host "Log: $logFile (game exit code $exitCode)"

$wroteLog = (Test-Path -LiteralPath $logFile) -and (Get-Item -LiteralPath $logFile).LastWriteTime -ge $startTime
if (-not $wroteLog) {
    $problems += 'this run wrote no log'
}
$log = if ($wroteLog) { @(Get-Content -LiteralPath $logFile) } else { @() }
if ($wroteLog) {
    Copy-Item -LiteralPath $logFile -Destination (Join-Path $Out 'soak.log') -Force
}
if (-not $timedOut -and $exitCode -ne 0) {
    $tail = $log | Select-Object -Last 3
    $closedCleanly = [bool]($tail | Select-String -SimpleMatch -Quiet 'LogExit: Exiting.') -and [bool]($tail | Select-String -SimpleMatch -Quiet 'Log file closed')
    if ($closedCleanly) {
        Write-Host "WARNING: the game exited with code $exitCode after it had shut down and closed its log (the graphics driver's teardown); not counted."
    }
    else {
        $problems += "the game exited with code $exitCode"
    }
}

# The log: the game judged what it counted; the lines outside its count are judged here.
if ($wroteLog) {
    if (-not ($log | Select-String -SimpleMatch -Quiet '[AQUARIA] Soak OK')) {
        $problems += "the log has no '[AQUARIA] Soak OK' line"
    }
    $countFrom = -1
    for ($i = 0; $i -lt $log.Count; $i++) {
        if ($log[$i].Contains('[AQUARIA] Soak: counting warnings and errors')) { $countFrom = $i }
    }
    $countTo = $log.Count
    if ($countFrom -ge 0) {
        for ($i = $countFrom + 1; $i -lt $log.Count; $i++) {
            if ($log[$i].Contains('[AQUARIA] Soak: stopped counting')) { $countTo = $i; break }
        }
    }
    else {
        $problems += 'the game never began counting warnings and errors'
    }
    $outside = @()
    for ($i = 0; $i -lt $log.Count; $i++) {
        if ($i -ge $countFrom -and $i -le $countTo -and $countFrom -ge 0) { continue }
        $line = $log[$i] -replace '^\[[^\]]*\]\[\s*\d+\]', ''
        if ($line -notmatch '^\w+: (Warning|Error|Fatal):') { continue }
        $reason = ($accepted | Where-Object { $line -match $_.Pattern } | Select-Object -First 1).Reason
        if ($reason) {
            Write-Host "  accepted: $line ($reason)"
        }
        else {
            $outside += $line
        }
    }
    foreach ($line in ($outside | Select-Object -First 20)) {
        Write-Host "  outside the game's count: $line"
    }
    if ($outside.Count -gt 0) {
        $problems += "$($outside.Count) warning or error line(s) outside the game's count"
    }
    $log | Select-String -SimpleMatch '[AQUARIA] Soak' | Where-Object { $_.Line -notmatch 'Soak: \d+ s, [\d.]+ game days:' } |
        ForEach-Object { Write-Host "  $($_.Line -replace '^.*\[AQUARIA\] ', '')" }
}

# The report.
$reportPath = Join-Path $Out 'report.json'
if (-not (Test-Path -LiteralPath $reportPath)) {
    $problems += 'no report.json was written'
}
elseif ((Get-Item -LiteralPath $reportPath).LastWriteTime -lt $startTime) {
    # An -Out used before: its report is an earlier run's.
    $problems += "this run wrote no report.json (the one in $Out is from an earlier run)"
}
else {
    $report = Get-Content -LiteralPath $reportPath -Raw | ConvertFrom-Json
    if (-not $report.succeeded) {
        $problems += "the report says it failed: $(@($report.failures) -join '; ')"
    }
    $first = $report.samples | Select-Object -First 1
    $last = $report.samples | Select-Object -Last 1
    Write-Host ("Machine: {0}; {1} ({2}, driver {3})" -f $report.machine.cpu, $report.machine.gpu, $report.machine.rhi, $report.machine.gpu_driver)
    Write-Host ("Ran {0:N0} s with {1} aquarium(s), from {2:N1} to {3:N1} game days; {4} samples; {5} saves and loads" -f $report.run_seconds, $report.aquariums, $report.start_game_day, $report.end_game_day, @($report.samples).Count, @($report.saves).Count)
    if ($first -and $last) {
        Write-Host ("  committed {0:N0} -> {1:N0} MB; in RAM {2:N0} -> {3:N0} MB; objects {4} -> {5}; fish {6} -> {7} ({8} died); {9:N1} -> {10:N1} FPS" -f `
            $first.committed_mb, $last.committed_mb, $first.physical_mb, $last.physical_mb, $first.objects, $last.objects, $first.fish_alive, $last.fish_alive, $last.deaths, $first.fps, $last.fps)
    }
    $care = $report.care
    Write-Host ("  care: {0} installed, {1} fish bought ({2} stocking(s)), {3} feedings, {4} water changes, {5} media rinsed, {6} replaced, {7} plants trimmed, {8} services, {9} refills, {10} buffer doses, {11} dead fish removed; {12} not affordable or refused, {13} failed" -f `
        $care.installed, $care.fish_bought, $care.stockings, $care.feedings, $care.water_changes, $care.media_rinsed, $care.media_replaced, $care.plants_trimmed, $care.services, $care.feeder_refills, $care.buffer_doses, $care.dead_fish_removed, $care.not_affordable, $care.failed)
    $causes = @($report.deaths_by_cause.PSObject.Properties | ForEach-Object { "$($_.Name) $($_.Value)" })
    if ($causes.Count -gt 0) { Write-Host "  deaths by cause: $($causes -join ', ')" }
    foreach ($failure in $report.failures) { Write-Host "  failure: $failure" }
    foreach ($note in $report.notes) { Write-Host "  note: $note" }
}

# The process, from outside.
if ($samples.Count -gt 0) {
    $handles = Get-Growth ([double[]]@($samples | ForEach-Object { $_.Handles }))
    $threads = Get-Growth ([double[]]@($samples | ForEach-Object { $_.Threads }))
    $private = Get-Growth ([double[]]@($samples | ForEach-Object { $_.PrivateMb }))
    if ($handles) {
        Write-Host ("Process: handles {0:N0} -> {1:N0}, threads {2:N0} -> {3:N0}, private memory {4:N0} -> {5:N0} MB (medians of the second quarter and the last of {6} samples)" -f `
            $handles.From, $handles.To, $threads.From, $threads.To, $private.From, $private.To, $samples.Count)
        if ($handles.To - $handles.From -gt [math]::Max(1000, 0.25 * $handles.From)) {
            $problems += ("the game's handles grew from {0:N0} to {1:N0}" -f $handles.From, $handles.To)
        }
        if ($threads.To - $threads.From -gt [math]::Max(20, 0.25 * $threads.From)) {
            $problems += ("the game's threads grew from {0:N0} to {1:N0}" -f $threads.From, $threads.To)
        }
    }
    else {
        Write-Host "Process: $($samples.Count) sample(s), too few to measure growth"
    }
}
else {
    $problems += 'the game process was never sampled'
}

$newCrashes = @(Get-ChildItem -LiteralPath $crashes -Directory -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -ge $startTime })
if ($newCrashes.Count -gt 0) {
    $problems += "$($newCrashes.Count) crash report(s) in $crashes"
}

if ($problems.Count -gt 0) {
    Write-Host "FAILED: $($problems -join '; ')."
    exit 1
}
Write-Host "OK: soak in $Out"
exit 0
