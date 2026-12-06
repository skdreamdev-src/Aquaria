<#
.SYNOPSIS
    Run an editor Python script headless (no window, no GPU rendering) against Aquaria.uproject.
.DESCRIPTION
    The script must call unreal.SystemLibrary.quit_editor() when done, and log
    "[AQUARIA] <ScriptName> OK" (e.g. "[AQUARIA] ImportContent OK") when it succeeded.

    The editor's own exit code does not report Python failures, so this runner exits 1 when the
    editor exits non-zero, when this run wrote no log, when the OK line is missing, or when the
    log has any "LogPython: Error" line. It exits 0 only when all of these hold.
.EXAMPLE
    .\Scripts\RunEditorScript.ps1 -Script Scripts\Editor\ImportContent.py
#>
param(
    [Parameter(Mandatory = $true)]
    [string]$Script,
    [string]$EngineDir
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

& $editorCmd $project "-ExecutePythonScript=$scriptPath" -nullrhi -unattended -nopause -nosplash -nosound "-abslog=$logFile"
$editorExit = $LASTEXITCODE
Write-Host "Log: $logFile (editor exit code $editorExit)"

$problems = @()
if ($editorExit -ne 0) {
    $problems += "the editor exited with code $editorExit"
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
