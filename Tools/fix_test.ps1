# Stage 3's exit test, hands off, on one PC: one copy hosts the yard, a second joins it at 127.0.0.1,
# and together they find, fix and start the truck in each of the yard's three conditions (flat
# batteries, a dry tank with air in the line, a seized stop lever) and after a ford (a drowned engine,
# water in the fuel, a damp starter), then drive her out
# (Source/DeadIron/Fix/DIFixTest.h). Each copy logs "DI TEST PASS" / "DI TEST FAILED" lines and quits;
# this script prints them. Exit code 0 only if every step passed on both.
#
#   powershell -ExecutionPolicy Bypass -File Tools\fix_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\fix_test.ps1 -Game <packaged DeadIron.exe>
#
# Needs Tools/ue_build_workshop.py and Tools/ue_build_fix.py run once (their sounds and materials); it
# runs without them, silent and with grey smoke.
# (Frame rate: Tools/coop_test.ps1 -Perf 30, which this leaves alone.)

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[int]$TimeoutMin = 32
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIron.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$HostLog = Join-Path $Logs "fix_host.log"
$GuestLog = Join-Path $Logs "fix_guest.log"
Remove-Item -ErrorAction SilentlyContinue $HostLog, $GuestLog

$Common = @("-windowed", "-ResX=1280", "-ResY=720", '-ExecCmds="t.MaxFPS 60"', "-log", "-nosplash")

Write-Host "Host: the yard, listening on 7777"
$HostArgs = $Pre + @("/Game/Maps/Yard?listen?play?DIName=FixHost", "-DIFixTest=host", "-DISeed=3", "-ABSLOG=`"$HostLog`"", "-WinX=0", "-WinY=40") + $Common
$HostProc = Start-Process -FilePath $Exe -ArgumentList $HostArgs -PassThru
Start-Sleep -Seconds 40   # loaded and hosting before the guest knocks

Write-Host "Guest: joining 127.0.0.1"
$GuestArgs = $Pre + @("127.0.0.1?DIName=FixGuest", "-DIFixTest=guest", "-ABSLOG=`"$GuestLog`"", "-WinX=1290", "-WinY=40") + $Common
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
$Rounds = @("batteries", "fuel", "stop", "forded")
$HostExpect = @("fix:joined", "fix:batteries:topped-up", "fix:drove-out", "fix:host-done")
$GuestExpect = @("fix:guest-done")
foreach ($R in $Rounds)
{
	$HostExpect += @("fix:${R}:wont-start", "fix:${R}:guest-says-fixed", "fix:${R}:guest-found-it", "fix:${R}:started", "fix:${R}:runs")
	$GuestExpect += @("fix:${R}:diagnosed $R")
}
$GuestExpect += "fix:fuel:bled"
# After a ford: her starter dried, the bowl drained, bled, the injectors cracked for the host to turn her over and done up.
$HostExpect += @("fix:forded:guest-says-cracked", "fix:forded:guest-cracked", "fix:forded:blown-clear")
$GuestExpect += @("fix:forded:dried", "fix:forded:drained", "fix:forded:bled", "fix:forded:done-up")
Check "Host" $HostLog $HostExpect
Check "Guest" $GuestLog $GuestExpect
if ($Ok) { Write-Host "FIX TEST: PASS"; exit 0 } else { Write-Host "FIX TEST: FAILED"; exit 1 }
