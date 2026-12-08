# Trucks on Chaos, the hands-off drive check (Docs/TruckPhysics.md; Source/DeadIron/Vehicle/DIChaosDriveTest.h):
# on the estate, every drivable kind in turn stood, started, driven, braked, turned, run slowly into a parked
# Ranger, laid on her side and righted, her Chaos body judged throughout. Prints the DI TEST and "chaos test:"
# lines; screenshots to Saved/Screenshots/chaos_<kind>.png. Exit 0 only if "DI TEST PASS chaos" and nothing failed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\chaos_drive_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" [-OffScreen] [-Kinds ranger,thane]
#
# -NoChaos runs the same on the old sim-moved trucks, for comparing. About 10 minutes for all nine. -OffScreen renders without a window (no screen needed).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[string]$Map = "Estate",
	[int]$ResX = 1920,
	[int]$ResY = 1080,
	[int]$TimeoutMin = 18,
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
$Log = Join-Path $Logs "chaos_drive_test.log"
Remove-Item -ErrorAction SilentlyContinue $Log

$RunArgs = $Pre + @("/Game/Maps/$Map", "-DIChaosDriveTest", "-DIWeather=dry", "-DIClock=11", "-ABSLOG=`"$Log`"", "-ResX=$ResX", "-ResY=$ResY", "-log", "-nosplash", "-LiveCoding=0")
# (-RenderOffScreen still shows a window from "UnrealEditor.exe -game", 8 Dec: it took the screen another
# thread had booked. Its window is also put far off the desktop.)
if ($OffScreen) { $RunArgs += @("-RenderOffScreen", "-windowed", "-WinX=-20000", "-WinY=-20000") } else { $RunArgs += "-windowed" }
if ($Kinds -ne "") { $RunArgs += "-DIChaosKinds=$Kinds" }
if ($NoChaos) { $RunArgs += "-DITrucksNoChaos" }   # (the old way, her sim moving her: for comparing)
Write-Host "The $Map : every truck on Chaos stood, driven, braked, turned, bumped, tipped and righted"
$P = Start-Process -FilePath $Exe -ArgumentList $RunArgs -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $P.HasExited -and (Get-Date) -lt $Deadline) { Start-Sleep -Seconds 3 }
if (-not $P.HasExited) { Write-Warning "Killing it after $TimeoutMin min"; Stop-Process -Id $P.Id -Force }

if (-not (Test-Path $Log)) { Write-Host "CHAOS DRIVE TEST: NO LOG ($Log)"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|chaos test:" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
$Ok = ($Lines | Where-Object { $_ -match "DI TEST PASS chaos$" }) -and -not ($Lines | Where-Object { $_ -match "DI TEST FAILED" })
if ($Ok) { Write-Host "CHAOS DRIVE TEST: PASS"; exit 0 } else { Write-Host "CHAOS DRIVE TEST: FAILED"; exit 1 }
