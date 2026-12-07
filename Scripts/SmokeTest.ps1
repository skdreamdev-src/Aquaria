<#
.SYNOPSIS
    Start a packaged AQUARIA, check that it keeps running, close it and look for crash reports (M29).
.DESCRIPTION
    For a package that has no capture run, above all a Shipping one, which has no log, console or
    capture: this is the check that it starts and runs. -Exe is the package's starter,
    <package>\Aquaria.exe, which runs the game itself (Aquaria\Binaries\Win64\Aquaria*.exe) and
    waits for it.

    It refuses to start while a game from the same package is running (it could not tell the two
    apart, and would count the other's crash reports). It starts the starter rendering offscreen
    (no window shown) at 1280x720 with -AquariaNoAutoSave (M34: it neither goes on from a save there
    nor writes one), waits -Seconds, and fails if the game, the starter's child, has
    exited by then (it never quits by itself). Then it asks the game to close and stops it if it has
    not within 20 s (rendering offscreen it has no window to close, so it is stopped), and fails if
    a crash report was written while it ran:
      Development: <package>\Aquaria\Saved\Crashes
      Shipping:    %LOCALAPPDATA%\Aquaria\Saved\Crashes (a Shipping desktop game counts as installed)
    Whatever happens, Ctrl+C included, it stops the game and the starter it started, and nothing
    else. It also lists what the run wrote into that Saved folder. It deletes nothing.

    A Development package can say more: Scripts\Capture.ps1 -Exe runs its capture.
.EXAMPLE
    .\Scripts\SmokeTest.ps1 -Exe Saved\Packaged\Shipping\Windows\Aquaria.exe
#>
param(
    [Parameter(Mandatory = $true)]
    [string]$Exe,
    [ValidateRange(10, 3600)]
    [int]$Seconds = 60
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Common.ps1')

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
$isShipping = Test-Path -LiteralPath (Join-Path $binaries 'Aquaria-Win64-Shipping.exe')
$saved = if ($isShipping) { Join-Path $env:LOCALAPPDATA 'Aquaria\Saved' } else { Join-Path (Split-Path $gameExe) 'Aquaria\Saved' }
$crashes = Join-Path $saved 'Crashes'

# A game from this package already running would be taken for this one.
$already = @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith($binaries + '\', [System.StringComparison]::OrdinalIgnoreCase) })
if ($already.Count -gt 0) {
    throw ("A game from this package is already running (pid {0}). Close it first." -f (($already | ForEach-Object { $_.Id }) -join ', '))
}

# The game is the starter's child (the starter waits for it); Windows keeps the parent's id even
# after the parent has gone. Only a child run from the package's binaries: Windows reuses process
# ids, so a process whose parent has exited may name the starter's id as its parent.
function Get-GameProcess([int]$StarterId) {
    @(Get-CimInstance Win32_Process -Filter "ParentProcessId = $StarterId" -ErrorAction SilentlyContinue |
        Where-Object { $_.ExecutablePath -and $_.ExecutablePath.StartsWith($binaries + '\', [System.StringComparison]::OrdinalIgnoreCase) } |
        ForEach-Object { Get-Process -Id $_.ProcessId -ErrorAction SilentlyContinue })
}

$startTime = Get-Date
$problems = @()
Write-Host ("Starting {0} ({1}) for {2} s; its Saved folder: {3}" -f $gameExe, $(if ($isShipping) { 'Shipping' } else { 'Development' }), $Seconds, $saved)
$starter = Start-Process -FilePath $gameExe -ArgumentList '-RenderOffscreen', '-windowed', '-ResX=1280', '-ResY=720', '-ForceRes', '-nosound', '-unattended', '-AquariaNoAutoSave' -PassThru
try {
    Start-Sleep -Seconds $Seconds
    $games = @(Get-GameProcess $starter.Id)
    if ($games.Count -eq 0) {
        $exitCode = if ($starter.HasExited) { $starter.ExitCode } else { 'still running, with no game' }
        $problems += "the game was not running after $Seconds s (the starter: $exitCode)"
    }
    else {
        foreach ($game in $games) {
            Write-Host ("  running: {0} (pid {1}, {2:N0} MB, {3:N0} s of CPU)" -f $game.ProcessName, $game.Id, ($game.WorkingSet64 / 1MB), $game.TotalProcessorTime.TotalSeconds)
            $null = $game.CloseMainWindow()
        }
        foreach ($game in $games) {
            if (-not $game.WaitForExit(20000)) {
                Write-Host "  it did not close within 20 s (offscreen, it has no window to close); stopping it"
                Stop-Process -Id $game.Id -Force
            }
        }
    }
}
finally {
    # Also after Ctrl+C or an error: nothing this run started is left running unseen.
    foreach ($game in @(Get-GameProcess $starter.Id)) {
        if (-not $game.HasExited) {
            Stop-Process -Id $game.Id -Force -ErrorAction SilentlyContinue
        }
    }
    if (-not $starter.HasExited -and -not $starter.WaitForExit(20000)) {
        Stop-Process -Id $starter.Id -Force -ErrorAction SilentlyContinue
    }
}

$newCrashes = @(Get-ChildItem -LiteralPath $crashes -Directory -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -ge $startTime })
if ($newCrashes.Count -gt 0) {
    $problems += "$($newCrashes.Count) crash report(s) in $crashes"
}
$written = @(Get-ChildItem -LiteralPath $saved -Recurse -File -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -ge $startTime })
Write-Host "  written in $saved during the run: $($written.Count) file(s)"
$written | Select-Object -First 10 | ForEach-Object { Write-Host "    $($_.FullName.Substring($saved.Length + 1))" }

if ($problems.Count -gt 0) {
    Write-Host "FAILED: $($problems -join '; ')."
    exit 1
}
Write-Host "OK: the game ran for $Seconds s and closed without a crash report."
exit 0
