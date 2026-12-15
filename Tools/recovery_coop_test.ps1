# The recovery stage's co-op check, hands off, on one PC (Docs/Recovery.md): one copy hosts the proving
# ground, a second joins it at 127.0.0.1, and the two do the three recovery jobs (bogged, over the edge,
# dead on the hill) together, the guest carrying and hooking the winch's hook through its own hands'
# requests and the host working the winch (Source/DeadIron/Recovery/DIRecoveryTest.h). Each copy logs
# "DI TEST PASS" / "DI TEST FAILED" lines and quits; this script prints them. Exit code 0 only if every
# step passed on both. Build the level first (Tools/ue_build_proving.py). The host deals every truck
# healthy (-DIFault=healthy): the rescuers must start, and finding faults is the fix test's job.
#
#   powershell -ExecutionPolicy Bypass -File Tools\recovery_coop_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\recovery_coop_test.ps1 -Game <packaged DeadIron.exe>

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[int]$Perf = 0,
	[int]$TimeoutMin = 20,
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
$HostLog = Join-Path $Logs "recovery_host.log"
$GuestLog = Join-Path $Logs "recovery_guest.log"
Remove-Item -ErrorAction SilentlyContinue $HostLog, $GuestLog

$Common = if ($OffScreen) { @("-RenderOffScreen", "-unattended", '-ExecCmds="t.MaxFPS 60"', "-nosplash") } else { @("-windowed", "-ResX=1280", "-ResY=720", '-ExecCmds="t.MaxFPS 60"', "-log", "-nosplash") }
$PerfArg = if ($Perf -gt 0) { @("-DIPerf=$Perf") } else { @() }

Write-Host "Host: the proving ground, listening on 7777"
$HostArgs = $Pre + @("/Game/Maps/Proving?listen?play?DIName=RecoveryHost", "-DIRecoveryTest=host", "-DIFault=healthy", "-ABSLOG=`"$HostLog`"", "-WinX=0", "-WinY=40") + $PerfArg + $Common
$HostProc = Start-Process -FilePath $Exe -ArgumentList $HostArgs -PassThru
Start-Sleep -Seconds 40   # loaded and hosting before the guest knocks

Write-Host "Guest: joining 127.0.0.1"
$GuestArgs = $Pre + @("127.0.0.1?DIName=RecoveryGuest", "-DIRecoveryTest=guest", "-ABSLOG=`"$GuestLog`"", "-WinX=1290", "-WinY=40") + $Common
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
$HostExpect = @("recovery:joined", "recovery:bogged", "recovery:over-the-edge", "recovery:dead-on-hill", "recovery:all-three", "recovery:host-done")
if ($Perf -gt 0) { $HostExpect += "perf:60fps" }
Check "Host" $HostLog $HostExpect
Check "Guest" $GuestLog @("recovery:guest-held-hook", "recovery:guest-saw-pull", "recovery:guest-done")
if ($Ok) { Write-Host "RECOVERY TEST: PASS"; exit 0 } else { Write-Host "RECOVERY TEST: FAILED"; exit 1 }
