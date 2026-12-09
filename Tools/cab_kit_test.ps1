# The cab kit's hands-off check (vehicle upgrades V4: Docs/VehicleUpgrades.md, Source/DeadIron/VehicleUpgrades/
# DICabKitTest.h). One copy loads the estate on its own, orders a Ranger and fits her the tyre pressure kit
# (a valve in her cab that does nothing without air), then the onboard compressor (her own sim gets air and
# tyre pressure control), gets in and lets her tyres down from the seat, fits air horns, and at night lights
# each lamp set in turn: her headlamps, spot lamps, flood lamps, roof lamp bar and rear work lamps. It checks
# the lamps draw her battery, saves a picture of each set's reach (Saved/Screenshots/.../cabkit_night_*.png),
# then on a wet night fits her tilt, oil temperature and wading gauges (checked drawn and reading), the
# heater and demister, wireless set, lockers and roof rack, checks her glass mists with her in it, and quits. Exit code 0 only if every step passed. About 3 minutes; leave the window alone.
#
#   powershell -ExecutionPolicy Bypass -File Tools\cab_kit_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\cab_kit_test.ps1 -Game <packaged DeadIron.exe>
#
# Needs Tools/vehicles/ue_import_vehicles.py run since the cab kit's models came in (parts/upg_*.glb).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[int]$TimeoutMin = 12
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIron.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$Log = Join-Path $Logs "cabkit.log"
Remove-Item -ErrorAction SilentlyContinue $Log

$RunArgs = $Pre + @("/Game/Maps/Estate?DIName=CabKit", "-DICabKitTest", "-ABSLOG=`"$Log`"", "-windowed", "-ResX=1280", "-ResY=720", '-ExecCmds="t.MaxFPS 60"', "-log", "-nosplash")
Write-Host "Cab kit check: the estate, on its own"
$Proc = Start-Process -FilePath $Exe -ArgumentList $RunArgs -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 5 }
if (-not $Proc.HasExited) { Write-Warning "Killing $($Proc.Id) after $TimeoutMin min"; Stop-Process -Id $Proc.Id -Force }

if (-not (Test-Path $Log)) { Write-Host "NO LOG ($Log)"; Write-Host "CAB KIT TEST: FAILED"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
$Ok = $true
$Expect = @("cabkit:order", "cabkit:valve", "cabkit:air", "cabkit:tyres-down", "cabkit:horns", "cabkit:lamps-lit", "cabkit:lamps-drain",
	"cabkit:night-headlamps", "cabkit:night-spotLamps", "cabkit:night-floodLamps", "cabkit:night-roofLampBar", "cabkit:night-workLamps",
	"cabkit:gauges", "cabkit:heater-wireless", "cabkit:mist", "cabkit:heater-on", "cabkit:done")
foreach ($E in $Expect)
{
	if (-not ($Lines | Where-Object { $_ -match ("DI TEST PASS " + [regex]::Escape($E)) })) { Write-Host "  MISSING PASS: $E"; $Ok = $false }
}
if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { $Ok = $false }
$Shots = Get-ChildItem -Recurse -ErrorAction SilentlyContinue (Join-Path (Split-Path $Project -Parent) "Saved\Screenshots") -Filter "cabkit_night_*.png"
$Shots | ForEach-Object { Write-Host "  picture: $($_.FullName)" }
if ($Ok) { Write-Host "CAB KIT TEST: PASS"; exit 0 } else { Write-Host "CAB KIT TEST: FAILED"; exit 1 }
