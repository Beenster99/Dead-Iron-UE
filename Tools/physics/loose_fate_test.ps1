# Breakage and floating of loose things (Physics/DILooseFateTest.h, Docs/Physics.md "Breakage" and "Floating"): the
# packaged game (or the editor as a game) alone on the Estate, -DILooseFateTest: a Ranger's lamp, door and engine, a
# pair of batteries and a full jerry can dropped from set heights beside the player (the lamp smashes, the door dents,
# the engine's casing cracks, the batteries lose charge, the can splits and runs out; a lamp put down gently is
# whole), then a plank, an empty can, a wheel and a gearbox dropped into the yard's ford (the first three float and
# drift downstream, the gearbox sinks and stays). Each run logs "DI TEST PASS/FAILED fate:..." lines. Exit code 0
# only if it passed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\physics\loose_fate_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" [-OffScreen]
#
# -OffScreen: no window (-RenderOffScreen) and no log console, so it can run while someone else has the screen.

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) "DeadIron.uproject"),
	[string[]]$Maps = @("Estate"),   # (the Yard is editor-only, not packaged)
	[int]$TimeoutMin = 8,
	[switch]$OffScreen
)

. (Join-Path $PSScriptRoot "..\release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIronUE-x.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game") }
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$Common = if ($OffScreen) { @("-RenderOffScreen", "-unattended", "-nosplash", "-LiveCoding=0") } else { @("-windowed", "-ResX=1280", "-ResY=720", "-log", "-nosplash", "-WinX=40", "-WinY=40", "-LiveCoding=0") }
$Content = Join-Path (Split-Path $Project -Parent) "Content\Maps"

$Ok = $true
$Ran = 0
foreach ($Map in $Maps)
{
	if ($Game -eq "" -and -not (Test-Path (Join-Path $Content "$Map.umap")) -and -not (Test-Path (Join-Path $Content $Map))) { Write-Host "$Map : not built, skipped"; continue }
	$Log = Join-Path $Logs "loose_fate_$Map.log"
	Remove-Item -ErrorAction SilentlyContinue $Log
	$Args = $Pre + @("/Game/Maps/$Map", "-DILooseFateTest", "-ABSLOG=`"$Log`"") + $Common
	Write-Host "Breakage and floating check on $Map"
	$Proc = Start-Process -FilePath $Exe -ArgumentList $Args -PassThru
	$Deadline = (Get-Date).AddMinutes($TimeoutMin)
	while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
	if (-not $Proc.HasExited) { Write-Warning "Killing $($Proc.Id) after $TimeoutMin min"; Stop-Process -Id $Proc.Id -Force }
	if (-not (Test-Path $Log)) { Write-Host "$Map : NO LOG ($Log)"; $Ok = $false; continue }
	$Lines = Select-String -Path $Log -Pattern "DI TEST|\] (fate|breakage|floating):" | ForEach-Object { $_.Line }
	if ($Game -ne "" -and ($Lines | Where-Object { $_ -match "Failed to load map|couldn't find|Failed to enter /Game/Maps|could not be found" })) { Write-Host "$Map : not in this build, skipped"; continue }
	$Ran++
	Write-Host "== $Map ($Log)"
	$Lines | ForEach-Object { Write-Host "  $_" }
	if (-not ($Lines | Where-Object { $_ -match "DI TEST PASS fate$" })) { Write-Host "  MISSING: DI TEST PASS fate"; $Ok = $false }
	if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { $Ok = $false }
}
if ($Ran -eq 0) { Write-Host "LOOSE FATE TEST: FAILED (no map ran)"; exit 1 }
if ($Ok) { Write-Host "LOOSE FATE TEST: PASS"; exit 0 } else { Write-Host "LOOSE FATE TEST: FAILED" }
exit 1
