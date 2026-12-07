<#
.SYNOPSIS
    Run an editor Python script headless (no window; no GPU rendering unless -Render) against Aquaria.uproject.
.DESCRIPTION
    The script must call unreal.SystemLibrary.quit_editor() when done, and log
    "[AQUARIA] <ScriptName> OK" (e.g. "[AQUARIA] ImportContent OK") when it succeeded.

    The editor's own exit code does not report Python failures, so this runner exits 1 when the
    editor exits non-zero, when this run wrote no log, when the OK line is missing, or when the
    log has any "LogPython: Error" line. It exits 0 only when all of these hold.

    -Render runs the editor with a graphics device, offscreen (-RenderOffscreen instead of
    -nullrhi), so materials' shaders are really compiled (Scripts\Editor\BuildEffects.py checks
    its material compiles only then). It needs a GPU the engine supports; it is slower. A crash
    after the editor has shut down and closed its log (the last lines the engine's clean exit) is
    reported with a warning and not counted: on this machine's Intel UHD 630 the graphics driver's
    teardown sometimes crashes there.
.EXAMPLE
    .\Scripts\RunEditorScript.ps1 -Script Scripts\Editor\ImportContent.py
.EXAMPLE
    .\Scripts\RunEditorScript.ps1 -Render -Script Scripts\Editor\BuildEffects.py
#>
param(
    [Parameter(Mandatory = $true)]
    [string]$Script,
    [string]$EngineDir,
    [switch]$Render
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Common.ps1')

$editorCmd = Get-AquariaEditorCmd $EngineDir
$project = Get-AquariaProjectFile
$scriptPath = (Resolve-Path $Script).Path
$scriptName = [System.IO.Path]::GetFileNameWithoutExtension($scriptPath)
$logFile = Join-Path (Split-Path $project) 'Saved\Logs\RunEditorScript.log'
$marker = "[AQUARIA] $scriptName OK"

# A log older than this run (the editor failed to start) must not count as this run's result.
$startTime = Get-Date

$rhi = if ($Render) { '-RenderOffscreen' } else { '-nullrhi' }
& $editorCmd $project "-ExecutePythonScript=$scriptPath" $rhi -unattended -nopause -nosplash -nosound "-abslog=$logFile"
$editorExit = $LASTEXITCODE
Write-Host "Log: $logFile (editor exit code $editorExit)"

$problems = @()
if ($editorExit -ne 0) {
    # With -Render, the editor on this machine's Intel UHD 630 (a driver the engine deny-lists) can
    # crash after it has shut down and closed its log, in the graphics driver's teardown. That exit
    # is reported, not counted: the log's last lines must be the engine's own clean exit.
    $closedCleanly = $false
    if ($Render -and (Test-Path -LiteralPath $logFile) -and (Get-Item -LiteralPath $logFile).LastWriteTime -ge $startTime) {
        $tail = Get-Content -LiteralPath $logFile -Tail 3
        $closedCleanly = [bool]($tail | Select-String -SimpleMatch -Quiet 'LogExit: Exiting.') -and [bool]($tail | Select-String -SimpleMatch -Quiet 'Log file closed')
    }
    if ($closedCleanly) {
        Write-Host "WARNING: the editor exited with code $editorExit after it had shut down and closed its log (the graphics driver's teardown); not counted."
    }
    else {
        $problems += "the editor exited with code $editorExit"
    }
}
if (-not (Test-Path -LiteralPath $logFile) -or (Get-Item -LiteralPath $logFile).LastWriteTime -lt $startTime) {
    $problems += 'this run wrote no log'
}
else {
    $log = Get-Content -LiteralPath $logFile
    if (-not ($log | Select-String -SimpleMatch -Quiet $marker)) {
        $problems += "the log has no '$marker' line"
    }
    $pythonErrors = @($log | Select-String -Pattern 'LogPython: Error')
    if ($pythonErrors.Count -gt 0) {
        $problems += "the log has $($pythonErrors.Count) Python error line(s)"
        $pythonErrors | Select-Object -First 30 | ForEach-Object { Write-Host "  $($_.Line)" }
    }
}

if ($problems.Count -gt 0) {
    Write-Host "FAILED: $($problems -join '; ')."
    exit 1
}
Write-Host "OK: $marker"
exit 0
