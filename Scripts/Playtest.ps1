[CmdletBinding()]
param(
    [string]$EnginePath = (Join-Path $env:ProgramFiles 'Epic Games\UE_5.8')
)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$project = Join-Path $root 'ContainerJugglers.uproject'
$archive = Join-Path $root 'Saved\Playtest'
$uat = Join-Path $EnginePath 'Engine\Build\BatchFiles\RunUAT.bat'

if (-not (Test-Path -LiteralPath $uat -PathType Leaf)) {
    throw "RunUAT.bat was not found at '$uat'. Pass -EnginePath with the Unreal Engine 5.8 install directory."
}

# Copilot can mistake UBA's non-HTTP listener announcement for a web preview.
& $uat BuildCookRun "-project=$project" -noP4 -platform=Win64 -clientconfig=Shipping `
    -build -cook -stage -pak -archive "-archivedirectory=$archive" -unattended |
    Where-Object { $_ -notmatch '^\s*UbaServer - Listening on ' }
if ($LASTEXITCODE -ne 0) {
    throw "Shipping packaging failed (RunUAT exit code $LASTEXITCODE). See the build output above."
}

$game = Join-Path $archive 'Windows\ContainerJugglers.exe'
if (-not (Test-Path -LiteralPath $game -PathType Leaf)) {
    throw "The Shipping executable was not found at '$game'."
}

Start-Process -FilePath $game -WorkingDirectory (Split-Path -Parent $game)
