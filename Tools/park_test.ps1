# Trucks on Chaos, the parked check (Docs/TruckPhysics.md "Parked"; Source/DeadIron/Vehicle/DIParkTest.h): on
# the estate's own ground, each kind stood handbrake on, out of gear, nobody in her: once 9 m in front of the
# player (as the cargo test stands her) and once nose down a 6-12 degree slope. She must come to rest and stay.
# Prints the DI TEST and "park test:" lines (every second: her speed and each wheel's load, spin, slip, brush).
#
#   powershell -ExecutionPolicy Bypass -File Tools\park_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" [-OffScreen] [-Kinds ranger,scout]
#
# -NoChaos runs the same on the old sim-moved trucks, for comparing. About 3 minutes. -OffScreen renders without a window.

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[string]$Map = "Estate",
	[int]$ResX = 1920,
	[int]$ResY = 1080,
	[int]$TimeoutMin = 12,
	[string]$Kinds = "",
	[switch]$OffScreen,
	[switch]$NoChaos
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
$Log = Join-Path $Logs "park_test.log"
Remove-Item -ErrorAction SilentlyContinue $Log

$RunArgs = $Pre + @("/Game/Maps/$Map", "-DIParkTest", "-DIWeather=dry", "-DIClock=11", "-ABSLOG=`"$Log`"", "-ResX=$ResX", "-ResY=$ResY", "-log", "-nosplash", "-LiveCoding=0")
# (-log opens a console window, which -RenderOffScreen does not hide; it took the screen another thread had
# booked, 8 Dec. -ABSLOG writes the log without it.)
if ($OffScreen) { $RunArgs = @($RunArgs | Where-Object { $_ -ne "-log" }) + "-RenderOffScreen" } else { $RunArgs += "-windowed" }
if ($Kinds -ne "") { $RunArgs += "-DIParkKinds=$Kinds" }
if ($NoChaos) { $RunArgs += "-DITrucksNoChaos" }   # (the old way, her sim moving her: for comparing)
Write-Host "The $Map : trucks parked on the ground, handbrake on: they must stay put"
$P = Start-Process -FilePath $Exe -ArgumentList $RunArgs -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $P.HasExited -and (Get-Date) -lt $Deadline) { Start-Sleep -Seconds 3 }
if (-not $P.HasExited) { Write-Warning "Killing it after $TimeoutMin min"; Stop-Process -Id $P.Id -Force }

if (-not (Test-Path $Log)) { Write-Host "PARK TEST: NO LOG ($Log)"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|park test:" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
$Ok = ($Lines | Where-Object { $_ -match "DI TEST PASS park$" }) -and -not ($Lines | Where-Object { $_ -match "DI TEST FAILED" })
if ($Ok) { Write-Host "PARK TEST: PASS"; exit 0 } else { Write-Host "PARK TEST: FAILED"; exit 1 }
