# Stage 0's co-op check, hands off, on one PC: one copy hosts the yard, a second joins it at 127.0.0.1,
# walks its character forward, and each checks the other (Source/DeadIron/Game/DIAutoTest.h). Each copy
# logs "DI TEST PASS" / "DI TEST FAILED" lines and quits; this script prints them. Exit code 0 only if
# every step passed on both.
#
#   powershell -ExecutionPolicy Bypass -File Tools\coop_test.ps1 -Game <packaged DeadIron.exe>
#   powershell -ExecutionPolicy Bypass -File Tools\coop_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#
# With -Editor the two copies run as -game from the editor build (no packaging needed). Test runs never
# open the router (UPnP). Both copies run windowed at 1280x720, capped at 60 fps, as they share the GPU.
# Add -Perf 30 to also measure the host's frame rate for 30 s (it passes at 60 fps average or better;
# the cap makes 60 the most it can show, so for the real number run -DIPerf alone, uncapped).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[int]$Perf = 0,
	[int]$TimeoutMin = 10
)

$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIron.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game") }
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$HostLog = Join-Path $Logs "coop_host.log"
$GuestLog = Join-Path $Logs "coop_guest.log"
Remove-Item -ErrorAction SilentlyContinue $HostLog, $GuestLog

$Common = @("-windowed", "-ResX=1280", "-ResY=720", '-ExecCmds="t.MaxFPS 60"', "-log", "-nosplash")
$PerfArg = if ($Perf -gt 0) { @("-DIPerf=$Perf") } else { @() }

Write-Host "Host: the yard, listening on 7777"
$HostArgs = $Pre + @("/Game/Maps/Yard?listen?play?DIName=CoopHost", "-DICoopTest=host", "-ABSLOG=`"$HostLog`"", "-WinX=0", "-WinY=40") + $PerfArg + $Common
$HostProc = Start-Process -FilePath $Exe -ArgumentList $HostArgs -PassThru
Start-Sleep -Seconds 40   # loaded and hosting before the guest knocks

Write-Host "Guest: joining 127.0.0.1"
$GuestArgs = $Pre + @("127.0.0.1?DIName=CoopGuest", "-DICoopTest=guest", "-ABSLOG=`"$GuestLog`"", "-WinX=1290", "-WinY=40") + $Common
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
$HostExpect = @("coop:joined", "coop:seen-guest-walk", "coop:host-done")
if ($Perf -gt 0) { $HostExpect += "perf:60fps" }
Check "Host" $HostLog $HostExpect
Check "Guest" $GuestLog @("coop:have-character", "coop:walked-and-see-host")
if ($Ok) { Write-Host "COOP TEST: PASS"; exit 0 } else { Write-Host "COOP TEST: FAILED"; exit 1 }
