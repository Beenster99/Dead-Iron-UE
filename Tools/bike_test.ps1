# The motorbikes' ride check (Docs/Bikes.md "Tests"; Source/DeadIron/Bike/DIBikeTest.h): in the estate (or -Map),
# the player gets on a bike stood on a clear run near them, starts it, rides it on the estate's ground, then through a
# bog stood up on the pegs flat out (it sinks in, its tyres throw mud), brakes to a stop and gets off. Prints the
# DI TEST and "bike test" lines. Exit 0 only if "BIKE TEST: PASS" and nothing failed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\bike_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" -Hidden
#   powershell -ExecutionPolicy Bypass -File Tools\bike_test.ps1 -Game <packaged exe>
#
# Needs the bikes imported (Tools/bikes/ue_import_bikes.py) and the shed built (the lean-to's bikes). About a minute.
param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[string]$Map = "Estate",
	[int]$ResX = 1920,
	[int]$ResY = 1080,
	[int]$TimeoutMin = 5,
	[string]$Bike = "",       # a bike id (e.g. ktm_1390sa), else the lean-to's first
	[switch]$Hidden          # drawn off screen (no window)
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
$Log = Join-Path $Logs "bike_test.log"
Remove-Item -ErrorAction SilentlyContinue $Log

$RunArgs = $Pre + @("/Game/Maps/$Map", $(if ($Bike -ne "") { "-DIBikeTest=$Bike" } else { "-DIBikeTest" }), "-DIWeather=dry", "-DIClock=11", "-ABSLOG=`"$Log`"", "-windowed", "-ResX=$ResX", "-ResY=$ResY", "-log", "-nosplash", "-LiveCoding=0", "-unattended")
# (-log opens a console window that -RenderOffScreen does not hide: off screen, -ABSLOG writes the log without it.)
if ($Hidden) { $RunArgs = @($RunArgs | Where-Object { $_ -ne "-log" -and $_ -ne "-windowed" }) + "-RenderOffScreen" }
Write-Host "The $Map : a bike ridden through a bog (leave the window alone)"
$P = Start-Process -FilePath $Exe -ArgumentList $RunArgs -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $P.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
if (-not $P.HasExited) { Write-Warning "Killing it after $TimeoutMin min"; Stop-Process -Id $P.Id -Force }

if (-not (Test-Path $Log)) { Write-Host "BIKE TEST: NO LOG ($Log)"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|bike test|BIKE TEST|DI BIKE" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
$Ok = ($Lines | Where-Object { $_ -match "BIKE TEST: PASS" }) -and -not ($Lines | Where-Object { $_ -match "DI TEST FAILED" })
if ($Ok) { Write-Host "BIKE TEST: PASS"; exit 0 } else { Write-Host "BIKE TEST: FAILED"; exit 1 }
