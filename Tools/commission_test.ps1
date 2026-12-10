# Customer commissions' check, hands off, on one PC (Source/DeadIron/Loop/DICommissionTest.h, Docs/Loop.md stage
# L2): one copy hosts the estate, a second joins it at 127.0.0.1. The host deals a working customer's commission
# for a Scout delivered where a rough-runner Scout stands, takes it, finds the job sheet on the dash, hears the
# customer say what is short, puts the team's hand in it, sees the sheet say ready and the guest's click hand it
# over, and the card paid in full. Then a late one (paid less, never lost), a collector's Ranger collected at the
# yard by their own Lomond Carrier that drives off, and a save read back. The guest reads the sheet and hands
# the first truck over. Exit code 0 only if every step passed on both. -Solo runs one copy alone instead.
#
#   powershell -ExecutionPolicy Bypass -File Tools\commission_test.ps1 -Game <packaged DeadIron.exe>
#   powershell -ExecutionPolicy Bypass -File Tools\commission_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#
# Leave the two windows alone while it runs (about four minutes).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[string]$Map = "/Game/Maps/Estate",
	[int]$Port = 17815,
	[switch]$Solo,
	[int]$TimeoutMin = 10,
	[int]$HostUpMin = 8
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIron.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$HostLog = Join-Path $Logs "commission_host.log"
$GuestLog = Join-Path $Logs "commission_guest.log"
Remove-Item -ErrorAction SilentlyContinue $HostLog, $GuestLog

function PortTaken([int]$P)
{
	try { return [bool](Get-NetUDPEndpoint -LocalPort $P -ErrorAction SilentlyContinue) }
	catch { return $false }
}
while (PortTaken $Port) { $Port++ }

$Common = @("-windowed", "-unattended", "-Port=$Port", "-ResX=1280", "-ResY=720", '-ExecCmds="t.MaxFPS 60"', "-log", "-nosplash")
$Mode = if ($Solo) { "" } else { "=host" }
Write-Host "Host: $Map$(if (-not $Solo) { ", listening on $Port" })"
$HostArgs = $Pre + @("$Map`?listen?play?DIName=CommissionHost", "-DICommissionTest$Mode", "-DIFault=healthy", "-ABSLOG=`"$HostLog`"", "-WinX=0", "-WinY=40") + $Common
$HostProc = Start-Process -FilePath $Exe -ArgumentList $HostArgs -PassThru
$Procs = @($HostProc)

if (-not $Solo)
{
	# Up and hosting before the guest knocks ("DI TEST start: commission host" once the map is loaded).
	$UpBy = (Get-Date).AddMinutes($HostUpMin)
	$Up = $false
	while (-not $Up -and -not $HostProc.HasExited -and (Get-Date) -lt $UpBy)
	{
		Start-Sleep -Seconds 2
		if (Test-Path $HostLog) { $Up = [bool](Select-String -Path $HostLog -Pattern "DI TEST start: commission host" -Quiet) }
	}
	if (-not $Up)
	{
		Write-Host "Host never came up (no 'DI TEST start: commission host' in $HostUpMin min)."
		if (-not $HostProc.HasExited) { Stop-Process -Id $HostProc.Id -Force }
		Write-Host "COMMISSION TEST: FAILED"
		exit 1
	}
	Start-Sleep -Seconds 5
	Write-Host "Guest: joining 127.0.0.1:$Port"
	$GuestArgs = $Pre + @("127.0.0.1:$Port`?DIName=CommissionGuest", "-DICommissionTest=guest", "-ABSLOG=`"$GuestLog`"", "-WinX=1290", "-WinY=40") + $Common
	$Procs += Start-Process -FilePath $Exe -ArgumentList $GuestArgs -PassThru
}

$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (($Procs | Where-Object { -not $_.HasExited }) -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($GuestLog, $HostLog))) { Start-Sleep -Seconds 3 }
foreach ($P in $Procs) { if (-not $P.HasExited) { Write-Warning "Killing $($P.Id) after $TimeoutMin min"; Stop-Process -Id $P.Id -Force } }

$Ok = $true
function Check([string]$Name, [string]$Path, [string[]]$Expect)
{
	if (-not (Test-Path $Path)) { Write-Host "$Name : NO LOG ($Path)"; $script:Ok = $false; return }
	$Lines = Select-String -Path $Path -Pattern "DI TEST|Net: network failure|Net: travel failure" | ForEach-Object { $_.Line }
	Write-Host "== $Name ($Path)"
	$Lines | ForEach-Object { Write-Host "  $_" }
	foreach ($E in $Expect)
	{
		if (-not ($Lines | Where-Object { $_ -match ("DI TEST PASS " + [regex]::Escape($E)) })) { Write-Host "  MISSING PASS: $E"; $script:Ok = $false }
	}
	if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { $script:Ok = $false }
}
$Steps = @("commission:dealt", "commission:take", "commission:sheet", "commission:short", "commission:fix", "commission:ready", "commission:handed", "commission:paid", "commission:late", "commission:collect", "commission:save")
if ($Solo) { Check "Solo" $HostLog $Steps }
else
{
	Check "Host" $HostLog $Steps
	Check "Guest" $GuestLog @("commission:seesheet", "commission:handover")
}
if ($Ok) { Write-Host "COMMISSION TEST: PASS"; exit 0 } else { Write-Host "COMMISSION TEST: FAILED"; exit 1 }
