<#
.SYNOPSIS
    Run the game rendered offscreen, measure its frame times at each quality level and take
    screenshots (M28).
.DESCRIPTION
    Starts the game (the editor binary with -game, on uncooked content) with a graphics device,
    offscreen, at the resolution asked, and -AquariaCapture=<Out>: UAquariaCaptureSubsystem sets
    the room up (midday, the simulation paused, -Tanks aquariums; with -SimSpeed it runs while each
    level is measured, and the report gives the game time it ran and the fish alive; with -Air the
    air pumps run throughout, so the bubbles show), and for each quality level waits
    until no shader compiles and nothing streams, measures the frame, game, render, RHI and GPU
    times for -Seconds, takes a screenshot and logs the GPU's passes (ProfileGPU). Then it
    screenshots the four views, writes report.json and quits.

    With -Video it then records a video of that many seconds: the front view with the camera
    drifting and the interface hidden, every frame written to Out\video, the game's clock stepping
    1/30 s a frame however long a frame takes, so it plays smoothly even where the game itself
    would not (at Epic on this machine). ffmpeg makes the frames Out\video.mp4 (H.264), and the
    frames are removed unless -KeepFrames.

    The first run compiles the game's shaders for this machine and can take many minutes; later
    runs reuse them.

    This runner copies the run's log into Out, extracts the ProfileGPU tables into
    profilegpu.txt, prints the report's summary, and exits 1 unless the log has
    "[AQUARIA] Capture OK" and report.json says it succeeded. A crash after the engine has shut
    down and closed its log is reported and not counted (see RunEditorScript.ps1 -Render).

    Measured with the editor binary, the game thread carries editor code: its CPU times are
    higher than a packaged game's. The GPU's are the same. -Exe runs a packaged Development game
    instead (Scripts\Package.ps1; a Shipping game has no capture run).
.EXAMPLE
    .\Scripts\Capture.ps1
.EXAMPLE
    .\Scripts\Capture.ps1 -Tanks 4 -Quality 1,3 -Seconds 20 -Out Saved\Capture\four
.EXAMPLE
    .\Scripts\Capture.ps1 -Out Saved\Capture\tsr -AntiAliasing tsr -NoViews
.EXAMPLE
    .\Scripts\Capture.ps1 -Exe Saved\Packaged\Development\Windows\Aquaria.exe -Out Saved\Capture\packaged
.EXAMPLE
    .\Scripts\Capture.ps1 -Quality 3 -Seconds 1 -NoViews -Air -SimSpeed 1 -Video 30
