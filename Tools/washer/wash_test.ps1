# The pressure washer's hands-off check (Washer/DIWashTest.h, Docs/Washer.md): the packaged game (or the editor as a
# game) alone on each map with a shed, -DIWashTest: the wash bay granted, a muddy ranger in front of the washer, no jet
# unplugged, plugged into the wall, the jet drawn with its mist and the mud coming off her, both sides swept until at
# 80% the rest comes off, and the hose's reach. Each run logs "DI TEST PASS/FAILED wash:..." lines. Exit code 0 only
# if every map passed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\washer\wash_test.ps1 -Game "G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-x\Windows\DeadIronUE-x.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\washer\wash_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#
# Leave the window alone while it runs (two or three minutes a map), and never minimise it: a minimised game draws
# nothing, so the GPU never runs her mud coat and the check fails. -Hidden draws it off screen instead.

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) "DeadIron.uproject"),
	[string[]]$Maps = @("Estate"),   # (the Yard is editor-only, not packaged)
	[int]$TimeoutMin = 9,
	[switch]$Hidden,  # drawn off screen (-RenderOffScreen): the screen stays free
	[string[]]$Extra = @()   # more switches for the run
)

. (Join-Path $PSScriptRoot "..\release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIronUE-x.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game") }
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$Common = @("-windowed", "-ResX=1280", "-ResY=720", "-log", "-nosplash", "-LiveCoding=0", "-unattended", "-WinX=40", "-WinY=40")
if ($Hidden) { $Common += "-RenderOffScreen" }
$Common += $Extra
$Content = Join-Path (Split-Path $Project -Parent) "Content\Maps"

$Ok = $true
$Ran = 0
foreach ($Map in $Maps)
{
	if ($Game -eq "" -and -not (Test-Path (Join-Path $Content "$Map.umap")) -and -not (Test-Path (Join-Path $Content $Map))) { Write-Host "$Map : not built, skipped"; continue }
	$Log = Join-Path $Logs "wash_$Map.log"
	Remove-Item -ErrorAction SilentlyContinue $Log
	$Args = $Pre + @("/Game/Maps/$Map", "-DIWashTest", "-ABSLOG=`"$Log`"") + $Common
	Write-Host "Washer check on $Map"
	$Proc = Start-Process -FilePath $Exe -ArgumentList $Args -PassThru
	$Deadline = (Get-Date).AddMinutes($TimeoutMin)
	while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
	if (-not $Proc.HasExited) { Write-Warning "Killing $($Proc.Id) after $TimeoutMin min"; Stop-Process -Id $Proc.Id -Force }
	if (-not (Test-Path $Log)) { Write-Host "$Map : NO LOG ($Log)"; $Ok = $false; continue }
	$Lines = Select-String -Path $Log -Pattern "DI TEST|washer|wash check|coat box changed" | ForEach-Object { $_.Line }
	if ($Game -ne "" -and ($Lines | Where-Object { $_ -match "Failed to load map|couldn't find|Failed to enter /Game/Maps|could not be found" })) { Write-Host "$Map : not in this build, skipped"; continue }
	$Ran++
	Write-Host "== $Map ($Log)"
	$Lines | ForEach-Object { Write-Host "  $_" }
	if (-not ($Lines | Where-Object { $_ -match "DI TEST PASS wash$" })) { Write-Host "  MISSING: DI TEST PASS wash"; $Ok = $false }
	if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { $Ok = $false }
}
if ($Ran -eq 0) { Write-Host "WASH TEST: FAILED (no map ran)"; exit 1 }
if ($Ok) { Write-Host "WASH TEST: PASS"; exit 0 } else { Write-Host "WASH TEST: FAILED" }
exit 1
