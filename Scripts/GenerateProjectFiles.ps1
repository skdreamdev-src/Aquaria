<#
.SYNOPSIS
    Regenerate IDE project files (VS Code workspace by default; -IDE VisualStudio for a .sln).
    Generated files are not committed (see .gitignore).
.EXAMPLE
    .\Scripts\GenerateProjectFiles.ps1
#>
param(
    [ValidateSet('VSCode', 'VisualStudio')]
    [string]$IDE = 'VSCode',
    [string]$EngineDir
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Common.ps1')

$engine = Resolve-AquariaEngine $EngineDir
$project = Get-AquariaProjectFile
$ideFlag = if ($IDE -eq 'VSCode') { '-VSCode' } else { '-2022' }

& (Join-Path $engine 'Engine\Build\BatchFiles\Build.bat') -ProjectFiles "-Project=$project" -Game -Rocket -Progress $ideFlag
$buildExit = $LASTEXITCODE

# The VS Code generator writes a root .ignore that hides Docs/, Scripts/, Data/, Content/ etc. from
# VS Code search and ripgrep-based tools. .gitignore already excludes generated folders, so drop it.
$ignoreFile = Join-Path (Split-Path $project) '.ignore'
if (Test-Path $ignoreFile) { Remove-Item $ignoreFile -Force }

exit $buildExit
