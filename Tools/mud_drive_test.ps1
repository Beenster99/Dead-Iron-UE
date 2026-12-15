# The flung mud's drive check (Docs/Mud.md "Tests"; Source/DeadIron/Mud/DIMudDriveTest.h): in the estate (or
# -Map), a Ranger driven through a bog for 16 s with a camera beside her rear wheel (her tyres' globs and spray),
# then her side once she stops (the mud built up on her). Prints the DI TEST and "mud drive" lines and where the
# screenshots are. Exit 0 only if "MUD DRIVE TEST: PASS" and nothing failed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\mud_drive_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\mud_drive_test.ps1 -Game <packaged exe>
#
# Needs Tools/ue_build_mud.py run once and the map built; with -Game, the packaged estate.
# Leave the window alone while it runs (about a minute).
param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[string]$Map = "Estate",
	[int]$ResX = 2560,
	[int]$ResY = 1440,
	[int]$TimeoutMin = 5,
	[int]$DriveFor = 18,
	[string]$Kind = "ranger",   # any truck kind (Data/Vehicles/kinds.json)
	[switch]$RealGround,       # the estate's own ground as it is (no bog): what a player drives through
	[switch]$Fast,             # high gears, foot down, straight on for 40 s (her mud at speed)
	[switch]$Hidden          # drawn off screen (no window): the pictures are still taken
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
$Log = Join-Path $Logs "mud_drive_test.log"
Remove-Item -ErrorAction SilentlyContinue $Log

$RunArgs = $Pre + @("/Game/Maps/$Map", "-DIMudDriveTest", "-DIMudDriveFor=$DriveFor", "-DIWeather=dry", "-DIClock=11", "-ABSLOG=`"$Log`"", "-windowed", "-ResX=$ResX", "-ResY=$ResY", "-log", "-nosplash", "-LiveCoding=0", "-unattended")
# (-log opens a console window that -RenderOffScreen does not hide: off screen, -ABSLOG writes the log without it.)
$RunArgs += "-DIMudDriveKind=$Kind"
if ($RealGround) { $RunArgs += "-DIMudDriveRealGround" }
if ($Fast) { $RunArgs += "-DIMudDriveFast" }
if ($Hidden) { $RunArgs = @($RunArgs | Where-Object { $_ -ne "-log" -and $_ -ne "-windowed" }) + "-RenderOffScreen" }
Write-Host "The $Map : a $Kind driven through a bog (leave the window alone)"
$P = Start-Process -FilePath $Exe -ArgumentList $RunArgs -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $P.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
if (-not $P.HasExited) { Write-Warning "Killing it after $TimeoutMin min"; Stop-Process -Id $P.Id -Force }

if (-not (Test-Path $Log)) { Write-Host "MUD DRIVE TEST: NO LOG ($Log)"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|mud drive test|MUD DRIVE|\[DeadIron\] mud|NS_DIMudFling" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
$ShotDir = if ($Game -ne "") { Split-Path $Game -Parent } else { Join-Path $Root "Saved\Screenshots" }
$Shots = Get-ChildItem -Recurse -ErrorAction SilentlyContinue -Path $ShotDir -Filter "mud_drive_*.png" | ForEach-Object { $_.FullName }
$Shots | ForEach-Object { Write-Host "  screenshot: $_" }
$Ok = ($Lines | Where-Object { $_ -match "MUD DRIVE TEST: PASS" }) -and -not ($Lines | Where-Object { $_ -match "DI TEST FAILED" })
if ($Ok) { Write-Host "MUD DRIVE TEST: PASS"; exit 0 } else { Write-Host "MUD DRIVE TEST: FAILED"; exit 1 }
