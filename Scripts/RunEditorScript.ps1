<#
.SYNOPSIS
    Run an editor Python script headless (no window, no GPU rendering) against Aquaria.uproject.
    The script is responsible for calling unreal.SystemLibrary.quit_editor() when done.
.EXAMPLE
    .\Scripts\RunEditorScript.ps1 -Script Scripts\Editor\CreateStartupMap.py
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
$logFile = Join-Path (Split-Path $project) 'Saved\Logs\RunEditorScript.log'

& $editorCmd $project "-ExecutePythonScript=$scriptPath" -nullrhi -unattended -nopause -nosplash -nosound "-abslog=$logFile"
$editorExit = $LASTEXITCODE
Write-Host "Log: $logFile (editor exit code $editorExit)"
exit $editorExit
