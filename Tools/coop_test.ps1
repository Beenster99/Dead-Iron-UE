# Stage 0's co-op check, hands off, on one PC: one copy hosts the estate (the map players play co-op on),
# a second joins it at 127.0.0.1, walks its character, and each checks the other
# (Source/DeadIron/Game/DIAutoTest.h). The host also carries a loose part and puts it down on the floor,
# and the guest checks it lies on the floor there too, not in the air. Then each crouches and stands three
# times and checks every body stands on the floor (coop:crouch). Each copy logs "DI TEST PASS" / "DI TEST FAILED" lines and quits;
# this script prints them. Exit code 0 only if every step passed on both.
#
# It hosts on its own port (-Port, 17777 or the next free one), never the game's 7777, so a copy of the
# game left open on the PC can't take the guest instead. The guest knocks once the host's log says it
# is up and listening, not after a fixed wait. -Map picks another level (the editor's /Game/Maps/Yard);
# a packaged build only has the estate and the baked level (Config/DefaultGame.ini MapsToCook).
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
	[string]$Map = "/Game/Maps/Estate",
	[int]$Port = 17777,
	[int]$Perf = 0,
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
$HostLog = Join-Path $Logs "coop_host.log"
$GuestLog = Join-Path $Logs "coop_guest.log"
Remove-Item -ErrorAction SilentlyContinue $HostLog, $GuestLog

# The first UDP port from -Port that nothing on this PC holds (the engine would quietly take the next
# one up, and the guest would knock on the wrong door).
function PortTaken([int]$P)
{
	try { return [bool](Get-NetUDPEndpoint -LocalPort $P -ErrorAction SilentlyContinue) }
	catch { return $false }
}
while (PortTaken $Port) { Write-Host "UDP $Port is in use, trying $($Port + 1)"; $Port++ }

$Common = @("-windowed", "-unattended", "-Port=$Port", "-ResX=1280", "-ResY=720", '-ExecCmds="t.MaxFPS 60"', "-log", "-nosplash")
$PerfArg = if ($Perf -gt 0) { @("-DIPerf=$Perf") } else { @() }

Write-Host "Host: $Map, listening on $Port"
$HostArgs = $Pre + @("$Map`?listen?play?DIName=CoopHost", "-DICoopTest=host", "-ABSLOG=`"$HostLog`"", "-WinX=0", "-WinY=40") + $PerfArg + $Common
$HostProc = Start-Process -FilePath $Exe -ArgumentList $HostArgs -PassThru

# Loaded and hosting before the guest knocks: the host's test starts in the game mode's BeginPlay, once
# the map is up and listening ("DI TEST start: coop host").
$UpBy = (Get-Date).AddMinutes($HostUpMin)
$Up = $false
while (-not $Up -and -not $HostProc.HasExited -and (Get-Date) -lt $UpBy)
{
	Start-Sleep -Seconds 2
	if (Test-Path $HostLog) { $Up = [bool](Select-String -Path $HostLog -Pattern "DI TEST start: coop host" -Quiet) }
}
if (-not $Up)
{
	Write-Host "Host never came up on $Map (no 'DI TEST start: coop host' in $HostUpMin min). Last lines of its log:"
	if (Test-Path $HostLog) { Get-Content $HostLog -Tail 25 | ForEach-Object { Write-Host "  $_" } }
	DIStopTree @($HostProc.Id) (Split-Path $Exe -Parent)
	Write-Host "COOP TEST: FAILED"
	exit 1
}
Start-Sleep -Seconds 5   # (a moment for the first frames)

Write-Host "Guest: joining 127.0.0.1:$Port"
$GuestArgs = $Pre + @("127.0.0.1:$Port`?DIName=CoopGuest", "-DICoopTest=guest", "-ABSLOG=`"$GuestLog`"", "-WinX=1290", "-WinY=40") + $Common
$GuestProc = Start-Process -FilePath $Exe -ArgumentList $GuestArgs -PassThru

$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while ((-not $HostProc.HasExited -or -not $GuestProc.HasExited) -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($GuestLog, $HostLog))) { Start-Sleep -Seconds 5 }
foreach ($P in @($HostProc, $GuestProc)) { if (-not $P.HasExited) { Write-Warning "Stopping $($P.Id) (finished, failed or timed out)" } }
# (The whole tree: stopping only the launcher left the game running into the next check.)
DIStopTree @($HostProc.Id, $GuestProc.Id) (Split-Path $Exe -Parent)

$Ok = $true
function Check([string]$Name, [string]$Path, [string[]]$Expect)
{
	if (-not (Test-Path $Path)) { Write-Host "$Name : NO LOG ($Path)"; $script:Ok = $false; return }
	$Lines = Select-String -Path $Path -Pattern "DI TEST|Net: network failure|Net: travel failure|Net: .* joined|Failed to enter|could not be found" | ForEach-Object { $_.Line }
	Write-Host "== $Name ($Path)"
	$Lines | ForEach-Object { Write-Host "  $_" }
	foreach ($E in $Expect)
	{
		if (-not ($Lines | Where-Object { $_ -match ("DI TEST PASS " + [regex]::Escape($E)) })) { Write-Host "  MISSING PASS: $E"; $script:Ok = $false }
	}
	if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { $script:Ok = $false }
	if (-not $script:Ok -and -not ($Lines | Where-Object { $_ -match "DI TEST (PASS|FAILED|waiting)" }))
	{
		Write-Host "  (no test lines: last lines of the log)"
		Get-Content $Path -Tail 25 | ForEach-Object { Write-Host "    $_" }
	}
}
$HostExpect = @("coop:joined", "coop:seen-guest-walk", "coop:part-down", "coop:crouch", "coop:host-done")
if ($Perf -gt 0) { $HostExpect += "perf:60fps" }
Check "Host" $HostLog $HostExpect
Check "Guest" $GuestLog @("coop:have-character", "coop:guest-sees-part-down", "coop:walked-and-see-host", "coop:crouch")
if ($Ok) { Write-Host "COOP TEST: PASS"; exit 0 } else { Write-Host "COOP TEST: FAILED"; exit 1 }
