# The water's hands-off check (Docs/Water.md "Tests"; Source/DeadIron/Water/DIWaterTest.h): alone on the
# estate, a Ranger driven through the yard's ford with the player watching from the bank. Prints the
# DI TEST lines, the "water test:" and ripples lines and where the screenshots are. Exit 0 only if
# "water:match", "water:clear", "water:surface", "water:ripples", "water:spray", "water:sound" and "water:perf" all passed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\water_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\water_test.ps1 -Game <packaged exe>
#
# Needs the estate built (Tools/map/ue_build_estate.py, which builds the water's material from
# Tools/water/water_material.py). Leave the window alone while it runs (about 3 minutes).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[int]$ResX = 2560,
	[int]$ResY = 1440,
	[int]$TimeoutMin = 10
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
$Log = Join-Path $Logs "water_test.log"
Remove-Item -ErrorAction SilentlyContinue $Log

$RunArgs = $Pre + @("/Game/Maps/Estate", "-DIWaterTest", "-ABSLOG=`"$Log`"", "-windowed", "-ResX=$ResX", "-ResY=$ResY", "-log", "-nosplash")
Write-Host "The estate: a Ranger through the yard's ford (leave the window alone)"
$P = Start-Process -FilePath $Exe -ArgumentList $RunArgs -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $P.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 5 }
if (-not $P.HasExited) { Write-Warning "Killing it after $TimeoutMin min"; Stop-Process -Id $P.Id -Force }

if (-not (Test-Path $Log)) { Write-Host "WATER TEST: NO LOG ($Log)"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|water test:|LogDIWater|LogDIRipples|M_EstateWater|MI_Burn|Water.*(Error|Warning)" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
$Shots = Get-ChildItem -Recurse -ErrorAction SilentlyContinue -Path (Join-Path $Root "Saved\Screenshots") -Filter "water_ford_*.png" | ForEach-Object { $_.FullName }
$Shots | ForEach-Object { Write-Host "  screenshot: $_" }
$Ok = ($Lines | Where-Object { $_ -match "DI TEST PASS water:match" }) -and ($Lines | Where-Object { $_ -match "DI TEST PASS water:clear" }) -and ($Lines | Where-Object { $_ -match "DI TEST PASS water:surface" }) -and ($Lines | Where-Object { $_ -match "DI TEST PASS water:ripples" }) -and ($Lines | Where-Object { $_ -match "DI TEST PASS water:spray" }) -and ($Lines | Where-Object { $_ -match "DI TEST PASS water:sound" }) -and ($Lines | Where-Object { $_ -match "DI TEST PASS water:perf" }) -and -not ($Lines | Where-Object { $_ -match "DI TEST FAILED" })
if ($Ok) { Write-Host "WATER TEST: PASS"; exit 0 } else { Write-Host "WATER TEST: FAILED"; exit 1 }
