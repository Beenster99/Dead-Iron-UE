# The canvas cloth check (Cloth/DIClothTest.h, Docs/Physics.md "Cloth"): the packaged game (or the editor as a
# game) alone on the Estate, -DIClothTest: a Ranger with her canvas tilt, its sheet Chaos Cloth: it hangs on its
# hoops calm, moves in a held wind, and comes along when she is shoved. Each run logs "DI TEST PASS/FAILED
# cloth:..." lines. Exit code 0 only if it passed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\cloth\cloth_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" [-OffScreen]
#
# -OffScreen: no window (-RenderOffScreen) and no log console, so it can run while someone else has the screen.

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) "DeadIron.uproject"),
	[string[]]$Maps = @("Estate"),   # (the Yard is editor-only, not packaged)
	[int]$TimeoutMin = 6,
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
	$Log = Join-Path $Logs "cloth_$Map.log"
	Remove-Item -ErrorAction SilentlyContinue $Log
	$Args = $Pre + @("/Game/Maps/$Map", "-DIClothTest", "-ABSLOG=`"$Log`"") + $Common
	Write-Host "Cloth check on $Map"
	$Proc = Start-Process -FilePath $Exe -ArgumentList $Args -PassThru
	$Deadline = (Get-Date).AddMinutes($TimeoutMin)
	while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
	if (-not $Proc.HasExited) { Write-Warning "Killing $($Proc.Id) after $TimeoutMin min"; Stop-Process -Id $Proc.Id -Force }
	if (-not (Test-Path $Log)) { Write-Host "$Map : NO LOG ($Log)"; $Ok = $false; continue }
	$Lines = Select-String -Path $Log -Pattern "DI TEST|\] cloth" | ForEach-Object { $_.Line }
	if ($Game -ne "" -and ($Lines | Where-Object { $_ -match "Failed to load map|couldn't find|Failed to enter /Game/Maps|could not be found" })) { Write-Host "$Map : not in this build, skipped"; continue }
	$Ran++
	Write-Host "== $Map ($Log)"
	$Lines | ForEach-Object { Write-Host "  $_" }
	if (-not ($Lines | Where-Object { $_ -match "DI TEST PASS cloth$" })) { Write-Host "  MISSING: DI TEST PASS cloth"; $Ok = $false }
	if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { $Ok = $false }
}
if ($Ran -eq 0) { Write-Host "CLOTH TEST: FAILED (no map ran)"; exit 1 }
if ($Ok) { Write-Host "CLOTH TEST: PASS"; exit 0 } else { Write-Host "CLOTH TEST: FAILED" }
exit 1
