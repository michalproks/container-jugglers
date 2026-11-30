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

$log = Join-Path $root 'Saved\Playtest.log'
New-Item -ItemType Directory -Path (Split-Path -Parent $log) -Force | Out-Null
Write-Host "Building Win64 Shipping. Build output: $log"

# Keep Unreal's non-HTTP listener announcements out of Copilot's preview detector.
& {
    # Windows PowerShell treats redirected native stderr as nonterminating errors.
    $ErrorActionPreference = 'Continue'
    & $uat BuildCookRun "-project=$project" -noP4 -platform=Win64 -clientconfig=Shipping `
        -build -cook -stage -pak -archive "-archivedirectory=$archive" -unattended 2>&1 |
        Out-File -LiteralPath $log -Width 4096 -ErrorAction Stop
}
if ($LASTEXITCODE -ne 0) {
    throw "Shipping packaging failed (RunUAT exit code $LASTEXITCODE). See '$log' for build output."
}

$game = Join-Path $archive 'Windows\ContainerJugglers.exe'
if (-not (Test-Path -LiteralPath $game -PathType Leaf)) {
    throw "The Shipping executable was not found at '$game'."
}

Write-Host 'Shipping build complete. Launching Container Jugglers.'
Start-Process -FilePath $game -WorkingDirectory (Split-Path -Parent $game)
