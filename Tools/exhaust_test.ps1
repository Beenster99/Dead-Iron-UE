# The exhaust's hands-off check (Docs/Exhaust.md "Tests"; Source/DeadIron/Exhaust/DIExhaustTest.h): in the
# estate (or -Map), alone, a Ranger stood in front of the player, her puffs checked for their own material, a camera beside her stack while her smoke is shown black, grey, blue and hot in
# turn, then its cost in frame time. Prints the DI TEST and "exhaust" lines and where the screenshots are.
# Exit 0 only if "DI TEST PASS exhaust" and nothing failed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\exhaust_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\exhaust_test.ps1 -Game <packaged exe>
#
# Needs Tools/ue_build_exhaust.py run once (the smoke's and the haze's materials) and the map built; with -Game, the packaged estate.
# Leave the window alone while it runs (under a minute).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[string]$Map = "Estate",
	[int]$ResX = 2560,
	[int]$ResY = 1440,
	[int]$TimeoutMin = 5
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Root = Split-Path $Project -Parent
$Logs = Join-Path $Root "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$Log = Join-Path $Logs "exhaust_test.log"
Remove-Item -ErrorAction SilentlyContinue $Log

$RunArgs = $Pre + @("/Game/Maps/$Map", "-DIExhaustTest", "-DIWeather=dry", "-DIClock=11", "-ABSLOG=`"$Log`"", "-windowed", "-ResX=$ResX", "-ResY=$ResY", "-log", "-nosplash")
Write-Host "The $Map : a truck's smoke black, grey, blue and hot (leave the window alone)"
$P = Start-Process -FilePath $Exe -ArgumentList $RunArgs -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $P.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
if (-not $P.HasExited) { Write-Warning "Killing it after $TimeoutMin min"; Stop-Process -Id $P.Id -Force }

if (-not (Test-Path $Log)) { Write-Host "EXHAUST TEST: NO LOG ($Log)"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|exhaust test:|\[DeadIron\] exhaust|M_DIExhaustSmoke|M_DIHeatHaze|LocalFogVolume|Exhaust.*(Error|Warning)" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
$ShotDir = if ($Game -ne "") { Split-Path $Game -Parent } else { Join-Path $Root "Saved\Screenshots" }
$Shots = Get-ChildItem -Recurse -ErrorAction SilentlyContinue -Path $ShotDir -Filter "exhaust_*.png" | ForEach-Object { $_.FullName }
$Shots | ForEach-Object { Write-Host "  screenshot: $_" }
$Ok = ($Lines | Where-Object { $_ -match "DI TEST PASS exhaust:material" }) -and ($Lines | Where-Object { $_ -match "DI TEST PASS exhaust$" }) -and -not ($Lines | Where-Object { $_ -match "DI TEST FAILED" })
if ($Ok) { Write-Host "EXHAUST TEST: PASS"; exit 0 } else { Write-Host "EXHAUST TEST: FAILED"; exit 1 }
