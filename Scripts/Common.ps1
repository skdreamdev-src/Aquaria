# Shared helpers for AQUARIA build/test scripts. Dot-source from other scripts.

function Resolve-AquariaEngine {
    param([string]$EngineDir)
    if (-not $EngineDir) { $EngineDir = $env:AQUARIA_ENGINE_DIR }
    if (-not $EngineDir) { $EngineDir = 'C:\Program Files\Epic Games\UE_5.8' }
    $editorCmd = Join-Path $EngineDir 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
    if (-not (Test-Path $editorCmd)) {
        throw "Unreal Engine 5.8 not found at '$EngineDir'. Pass -EngineDir or set AQUARIA_ENGINE_DIR."
    }
    return (Resolve-Path $EngineDir).Path
}

function Get-AquariaProjectFile {
    return (Resolve-Path (Join-Path $PSScriptRoot '..\Aquaria.uproject')).Path
}

function Get-AquariaEditorCmd {
    param([string]$EngineDir)
    return Join-Path (Resolve-AquariaEngine $EngineDir) 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
}
