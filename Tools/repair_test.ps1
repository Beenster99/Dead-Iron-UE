# Dent and bend repair's check (Repair/DIRepairTest.h, Docs/Repair.md): the packaged game (or the editor
# as a game) on each built map, then what a player does with the real keys: a Ranger ordered at the
# noticeboard; the body hammer clicked in time at her dented left door until every dent is out; the
# portable ram pumped under her front axle until her track rod is straight and her steering's pull gone;
# her winch hooked on a post and wound in until her bent bumper is straight; a bent grille pumped straight
# in the shed's bench press; 60 fps or better while tapping. Each run logs "DI TEST PASS/FAILED repair:..."
# lines, with what the on-screen prompts said. Exit code 0 only if every map passed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\repair_test.ps1 -Game "G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.3.0\Windows\DeadIronUE-0.3.0.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\repair_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#
# Leave the window alone while it runs (about four minutes a map).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[string[]]$Maps = @("Estate"),
	[int]$TimeoutMin = 9
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIronUE-x.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$Common = @("-windowed", "-ResX=1280", "-ResY=720", "-log", "-nosplash", "-WinX=40", "-WinY=40")
# Which maps are built: in the editor, a .umap under Content; a packaged game has whatever was cooked.
$Content = Join-Path (Split-Path $Project -Parent) "Content\Maps"

$Ok = $true
$Ran = 0
foreach ($Map in $Maps)
{
	if ($Game -eq "" -and -not (Test-Path (Join-Path $Content "$Map.umap")) -and -not (Test-Path (Join-Path $Content $Map))) { Write-Host "$Map : not built, skipped"; continue }
	$Log = Join-Path $Logs "repair_$Map.log"
	Remove-Item -ErrorAction SilentlyContinue $Log
	$Args = $Pre + @("/Game/Maps/$Map", "-DIRepairTest", "-DIFault=healthy", "-ABSLOG=`"$Log`"") + $Common
	Write-Host "Dent and bend repair check on $Map"
	$Proc = Start-Process -FilePath $Exe -ArgumentList $Args -PassThru
	$Deadline = (Get-Date).AddMinutes($TimeoutMin)
	while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
	if (-not $Proc.HasExited) { Write-Warning "Killing $($Proc.Id) after $TimeoutMin min"; Stop-Process -Id $Proc.Id -Force }
	if (-not (Test-Path $Log)) { Write-Host "$Map : NO LOG ($Log)"; $Ok = $false; continue }
	$Lines = Select-String -Path $Log -Pattern "DI TEST|repair: |LogDIRepair|LogDITruck: Warning" | ForEach-Object { $_.Line }
	if ($Game -ne "" -and ($Lines | Where-Object { $_ -match "Failed to load map|couldn't find|Failed to enter /Game/Maps|could not be found" })) { Write-Host "$Map : not in this build, skipped"; continue }
	$Ran++
	Write-Host "== $Map ($Log)"
	$Lines | ForEach-Object { Write-Host "  $_" }
	if (-not ($Lines | Where-Object { $_ -match "DI TEST PASS repair$" })) { Write-Host "  MISSING: DI TEST PASS repair"; $Ok = $false }
	if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { $Ok = $false }
}
if ($Ran -eq 0) { Write-Host "REPAIR TEST: FAILED (no map ran)"; exit 1 }
if ($Ok) { Write-Host "REPAIR TEST: PASS"; exit 0 } else { Write-Host "REPAIR TEST: FAILED" }
exit 1
