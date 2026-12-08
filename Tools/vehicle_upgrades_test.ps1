# The vehicle upgrades' hands-off check (Docs/VehicleUpgrades.md, Source/DeadIron/VehicleUpgrades/
# DIVehicleUpgradeTest.h), on one PC: one copy hosts the estate, a second joins it at 127.0.0.1. The host
# orders a Ranger, is paid, buys the helper springs from the parts book's Vehicle upgrades chapter, fits
# them (her own sim's rear springs 35 % stiffer), is told why they won't go on a Thane, takes them off
# (back to her kind's), checks the save names them on her, and bolts on a heavy winch (recovery gear:
# the recovery world's numbers for her winch twice her kind's pull); the guest checks it sees her springs
# stiffen and go back on its own machine. Each copy logs "DI TEST PASS" / "DI TEST FAILED" lines and
# quits; this script prints them. Exit code 0 only if every step passed on both. About 3 minutes; leave
# the windows alone.
#
#   powershell -ExecutionPolicy Bypass -File Tools\vehicle_upgrades_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\vehicle_upgrades_test.ps1 -Game <packaged DeadIron.exe>
#
# Needs Tools/vehicles/ue_import_vehicles.py run since the upgrades' models came in (parts/upg_*.glb).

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
$HostLog = Join-Path $Logs "vupgrades_host.log"
$GuestLog = Join-Path $Logs "vupgrades_guest.log"
Remove-Item -ErrorAction SilentlyContinue $HostLog, $GuestLog

$Common = @("-windowed", "-ResX=1280", "-ResY=720", '-ExecCmds="t.MaxFPS 60"', "-log", "-nosplash")

Write-Host "Host: the estate, listening on 7777"
$HostArgs = $Pre + @("/Game/Maps/Estate?listen?play?DIName=UpgradeHost", "-DIVehicleUpgradeTest=host", "-ABSLOG=`"$HostLog`"", "-WinX=0", "-WinY=40") + $Common
$HostProc = Start-Process -FilePath $Exe -ArgumentList $HostArgs -PassThru
Start-Sleep -Seconds 40   # loaded and hosting before the guest knocks

Write-Host "Guest: joining 127.0.0.1"
$GuestArgs = $Pre + @("127.0.0.1?DIName=UpgradeGuest", "-DIVehicleUpgradeTest=guest", "-ABSLOG=`"$GuestLog`"", "-WinX=1290", "-WinY=40") + $Common
$GuestProc = Start-Process -FilePath $Exe -ArgumentList $GuestArgs -PassThru

$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while ((-not $HostProc.HasExited -or -not $GuestProc.HasExited) -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($GuestLog, $HostLog))) { Start-Sleep -Seconds 5 }
foreach ($P in @($HostProc, $GuestProc)) { if (-not $P.HasExited) { Write-Warning "Killing $($P.Id) after $TimeoutMin min"; Stop-Process -Id $P.Id -Force } }

$Ok = $true
function Check([string]$Name, [string]$Path, [string[]]$Expect)
{
	if (-not (Test-Path $Path)) { Write-Host "$Name : NO LOG ($Path)"; $script:Ok = $false; return }
	$Lines = Select-String -Path $Path -Pattern "DI TEST|Net: network failure|Net: travel failure|Net: .* joined" | ForEach-Object { $_.Line }
	Write-Host "== $Name ($Path)"
	$Lines | ForEach-Object { Write-Host "  $_" }
	foreach ($E in $Expect)
	{
		if (-not ($Lines | Where-Object { $_ -match ("DI TEST PASS " + [regex]::Escape($E)) })) { Write-Host "  MISSING PASS: $E"; $script:Ok = $false }
	}
	if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { $script:Ok = $false }
}
$HostExpect = @("vupgrades:joined", "vupgrades:book", "vupgrades:order", "vupgrades:bought", "vupgrades:delivered", "vupgrades:fitted", "vupgrades:refused", "vupgrades:removed", "vupgrades:save", "vupgrades:tyres", "vupgrades:winch", "vupgrades:host-done")
$GuestExpect = @("vupgrades:guest-sees-on", "vupgrades:guest-sees-off", "vupgrades:guest-done")
Check "Host" $HostLog $HostExpect
Check "Guest" $GuestLog $GuestExpect
if ($Ok) { Write-Host "VEHICLE UPGRADES TEST: PASS"; exit 0 } else { Write-Host "VEHICLE UPGRADES TEST: FAILED"; exit 1 }
