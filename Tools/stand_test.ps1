# The axle stand check (Game/DIStartTest.h, -DIStandTest; Docs/Gear.md "Axle stands"): the same player as
# the start-and-drive check up to jacking her up at her left sill, then (the person, 2026-11-30) an axle
# stand fetched from the shed, wound up and down with the wheel, picked up, set under her front axle's left
# end with left mouse, and her let down onto it with the jack: she must rest on the stand's head with her
# front left wheel clear of the floor. Each run logs "DI TEST PASS/FAILED start:... / stand:..." lines,
# with what the on-screen hints said. Exit code 0 only if every map passed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\stand_test.ps1 -Game "G:\Dev\Dead-Iron-UE-Builds\<build>\Windows\<exe>"
#   powershell -ExecutionPolicy Bypass -File Tools\stand_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#
# Leave the window alone while it runs (about a minute a map).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[string[]]$Maps = @("Estate"),   # (the Yard is editor-only, not packaged)
	[int]$TimeoutMin = 6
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
	$Log = Join-Path $Logs "stand_$Map.log"
	Remove-Item -ErrorAction SilentlyContinue $Log
	# The title over this map; the check plays this same map.
	$Args = $Pre + @("/Game/Maps/$Map", "-DIStandTest", "-ABSLOG=`"$Log`"") + $Common
	Write-Host "Axle stand check on $Map"
	$Proc = Start-Process -FilePath $Exe -ArgumentList $Args -PassThru
	$Deadline = (Get-Date).AddMinutes($TimeoutMin)
	while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
	if (-not $Proc.HasExited) { Write-Warning "Killing $($Proc.Id) after $TimeoutMin min"; Stop-Process -Id $Proc.Id -Force }
	if (-not (Test-Path $Log)) { Write-Host "$Map : NO LOG ($Log)"; $Ok = $false; continue }
	$Lines = Select-String -Path $Log -Pattern "DI TEST|start: |gear: |LogDITruck: Warning" | ForEach-Object { $_.Line }
	if ($Game -ne "" -and ($Lines | Where-Object { $_ -match "Failed to load map|couldn't find|Failed to enter /Game/Maps|could not be found" })) { Write-Host "$Map : not in this build, skipped"; continue }
	$Ran++
	Write-Host "== $Map ($Log)"
	$Lines | ForEach-Object { Write-Host "  $_" }
	if (-not ($Lines | Where-Object { $_ -match "DI TEST PASS stand$" })) { Write-Host "  MISSING: DI TEST PASS stand"; $Ok = $false }
	if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { $Ok = $false }
}
if ($Ran -eq 0) { Write-Host "STAND TEST: FAILED (no map ran)"; exit 1 }
if ($Ok) { Write-Host "STAND TEST: PASS"; exit 0 } else { Write-Host "STAND TEST: FAILED" }
exit 1
