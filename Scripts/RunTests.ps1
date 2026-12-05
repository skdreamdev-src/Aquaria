<#
.SYNOPSIS
    Run AQUARIA automation tests headless (no window, no GPU rendering) and summarize results.
    Exits 0 only if at least one test ran and none failed.
.EXAMPLE
    .\Scripts\RunTests.ps1                          # all tests whose path starts with "Aquaria"
.EXAMPLE
    .\Scripts\RunTests.ps1 -Filter Aquaria.Foundation
#>
param(
    [string]$Filter = 'Aquaria',
    [string]$EngineDir
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Common.ps1')

$editorCmd = Get-AquariaEditorCmd $EngineDir
$project = Get-AquariaProjectFile
$projectDir = Split-Path $project
$reportDir = Join-Path $projectDir 'Saved\Automation\Reports'
$logFile = Join-Path $projectDir 'Saved\Logs\RunTests.log'

if (Test-Path $reportDir) { Remove-Item $reportDir -Recurse -Force }

& $editorCmd $project "-ExecCmds=Automation RunTests $Filter" '-TestExit=Automation Test Queue Empty' "-ReportExportPath=$reportDir" -nullrhi -unattended -nopause -nosplash -nosound "-abslog=$logFile" | Out-Null
$editorExit = $LASTEXITCODE

$indexFile = Join-Path $reportDir 'index.json'
if (-not (Test-Path $indexFile)) {
    Write-Host "No test report produced (editor exit code $editorExit). See $logFile" -ForegroundColor Red
    exit 1
}

$report = Get-Content $indexFile -Raw -Encoding UTF8 | ConvertFrom-Json
$tests = @($report.tests)
$failed = @($tests | Where-Object { $_.state -ne 'Success' })

foreach ($test in $tests) {
    $color = if ($test.state -eq 'Success') { 'Green' } else { 'Red' }
    Write-Host ("[{0}] {1}" -f $test.state, $test.fullTestPath) -ForegroundColor $color
    if ($test.state -ne 'Success') {
        foreach ($entry in @($test.entries)) {
            if ($entry.event.type -in @('Error', 'Warning')) {
                Write-Host ("    {0}: {1}" -f $entry.event.type, $entry.event.message) -ForegroundColor Yellow
            }
        }
    }
}

Write-Host ("Tests run: {0}  Passed: {1}  Failed/other: {2}  (editor exit code {3})" -f $tests.Count, ($tests.Count - $failed.Count), $failed.Count, $editorExit)
Write-Host "Report: $indexFile"
Write-Host "Log:    $logFile"

if ($tests.Count -eq 0 -or $failed.Count -gt 0) { exit 1 }
exit 0
