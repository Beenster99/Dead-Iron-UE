# The game loop groundwork's check, hands off, on one PC (Source/DeadIron/Loop/DILoopTest.h, Docs/Loop.md stage
# L0): one copy hosts the estate, a second joins it at 127.0.0.1. The host orders a Ranger and reads its
# history (bought, how it came), works out what it can do (winch, tow, payload, wading), puts its snorkel on
# (it wades deeper) and off again, takes a part of its own off (the loose part carries the truck it came off)
# and puts it back (reused), puts a new one from the parts book on instead (renewed), and saves and reads
# back its history. The guest reads the same history and finds the host's list of what it can do is what its
# own machine works out. Exit code 0 only if every step passed on both. -Solo runs one copy alone instead.
#
#   powershell -ExecutionPolicy Bypass -File Tools\loop_test.ps1 -Game <packaged DeadIron.exe>
#   powershell -ExecutionPolicy Bypass -File Tools\loop_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#
# Leave the two windows alone while it runs (about two minutes).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[string]$Map = "/Game/Maps/Estate",
	[int]$Port = 17795,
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
$HostLog = Join-Path $Logs "loop_host.log"
$GuestLog = Join-Path $Logs "loop_guest.log"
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
$HostArgs = $Pre + @("$Map`?listen?play?DIName=LoopHost", "-DILoopTest$Mode", "-DIFault=healthy", "-ABSLOG=`"$HostLog`"", "-WinX=0", "-WinY=40") + $Common
$HostProc = Start-Process -FilePath $Exe -ArgumentList $HostArgs -PassThru
$Procs = @($HostProc)

if (-not $Solo)
{
	# Up and hosting before the guest knocks ("DI TEST start: loop host" once the map is loaded).
	$UpBy = (Get-Date).AddMinutes($HostUpMin)
	$Up = $false
	while (-not $Up -and -not $HostProc.HasExited -and (Get-Date) -lt $UpBy)
	{
		Start-Sleep -Seconds 2
		if (Test-Path $HostLog) { $Up = [bool](Select-String -Path $HostLog -Pattern "DI TEST start: loop host" -Quiet) }
	}
	if (-not $Up)
	{
		Write-Host "Host never came up (no 'DI TEST start: loop host' in $HostUpMin min)."
		if (-not $HostProc.HasExited) { Stop-Process -Id $HostProc.Id -Force }
		Write-Host "LOOP TEST: FAILED"
		exit 1
	}
	Start-Sleep -Seconds 5
	Write-Host "Guest: joining 127.0.0.1:$Port"
	$GuestArgs = $Pre + @("127.0.0.1:$Port`?DIName=LoopGuest", "-DILoopTest=guest", "-ABSLOG=`"$GuestLog`"", "-WinX=1290", "-WinY=40") + $Common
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
$Steps = @("loop:origin", "loop:caps", "loop:kiton", "loop:kitoff", "loop:tag", "loop:reused", "loop:renewed", "loop:save")
if ($Solo) { Check "Solo" $HostLog $Steps }
else
{
	Check "Host" $HostLog $Steps
	Check "Guest" $GuestLog @("loop:seehistory", "loop:seecaps")
}
if ($Ok) { Write-Host "LOOP TEST: PASS"; exit 0 } else { Write-Host "LOOP TEST: FAILED"; exit 1 }
