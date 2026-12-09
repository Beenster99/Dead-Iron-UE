# The baked level's hands-off check (map baker M1, Docs/Map.md "Drawing a baked map";
# Source/DeadIron/MapBaker/DIBakedTest.h): the estate's own pack drawn the baked-map way, at run time, in
# /Game/Maps/Baked. Prints the DI TEST lines and "baked test:" lines. Exit 0 only if baked:ready,
# baked:match and baked:perf all passed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\mapbaker\baked_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\mapbaker\baked_test.ps1 -Game <packaged exe>
#
# Needs the level built (Tools/mapbaker/ue_build_baked.py, after the estate's builders). Leave the window
# alone while it runs (about 2 minutes).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) "DeadIron.uproject"),
	[string]$Map = "estate",
	[int]$ResX = 2560,
	[int]$ResY = 1440,
	[int]$TimeoutMin = 8
)

. (Join-Path $PSScriptRoot "..\release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Root = Split-Path $Project -Parent
$Logs = Join-Path $Root "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$Log = Join-Path $Logs "baked_test.log"
Remove-Item -ErrorAction SilentlyContinue $Log

$RunArgs = $Pre + @("/Game/Maps/Baked", "-DIBakedTest=$Map", "-ABSLOG=`"$Log`"", "-windowed", "-ResX=$ResX", "-ResY=$ResY", "-log", "-nosplash")
Write-Host "The baked level, drawing the $Map pack at run time (leave the window alone)"
$P = Start-Process -FilePath $Exe -ArgumentList $RunArgs -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $P.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 5 }
if (-not $P.HasExited) { Write-Warning "Killing it after $TimeoutMin min"; Stop-Process -Id $P.Id -Force }

if (-not (Test-Path $Log)) { Write-Host "BAKED TEST: NO LOG ($Log)"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|baked test:|\[DeadIron\] baked|\[DeadIron\] maps:|LogDIBaked|LogDIMaps" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
$Shot = Get-ChildItem -Recurse -ErrorAction SilentlyContinue -Path (Join-Path $Root "Saved\Screenshots") -Filter "baked_yard.png" | ForEach-Object { $_.FullName }
$Shot | ForEach-Object { Write-Host "  screenshot: $_" }
$Ok = ($Lines | Where-Object { $_ -match "DI TEST PASS baked:ready" }) -and ($Lines | Where-Object { $_ -match "DI TEST PASS baked:match" }) -and ($Lines | Where-Object { $_ -match "DI TEST PASS baked:perf" }) -and -not ($Lines | Where-Object { $_ -match "DI TEST FAILED" })
if ($Ok) { Write-Host "BAKED TEST: PASS"; exit 0 } else { Write-Host "BAKED TEST: FAILED"; exit 1 }
