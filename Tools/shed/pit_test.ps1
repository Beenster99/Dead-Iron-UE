# The inspection pit and painted bays check (Shed/DIPitTest.h, Docs/Shed.md "Painted bays and the pit"): the
# packaged game (or the editor as a game) alone on each map whose shed has the pit, -DIPitTest: the pit's
# blocks, lamps and spots and the floor's paint are there, nothing fills the pit (the map's ground is cut away
# under it), a truck stands level over it, and the player walks down the steps, looks up at her underside
# and walks back out. Each run logs "DI TEST PASS/FAILED pit:..." lines. Exit code 0 only if every map passed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\shed\pit_test.ps1 -Game "G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.4.1\Windows\DeadIronUE-0.4.1.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\shed\pit_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#
# Leave the window alone while it runs (about half a minute).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) "DeadIron.uproject"),
	[string[]]$Maps = @("Estate"),
	[int]$TimeoutMin = 5
)

. (Join-Path $PSScriptRoot "..\release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIronUE-x.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$Common = @("-windowed", "-ResX=1280", "-ResY=720", "-log", "-nosplash", "-WinX=40", "-WinY=40")
$Content = Join-Path (Split-Path $Project -Parent) "Content\Maps"

$Ok = $true
$Ran = 0
foreach ($Map in $Maps)
{
	if ($Game -eq "" -and -not (Test-Path (Join-Path $Content "$Map.umap")) -and -not (Test-Path (Join-Path $Content $Map))) { Write-Host "$Map : not built, skipped"; continue }
	$Log = Join-Path $Logs "pit_$Map.log"
	Remove-Item -ErrorAction SilentlyContinue $Log
	$Args = $Pre + @("/Game/Maps/$Map", "-DIPitTest", "-ABSLOG=`"$Log`"") + $Common
	Write-Host "Pit check on $Map"
	$Proc = Start-Process -FilePath $Exe -ArgumentList $Args -PassThru
	$Deadline = (Get-Date).AddMinutes($TimeoutMin)
	while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
	if (-not $Proc.HasExited) { Write-Warning "Killing $($Proc.Id) after $TimeoutMin min"; Stop-Process -Id $Proc.Id -Force }
	if (-not (Test-Path $Log)) { Write-Host "$Map : NO LOG ($Log)"; $Ok = $false; continue }
	$Lines = Select-String -Path $Log -Pattern "DI TEST|\] pit check|baked map: no ground" | ForEach-Object { $_.Line }
	if ($Game -ne "" -and ($Lines | Where-Object { $_ -match "Failed to load map|couldn't find|Failed to enter /Game/Maps|could not be found" })) { Write-Host "$Map : not in this build, skipped"; continue }
	$Ran++
	Write-Host "== $Map ($Log)"
	$Lines | ForEach-Object { Write-Host "  $_" }
	if (-not ($Lines | Where-Object { $_ -match "DI TEST PASS pit$" })) { Write-Host "  MISSING: DI TEST PASS pit"; $Ok = $false }
	if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { $Ok = $false }
}
if ($Ran -eq 0) { Write-Host "PIT TEST: FAILED (no map ran)"; exit 1 }
if ($Ok) { Write-Host "PIT TEST: PASS"; exit 0 } else { Write-Host "PIT TEST: FAILED" }
exit 1
