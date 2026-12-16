# The scrap skip's hands-off check (Scrap/DIScrapTest.h, Docs/Scrap.md): the packaged game (or the editor as a game)
# alone on each map with a shed, -DIScrapTest: the skip on its spot from the start, a part lying on the ground and one
# carried scrapped with two right clicks each, landing in the skip as real bodies, one taken out again, a too-heavy one
# refused, the skip called for with two left clicks, Mr Hughes's lorry backing up, lifting it on and driving off, the
# purse paid by weight and the skip set back down empty. Each run logs "DI TEST PASS/FAILED scrap:..." lines. Exit
# code 0 only if every map passed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\scrap\scrap_test.ps1 -Game "G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-x\Windows\DeadIronUE-x.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\scrap\scrap_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#
# About four minutes a map (the lorry's run is real time; only its time off in Mr Hughes's yard is skipped).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) "DeadIron.uproject"),
	[string[]]$Maps = @("Estate"),   # (the Yard is editor-only, not packaged)
	[int]$TimeoutMin = 14,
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
	$Log = Join-Path $Logs "scrap_$Map.log"
	Remove-Item -ErrorAction SilentlyContinue $Log
	$Args = $Pre + @("/Game/Maps/$Map", "-DIScrapTest", "-ABSLOG=`"$Log`"") + $Common
	Write-Host "Scrap skip check on $Map"
	$Proc = Start-Process -FilePath $Exe -ArgumentList $Args -PassThru
	$Deadline = (Get-Date).AddMinutes($TimeoutMin)
	while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
	if (-not $Proc.HasExited) { Write-Warning "Killing $($Proc.Id) after $TimeoutMin min"; Stop-Process -Id $Proc.Id -Force }
	if (-not (Test-Path $Log)) { Write-Host "$Map : NO LOG ($Log)"; $Ok = $false; continue }
	$Lines = Select-String -Path $Log -Pattern "DI TEST|scrap" | ForEach-Object { $_.Line }
	if ($Game -ne "" -and ($Lines | Where-Object { $_ -match "Failed to load map|couldn't find|Failed to enter /Game/Maps|could not be found" })) { Write-Host "$Map : not in this build, skipped"; continue }
	$Ran++
	Write-Host "== $Map ($Log)"
	$Lines | ForEach-Object { Write-Host "  $_" }
	if (-not ($Lines | Where-Object { $_ -match "DI TEST PASS scrap$" })) { Write-Host "  MISSING: DI TEST PASS scrap"; $Ok = $false }
	if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { $Ok = $false }
}
if ($Ran -eq 0) { Write-Host "SCRAP TEST: FAILED (no map ran)"; exit 1 }
if ($Ok) { Write-Host "SCRAP TEST: PASS"; exit 0 } else { Write-Host "SCRAP TEST: FAILED" }
exit 1
