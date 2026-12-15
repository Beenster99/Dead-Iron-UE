# The contracts' co-op check, hands off, on one PC (Docs/Contracts.md "The check"): one copy hosts the
# yard, a second joins it at 127.0.0.1. The host finds tier 3 shut, the first truck free and a second
# beyond an empty purse; puts a card on the noticeboard; the guest takes it at the board from its own
# machine; the host makes it true and it is paid, with the early bonus, into the one purse; the purse
# buys a trailer; the book saves and loads the same; the guest sees the card done, the pay and the purse
# (Source/DeadIron/Contracts/DIContractTest.h). Each copy logs "DI TEST PASS" / "DI TEST FAILED" lines and
# quits; this script prints them. Exit code 0 only if every step passed on both. Build the yard and dress
# its shed first (Tools/ue_build_yard.py, Tools/shed/ue_shed.py), so the yard has its noticeboard.
#
#   powershell -ExecutionPolicy Bypass -File Tools\contract_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\contract_test.ps1 -Game <packaged DeadIron.exe>

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[int]$TimeoutMin = 12,
	[switch]$OffScreen   # no windows (-RenderOffScreen) and no log consoles, so it can run while someone else has the screen
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIron.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$HostLog = Join-Path $Logs "contract_host.log"
$GuestLog = Join-Path $Logs "contract_guest.log"
Remove-Item -ErrorAction SilentlyContinue $HostLog, $GuestLog

$Common = if ($OffScreen) { @("-RenderOffScreen", "-unattended", '-ExecCmds="t.MaxFPS 60"', "-nosplash") } else { @("-windowed", "-ResX=1280", "-ResY=720", '-ExecCmds="t.MaxFPS 60"', "-log", "-nosplash") }

Write-Host "Host: the yard, listening on 7777"
$HostArgs = $Pre + @("/Game/Maps/Yard?listen?play?DIName=ContractHost", "-DIContractTest=host", "-ABSLOG=`"$HostLog`"", "-WinX=0", "-WinY=40") + $Common
$HostProc = Start-Process -FilePath $Exe -ArgumentList $HostArgs -PassThru
Start-Sleep -Seconds 40   # loaded and hosting before the guest knocks

Write-Host "Guest: joining 127.0.0.1"
$GuestArgs = $Pre + @("127.0.0.1?DIName=ContractGuest", "-DIContractTest=guest", "-ABSLOG=`"$GuestLog`"", "-WinX=1290", "-WinY=40") + $Common
$GuestProc = Start-Process -FilePath $Exe -ArgumentList $GuestArgs -PassThru

$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while ((-not $HostProc.HasExited -or -not $GuestProc.HasExited) -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($GuestLog, $HostLog))) { Start-Sleep -Seconds 5 }
foreach ($P in @($HostProc, $GuestProc)) { if (-not $P.HasExited) { Write-Warning "Killing $($P.Id) after $TimeoutMin min"; Stop-Process -Id $P.Id -Force } }

$Ok = $true
function Check([string]$Name, [string]$Path, [string[]]$Expect)
{
	if (-not (Test-Path $Path)) { Write-Host "$Name : NO LOG ($Path)"; $script:Ok = $false; return }
	$Lines = Select-String -Path $Path -Pattern "DI TEST|Net: network failure|Net: travel failure|Net: .* joined|\[DeadIron\] contracts:" | ForEach-Object { $_.Line }
	Write-Host "== $Name ($Path)"
	$Lines | ForEach-Object { Write-Host "  $_" }
	foreach ($E in $Expect)
	{
		if (-not ($Lines | Where-Object { $_ -match ("DI TEST PASS " + [regex]::Escape($E)) })) { Write-Host "  MISSING PASS: $E"; $script:Ok = $false }
	}
	if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { $script:Ok = $false }
}
Check "Host" $HostLog @("contract:joined", "contract:board-page", "contract:tiers", "contract:first-truck-free", "contract:cant-afford", "contract:posted", "contract:guest-took", "contract:paid", "contract:bought", "contract:saved", "contract:host-done")
Check "Guest" $GuestLog @("contract:guest-asked", "contract:guest-saw-pay", "contract:guest-banner", "contract:guest-told", "contract:guest-done")
if ($Ok) { Write-Host "CONTRACT TEST: PASS"; exit 0 } else { Write-Host "CONTRACT TEST: FAILED"; exit 1 }
