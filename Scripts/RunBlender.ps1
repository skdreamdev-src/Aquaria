<#
.SYNOPSIS
    Run one of AQUARIA's Blender art generators headless (M37).
.DESCRIPTION
    Runs Blender in the background with factory settings (no add-ons or preferences of the user's)
    on a generator in Scripts\Art\Blender. Each generator writes its meshes to its own folder under
    Art\Export (Scripts\Art\Blender\aquaria_art.py explains the conventions) and saves a .blend to
    look at in Saved\Art. -Only, -Out and -Blend become the generator's --only, --out and --blend
    (named parameters rather than a list, so they pass through "powershell -File" intact).

    Blender is found from -BlenderExe, else AQUARIA_BLENDER, else the newest
    "C:\Program Files\Blender Foundation\Blender <version>\blender.exe". The generators are written
    for Blender 5.3.

    Exits 1 unless Blender exits 0 and the generator printed "[AQUARIA] <ScriptName> OK". Blender's
    whole output goes to Saved\Logs\RunBlender-<ScriptName>.log; the [AQUARIA] lines are shown.
.EXAMPLE
    .\Scripts\RunBlender.ps1 -Script Scripts\Art\Blender\MakeScape.py
.EXAMPLE
    .\Scripts\RunBlender.ps1 -Script Scripts\Art\Blender\MakeScape.py -Only SM_Rock_River_01,SM_Rock_River_02
#>
param(
    [Parameter(Mandatory = $true)]
    [string]$Script,
    # Only these meshes, by name, separated by commas (the generator's --only).
    [string]$Only,
    # The folder the meshes are written to (--out; each generator has its own under Art\Export).
    [string]$Out,
    # The .blend the generator saves (--blend; Saved\Art\<ScriptName>.blend by default).
    [string]$Blend,
    [string]$BlenderExe
)

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent

function Find-Blender {
    if ($BlenderExe) { return $BlenderExe }
    if ($env:AQUARIA_BLENDER) { return $env:AQUARIA_BLENDER }
    $foundation = Join-Path $env:ProgramFiles 'Blender Foundation'
    if (Test-Path -LiteralPath $foundation) {
        $newest = Get-ChildItem -LiteralPath $foundation -Directory |
            Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'blender.exe') } |
            Sort-Object { $v = [version]'0.0'; [void][version]::TryParse(($_.Name -replace '^Blender\s*', ''), [ref]$v); $v } -Descending |
            Select-Object -First 1
        if ($newest) { return (Join-Path $newest.FullName 'blender.exe') }
    }
    return $null
}

$blender = Find-Blender
if (-not $blender -or -not (Test-Path -LiteralPath $blender)) {
    Write-Host "FAILED: Blender not found (give -BlenderExe or set AQUARIA_BLENDER; looked in $env:ProgramFiles\Blender Foundation)."
    exit 1
}
$scriptPath = (Resolve-Path -LiteralPath $Script).Path
$scriptName = [System.IO.Path]::GetFileNameWithoutExtension($scriptPath)
$logDir = Join-Path $root 'Saved\Logs'
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
$logFile = Join-Path $logDir "RunBlender-$scriptName.log"
$marker = "[AQUARIA] $scriptName OK"

$generatorArguments = @()
if ($Only) { $generatorArguments += @('--only', $Only) }
if ($Out) { $generatorArguments += @('--out', $Out) }
if ($Blend) { $generatorArguments += @('--blend', $Blend) }

Write-Host "Blender: $blender"
$started = Get-Date
# Blender writes progress to stderr: under 'Stop', Windows PowerShell would end this script at
# its first line (NativeCommandError), so the call runs under 'Continue'.
$ErrorActionPreference = 'Continue'
$output = & $blender --background --factory-startup --python-exit-code 1 --python $scriptPath -- @generatorArguments 2>&1 | ForEach-Object { "$_" }
$blenderExit = $LASTEXITCODE
$ErrorActionPreference = 'Stop'
$output | Set-Content -LiteralPath $logFile -Encoding utf8
$output | Where-Object { $_ -match '\[AQUARIA\]|Traceback|Error' } | ForEach-Object { Write-Host "  $_" }
$seconds = [math]::Round(((Get-Date) - $started).TotalSeconds, 1)

$problems = @()
if ($blenderExit -ne 0) { $problems += "Blender exited with code $blenderExit" }
if (-not ($output | Where-Object { $_.StartsWith($marker) })) { $problems += "no '$marker' line" }
if ($problems.Count -gt 0) {
    Write-Host "FAILED: $($problems -join '; ') after $seconds s (log: $logFile)"
    exit 1
}
Write-Host "OK: $scriptName in $seconds s (log: $logFile)"
exit 0
