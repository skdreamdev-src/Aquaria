<#
.SYNOPSIS
    Run AQUARIA automation tests headless (no window, no GPU rendering) and summarize results.
    Exits 0 only if at least one test ran, none failed, and every test declared in Source/ that
    the filter selects ran (a test whose class name clashes with another module's test registers
    only once, so it would silently not run).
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

# Every declared test the filter selects (by path prefix; '+' separates filters) must have run.
$filters = @($Filter -split '\+' | Where-Object { $_ })
$ranPaths = @{}
foreach ($test in $tests) { $ranPaths[$test.fullTestPath] = $true }
$classes = @{}
$problems = @()
foreach ($file in Get-ChildItem (Join-Path $projectDir 'Source') -Recurse -Filter *.cpp) {
    $text = [System.IO.File]::ReadAllText($file.FullName)
    foreach ($match in [regex]::Matches($text, 'IMPLEMENT_SIMPLE_AUTOMATION_TEST\(\s*(\w+)\s*,\s*"([^"]+)"')) {
        $class = $match.Groups[1].Value
        $path = $match.Groups[2].Value
        if ($classes.ContainsKey($class)) {
            $problems += "Test class $class is declared twice ($($classes[$class]) and $path): rename one."
        } else {
            $classes[$class] = $path
        }
        $selected = @($filters | Where-Object { $path.StartsWith($_, [System.StringComparison]::OrdinalIgnoreCase) }).Count -gt 0
        if ($selected -and -not $ranPaths.ContainsKey($path)) {
            $problems += "Declared test $path did not run."
        }
    }
}
foreach ($problem in $problems) { Write-Host $problem -ForegroundColor Red }

Write-Host ("Tests run: {0}  Passed: {1}  Failed/other: {2}  Missing or clashing: {4}  (editor exit code {3})" -f $tests.Count, ($tests.Count - $failed.Count), $failed.Count, $editorExit, $problems.Count)
Write-Host "Report: $indexFile"
Write-Host "Log:    $logFile"

if ($tests.Count -eq 0 -or $failed.Count -gt 0 -or $problems.Count -gt 0) { exit 1 }
exit 0