#>
param(
    [string]$Out,
    [ValidateRange(1, 4)]
    [int]$Tanks = 1,
    # The levels, 0 (Low) .. 3 (Epic): a list (-Quality 1,3) or one comma-separated text ('1,3'), which is
    # what a list becomes under powershell -File. The game checks them.
    [object[]]$Quality = @(0, 1, 2, 3),
    [ValidateRange(1, 120)]
    [double]$Seconds = 10,
    [int]$ResX = 1920,
    [int]$ResY = 1080,
    [switch]$NoViews,
    # How edges are smoothed: auto (the game's choice for this graphics card), tsr, taa, fxaa or off.
    [ValidateSet('auto', 'tsr', 'taa', 'fxaa', 'off')]
    [string]$AntiAliasing = 'auto',
    # More arguments for the game, to compare settings: e.g. -EngineArgs '-ExecCmds="r.SSR.Quality 0"'
    # (console variables the capture does not set itself).
    [string[]]$EngineArgs = @(),
    # A packaged Development game to run instead of the editor binary.
    [string]$Exe,
    # How fast the simulation runs while each level is measured (paused otherwise), game seconds a
    # real second: 0 keeps it paused (the default); 21600 is the game's fastest (6 h/s), to measure
    # the simulation's cost and run its events. The picture then changes with the time of day.
    [ValidateRange(0, 21600)]
    [double]$SimSpeed = 0,
    # Run every aquarium's air pumps throughout, so the bubbles show (by default each keeps its mode,
    # and the starter's rests while its light is on).
    [switch]$Air,
    # Record a video this many seconds long after the measuring and the views (0: none). Pair it with
    # -SimSpeed 1, so the simulation runs in real time, and -Air, so the bubbles show.
    [ValidateRange(0, 120)]
    [double]$Video = 0,
    # Keep the video's frames (a few MB each) after video.mp4 is made.
    [switch]$KeepFrames,
    # ffmpeg, which makes the video: by default the one on the PATH.
    [string]$Ffmpeg,
    [string]$EngineDir
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Common.ps1')

if ($Video -gt 0) {
    if (-not $Ffmpeg) { $Ffmpeg = (Get-Command ffmpeg -ErrorAction SilentlyContinue).Source }
    if (-not $Ffmpeg -or -not (Test-Path -LiteralPath $Ffmpeg)) { throw 'A video needs ffmpeg: install it (winget install ffmpeg) or pass -Ffmpeg <ffmpeg.exe>.' }
}
$project = Get-AquariaProjectFile
$root = Split-Path $project
if ($Exe) {
    $gameCmd = if ([System.IO.Path]::IsPathRooted($Exe)) { $Exe } else { Join-Path $root $Exe }
    if (-not (Test-Path -LiteralPath $gameCmd)) { throw "No game at $gameCmd (Scripts\Package.ps1 makes one)." }
    # A Shipping game has no capture run: it would never quit, and this script would wait for ever.
    $shippingGame = Join-Path (Split-Path $gameCmd) 'Aquaria\Binaries\Win64\Aquaria-Win64-Shipping.exe'
    if ((Test-Path -LiteralPath $shippingGame) -or ((Split-Path $gameCmd -Leaf) -like '*-Shipping.exe')) {
        throw "$gameCmd is a Shipping game, which has no capture run; package Development, or check a Shipping game with Scripts\SmokeTest.ps1."
    }
    $gameArgs = @()
}
else {
    $gameCmd = Get-AquariaEditorCmd $EngineDir
    $gameArgs = @($project, '-game')
}
if (-not $Out) {
    $Out = Join-Path $root ("Saved\Capture\" + (Get-Date -Format 'yyyyMMdd-HHmmss') + "-tanks$Tanks")
}
elseif (-not [System.IO.Path]::IsPathRooted($Out)) {
    $Out = Join-Path $root $Out
}
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$logFile = Join-Path $root 'Saved\Logs\Capture.log'
$startTime = Get-Date

$editorArgs = $gameArgs + @(
    # -ForceRes: without it the engine shrinks a window that does not fit the desktop (1920x1080
    # on a 1920x1080 desktop becomes 888x500).
    '-RenderOffscreen', '-windowed', "-ResX=$ResX", "-ResY=$ResY", '-ForceRes',
    '-unattended', '-nopause', '-nosplash', '-nosound', "-abslog=$logFile",
    "-AquariaCapture=$Out", "-AquariaCaptureTanks=$Tanks", "-AquariaCaptureQuality=$((($Quality -join ',') -replace '\s', ''))",
    "-AquariaCaptureSeconds=$Seconds", "-AquariaCaptureViews=$(if ($NoViews) { 0 } else { 1 })", "-AquariaCaptureAA=$AntiAliasing",
    "-AquariaCaptureSpeed=$SimSpeed", "-AquariaCaptureAir=$(if ($Air) { 1 } else { 0 })", "-AquariaCaptureVideo=$Video"
) + $EngineArgs
Write-Host "Capturing into $Out (this can take many minutes the first time: shaders compile)"
# Piped so PowerShell waits for a packaged game too (a windowed program, which & alone does not wait for).
& $gameCmd @editorArgs | Out-Null
$editorExit = $LASTEXITCODE
Write-Host "Log: $logFile (game exit code $editorExit)"

$problems = @()
$wroteLog = (Test-Path -LiteralPath $logFile) -and (Get-Item -LiteralPath $logFile).LastWriteTime -ge $startTime
if ($editorExit -ne 0) {
    $closedCleanly = $false
    if ($wroteLog) {
        $tail = Get-Content -LiteralPath $logFile -Tail 3
        $closedCleanly = [bool]($tail | Select-String -SimpleMatch -Quiet 'LogExit: Exiting.') -and [bool]($tail | Select-String -SimpleMatch -Quiet 'Log file closed')
    }
    if ($closedCleanly) {
        Write-Host "WARNING: the game exited with code $editorExit after it had shut down and closed its log (the graphics driver's teardown); not counted."
    }
    else {
        $problems += "the game exited with code $editorExit"
    }
}
if (-not $wroteLog) {
    $problems += 'this run wrote no log'
}
else {
    Copy-Item -LiteralPath $logFile -Destination (Join-Path $Out 'capture.log') -Force
    $log = Get-Content -LiteralPath $logFile
    if (-not ($log | Select-String -SimpleMatch -Quiet '[AQUARIA] Capture OK')) {
        $problems += "the log has no '[AQUARIA] Capture OK' line"
        $log | Select-String -SimpleMatch '[AQUARIA] Capture FAILED' | ForEach-Object { Write-Host "  $($_.Line)" }
    }
    # The ProfileGPU tables: the lines the RHI logs after each request.
    $gpuLines = $log | Select-String -Pattern 'ProfileGPU at quality|LogRHI:' | ForEach-Object { $_.Line }
    $gpuLines | Set-Content -LiteralPath (Join-Path $Out 'profilegpu.txt') -Encoding utf8
    $log | Select-String -SimpleMatch '[AQUARIA] Capture' | ForEach-Object { Write-Host "  $($_.Line -replace '^.*\[AQUARIA\] ', '')" }
}
$reportPath = Join-Path $Out 'report.json'
if (-not (Test-Path -LiteralPath $reportPath)) {
    $problems += 'no report.json was written'
}
else {
    $report = Get-Content -LiteralPath $reportPath -Raw | ConvertFrom-Json
    if (-not $report.succeeded) {
        $problems += "the report says it failed: $($report.failure)"
    }
    Write-Host ("Machine: {0}; {1} ({2}, {3}); {4}; {5} aquarium(s); anti-aliasing {6}; simulation speed {7}" -f $report.machine.cpu, $report.machine.gpu, $report.machine.rhi, $report.machine.feature_level, $report.resolution, $report.aquariums, $report.anti_aliasing, $report.simulation_speed)
    foreach ($level in $report.levels) {
        Write-Host ("  quality {0}: {1:N1} FPS; frame {2:N2} ms (p95 {3:N2}); game {4:N2}, render {5:N2}, GPU {6:N2} ms" -f `
            $level.quality, $level.fps_mean, $level.frame_ms.mean, $level.frame_ms.p95, $level.game_thread_ms.mean, $level.render_thread_ms.mean, $level.gpu_ms.mean)
    }
    foreach ($note in $report.notes) { Write-Host "  note: $note" }
}
if ($Video -gt 0 -and $problems.Count -eq 0) {
    $frameDir = Join-Path $Out $report.video.folder
    $frames = @(Get-ChildItem -LiteralPath $frameDir -Filter 'frame_*.png' -ErrorAction SilentlyContinue)
    if ($frames.Count -eq 0 -or $frames.Count -ne [int]$report.video.frames) {
        $problems += "the video has $($frames.Count) frame(s) where $($report.video.frames) were asked for"
    }
    else {
        # H.264 in 4:2:0, which browsers (and GitHub) play.
        $videoFile = Join-Path $Out 'video.mp4'
        & $Ffmpeg -hide_banner -loglevel error -y -framerate $report.video.fps -i (Join-Path $frameDir 'frame_%05d.png') `
            -c:v libx264 -preset slow -crf 20 -pix_fmt yuv420p -movflags +faststart $videoFile
        if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $videoFile)) {
            $problems += "ffmpeg could not make video.mp4 (exit code $LASTEXITCODE)"
        }
        else {
            Write-Host ("Video: {0} ({1:N1} MB; {2} frames at {3} a second)" -f $videoFile, ((Get-Item -LiteralPath $videoFile).Length / 1MB), $frames.Count, $report.video.fps)
            if (-not $KeepFrames) { Remove-Item -LiteralPath $frameDir -Recurse -Force }
        }
    }
}

if ($problems.Count -gt 0) {
    Write-Host "FAILED: $($problems -join '; ')."
    exit 1
}
Write-Host "OK: capture in $Out"
exit 0
