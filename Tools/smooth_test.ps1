# Smooth driving's hands-off check (Docs/Smooth.md; Source/DeadIron/Vehicle/DISmoothTest.h): on the estate,
# alone, the player put in a Ranger's seat and she sent along a straight line at 90 km/h, her drawn place
# and the camera's view of her kept every frame, from her seat and from behind her, with frames as they
# come and with frames made uneven. Prints the DI TEST and "smooth test:" lines.
# Exit 0 only if "DI TEST PASS smooth" and nothing failed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\smooth_test.ps1 -Game <packaged exe>
#   powershell -ExecutionPolicy Bypass -File Tools\smooth_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#
# Leave the window alone while it runs (under a minute).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[string]$Map = "Estate",
	[int]$ResX = 1920,
	[int]$ResY = 1080,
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
$Log = Join-Path $Logs "smooth_test.log"
Remove-Item -ErrorAction SilentlyContinue $Log

$RunArgs = $Pre + @("/Game/Maps/$Map", "-DISmoothTest", "-DIWeather=dry", "-DIClock=11", "-ABSLOG=`"$Log`"", "-windowed", "-ResX=$ResX", "-ResY=$ResY", "-log", "-nosplash")
Write-Host "The $Map : a Ranger driven at 90 km/h, watched from her seat and from behind (leave the window alone)"
$P = Start-Process -FilePath $Exe -ArgumentList $RunArgs -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $P.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
if (-not $P.HasExited) { Write-Warning "Killing it after $TimeoutMin min"; Stop-Process -Id $P.Id -Force }

if (-not (Test-Path $Log)) { Write-Host "SMOOTH TEST: NO LOG ($Log)"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|smooth test:" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
$Ok = ($Lines | Where-Object { $_ -match "DI TEST PASS smooth$" }) -and -not ($Lines | Where-Object { $_ -match "DI TEST FAILED" })
if ($Ok) { Write-Host "SMOOTH TEST: PASS"; exit 0 } else { Write-Host "SMOOTH TEST: FAILED"; exit 1 }
