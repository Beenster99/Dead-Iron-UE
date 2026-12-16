# The workshop effects' hands-off check (Docs/WorkshopFx.md "Tests"; Source/DeadIron/Fx/DIWorkFxCheck.h): in the
# estate (or -Map), alone: every hand-authored Niagara system under Content/Authored/Niagara/Workshop checked against its
# contract (the user parameters the game sets), then a Ranger stood in front of the player and each effect shown
# against her side (blast, paint, oil, weld, drip, spray), filmed, and its cost in frame time measured.
# Prints the DI TEST and "workfx" lines and where the screenshots are. Exit 0 only if "DI TEST PASS workfx" and
# nothing failed. The pictures are what the effect is judged on, beside its reference, before a merge.
#
#   powershell -ExecutionPolicy Bypass -File Tools\workfx_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\workfx_test.ps1 -Game <packaged exe>
#
# Leave the window alone while it runs (about a minute and a half).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[string]$Map = "Estate",
	[int]$ResX = 2560,
	[int]$ResY = 1440,
	[int]$TimeoutMin = 6,
	[string[]]$Extra = @()   # e.g. -Extra "-DIWorkFxOnly=oilwet","-DIOilWetNoSpots" (to look into one case)
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game") }
$Root = Split-Path $Project -Parent
$Logs = Join-Path $Root "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$Log = Join-Path $Logs "workfx_test.log"
Remove-Item -ErrorAction SilentlyContinue $Log

$RunArgs = $Pre + @("/Game/Maps/$Map", "-DIWorkFxCheck", "-DIWeather=dry", "-DIClock=11", "-ABSLOG=`"$Log`"", "-windowed", "-ResX=$ResX", "-ResY=$ResY", "-log", "-nosplash") + $Extra
Write-Host "The $Map : blasting, paint, oil, welding, drips and wheel spray against a Ranger (leave the window alone)"
$P = Start-Process -FilePath $Exe -ArgumentList $RunArgs -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
# (No fail-fast here: each effect is judged on its own and the check always runs to its end (its own 270 s
# limit), so one effect's frame rate failing early doesn't kill the ones after it: 16 Dec, it cut off oilwet.)
while (-not $P.HasExited -and (Get-Date) -lt $Deadline) { Start-Sleep -Seconds 3 }
if (-not $P.HasExited) { Write-Warning "Killing it after $TimeoutMin min"; Stop-Process -Id $P.Id -Force }

if (-not (Test-Path $Log)) { Write-Host "WORKFX TEST: NO LOG ($Log)"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|workfx check:|\[DeadIron\] fx:|LogNiagara.*(Error|Warning)" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
$ShotDir = if ($Game -ne "") { Split-Path $Game -Parent } else { Join-Path $Root "Saved\Screenshots" }
$Shots = Get-ChildItem -Recurse -ErrorAction SilentlyContinue -Path $ShotDir -Filter "workfx_*.png" | ForEach-Object { $_.FullName }
$Shots | ForEach-Object { Write-Host "  screenshot: $_" }
$Ok = ($Lines | Where-Object { $_ -match "DI TEST PASS workfx$" }) -and -not ($Lines | Where-Object { $_ -match "DI TEST FAILED" })
if ($Ok) { Write-Host "WORKFX TEST: PASS"; exit 0 } else { Write-Host "WORKFX TEST: FAILED"; exit 1 }
