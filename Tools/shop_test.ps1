# The Shed Shop's hands-off check (Docs/Shop.md, Source/DeadIron/Shop/DIShopTest.h), on one PC: one copy
# hosts the Yard, a second joins it at 127.0.0.1. The host checks the catalogue, the parts book's page and
# its picture (a door on the turntable, the studio's backdrop at its grey, the whole Ranger "on her"), is
# paid, orders a door, a wheel, a plank and two cans of diesel and finds them by the delivery spot with
# the purse down by their prices, is refused what isn't sold or can't be afforded, sends everything back
# for all its money, and round-trips the save; the guest sees the host's door in its own shed and orders
# a plank with its own hands at the book. Each copy logs "DI TEST PASS" / "DI TEST FAILED" lines and
# quits; this script prints them. Exit code 0 only if every step passed on both. About 3 minutes; leave
# the windows alone.
#
#   powershell -ExecutionPolicy Bypass -File Tools\shop_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\shop_test.ps1 -Game <packaged DeadIron.exe>
#
# Needs Tools/shed/ue_shed.py run since the parts book came in (it imports and places it, tagged
# DIShopBook, and the delivery spot's marker, DIShopDelivery).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[int]$TimeoutMin = 12
)

$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIron.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game") }
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$HostLog = Join-Path $Logs "shop_host.log"
$GuestLog = Join-Path $Logs "shop_guest.log"
Remove-Item -ErrorAction SilentlyContinue $HostLog, $GuestLog

$Common = @("-windowed", "-ResX=1280", "-ResY=720", '-ExecCmds="t.MaxFPS 60"', "-log", "-nosplash")

Write-Host "Host: the yard, listening on 7777"
$HostArgs = $Pre + @("/Game/Maps/Yard?listen?play?DIName=ShopHost", "-DIShopTest=host", "-ABSLOG=`"$HostLog`"", "-WinX=0", "-WinY=40") + $Common
$HostProc = Start-Process -FilePath $Exe -ArgumentList $HostArgs -PassThru
Start-Sleep -Seconds 40   # loaded and hosting before the guest knocks

Write-Host "Guest: joining 127.0.0.1"
$GuestArgs = $Pre + @("127.0.0.1?DIName=ShopGuest", "-DIShopTest=guest", "-ABSLOG=`"$GuestLog`"", "-WinX=1290", "-WinY=40") + $Common
$GuestProc = Start-Process -FilePath $Exe -ArgumentList $GuestArgs -PassThru

$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while ((-not $HostProc.HasExited -or -not $GuestProc.HasExited) -and (Get-Date) -lt $Deadline) { Start-Sleep -Seconds 5 }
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
$HostExpect = @("shop:joined", "shop:catalogue", "shop:page", "shop:picture", "shop:on her", "shop:refused", "shop:ordered", "shop:delivered", "shop:sent back", "shop:save", "shop:guest-order-taken", "shop:host-done")
$GuestExpect = @("shop:guest-sees", "shop:guest-ordered", "shop:guest-done")
Check "Host" $HostLog $HostExpect
Check "Guest" $GuestLog $GuestExpect
if ($Ok) { Write-Host "SHOP TEST: PASS"; exit 0 } else { Write-Host "SHOP TEST: FAILED"; exit 1 }
