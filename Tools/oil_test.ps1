# The oil on her engine, hands-off (Docs/OilLeaks.md "Tests"; Source/DeadIron/Leak/DILeakSubsystem.cpp OilTestStep): in the
# estate (or -Map), alone, a Ranger stood in front of the player with an old weeping rocker cover: the oil is
# sent, drawn on her rocker cover and down her block (her clean oil filter left alone), drips from the foot of
# its run; the rag wipes the cover's run clean; mended and degreased, she is drawn clean again.
# Exit 0 only if "DI TEST PASS oil" and nothing failed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\oil_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\oil_test.ps1 -Game <packaged exe>
#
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
$Log = Join-Path $Logs "oil_test.log"
Remove-Item -ErrorAction SilentlyContinue $Log

$RunArgs = $Pre + @("/Game/Maps/$Map", "-DIOilTest", "-DIWeather=dry", "-DIClock=11", "-ABSLOG=`"$Log`"", "-windowed", "-ResX=$ResX", "-ResY=$ResY", "-log", "-nosplash")
Write-Host "The $Map : a Ranger with oil down her engine (leave the window alone)"
$P = Start-Process -FilePath $Exe -ArgumentList $RunArgs -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $P.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
if (-not $P.HasExited) { Write-Warning "Killing it after $TimeoutMin min"; Stop-Process -Id $P.Id -Force }

if (-not (Test-Path $Log)) { Write-Host "OIL TEST: NO LOG ($Log)"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|DI LEAK|\[DeadIron\] oil" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
$Ok = ($Lines | Where-Object { $_ -match "DI TEST PASS oil$" }) -and -not ($Lines | Where-Object { $_ -match "DI TEST FAILED" })
if ($Ok) { Write-Host "OIL TEST: PASS"; exit 0 } else { Write-Host "OIL TEST: FAILED"; exit 1 }
