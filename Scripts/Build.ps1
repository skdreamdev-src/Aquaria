<#
.SYNOPSIS
    Build an AQUARIA target with UnrealBuildTool.
.EXAMPLE
    .\Scripts\Build.ps1                      # AquariaEditor Win64 Development (default)
.EXAMPLE
    .\Scripts\Build.ps1 -Target Aquaria      # standalone game target
#>
param(
    [ValidateSet('AquariaEditor', 'Aquaria')]
    [string]$Target = 'AquariaEditor',
    [ValidateSet('Debug', 'DebugGame', 'Development', 'Shipping')]
    [string]$Configuration = 'Development',
    [string]$EngineDir
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Common.ps1')

$engine = Resolve-AquariaEngine $EngineDir
$project = Get-AquariaProjectFile

& (Join-Path $engine 'Engine\Build\BatchFiles\Build.bat') $Target Win64 $Configuration "-Project=$project" -WaitMutex -NoHotReload
exit $LASTEXITCODE
