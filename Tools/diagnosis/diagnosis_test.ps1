# The fault-finding board's co-op check, hands off, on one PC (Docs/Diagnosis.md "The fault-finding board",
# Source/DeadIron/Diagnosis/DIDiagnosisTest.h): one copy hosts the estate, a second joins it at 127.0.0.1, and
# the two work a flat-battery card on the Ranger in the truck bay at the shed's one whiteboard, each answering
# a question in turn through their own hands; both must see the same card and the board must find the
# batteries. The host then files it in the casebook, saves, takes the clipboard out to the Ranger and works her
# card from it, and hangs the clipboard back on its hook. Each copy logs "DI TEST PASS" / "DI TEST FAILED"
# lines and quits; this script prints them. Exit code 0 only if every step passed on both.
#
# Like Tools/coop_test.ps1 it hosts on its own port (-Port, 17778 or the next free one) and the guest knocks
# once the host's log says it is up.
#
#   powershell -ExecutionPolicy Bypass -File Tools\diagnosis\diagnosis_test.ps1 -Game <packaged DeadIron.exe>
#   powershell -ExecutionPolicy Bypass -File Tools\diagnosis\diagnosis_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) "DeadIron.uproject"),
	[string]$Map = "/Game/Maps/Estate",
	[int]$Port = 17778,
	[int]$Perf = 0,
	[int]$TimeoutMin = 10,
	[int]$HostUpMin = 8
)

. (Join-Path $PSScriptRoot "..\release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIron.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$HostLog = Join-Path $Logs "diagnosis_host.log"
$GuestLog = Join-Path $Logs "diagnosis_guest.log"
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
$HostArgs = $Pre + @("$Map`?listen?play?DIName=BoardHost", "-DIDiagnosisTest=host", "-ABSLOG=`"$HostLog`"", "-WinX=0", "-WinY=40") + $PerfArg + $Common
$HostProc = Start-Process -FilePath $Exe -ArgumentList $HostArgs -PassThru

# Loaded and hosting before the guest knocks: the host's test starts in the game mode's BeginPlay, once
# the map is up and listening ("DI TEST start: diagnosis host").
$UpBy = (Get-Date).AddMinutes($HostUpMin)
$Up = $false
while (-not $Up -and -not $HostProc.HasExited -and (Get-Date) -lt $UpBy)
{
	Start-Sleep -Seconds 2
	if (Test-Path $HostLog) { $Up = [bool](Select-String -Path $HostLog -Pattern "DI TEST start: diagnosis host" -Quiet) }
}
if (-not $Up)
{
	Write-Host "Host never came up on $Map (no 'DI TEST start: diagnosis host' in $HostUpMin min). Last lines of its log:"
	if (Test-Path $HostLog) { Get-Content $HostLog -Tail 25 | ForEach-Object { Write-Host "  $_" } }
	if (-not $HostProc.HasExited) { Stop-Process -Id $HostProc.Id -Force }
	Write-Host "DIAGNOSIS TEST: FAILED"
	exit 1
}
Start-Sleep -Seconds 5   # (a moment for the first frames)

Write-Host "Guest: joining 127.0.0.1:$Port"
$GuestArgs = $Pre + @("127.0.0.1:$Port`?DIName=BoardGuest", "-DIDiagnosisTest=guest", "-ABSLOG=`"$GuestLog`"", "-WinX=1290", "-WinY=40") + $Common
$GuestProc = Start-Process -FilePath $Exe -ArgumentList $GuestArgs -PassThru

$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while ((-not $HostProc.HasExited -or -not $GuestProc.HasExited) -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($GuestLog, $HostLog))) { Start-Sleep -Seconds 5 }
foreach ($P in @($HostProc, $GuestProc)) { if (-not $P.HasExited) { Write-Warning "Killing $($P.Id) after $TimeoutMin min"; Stop-Process -Id $P.Id -Force } }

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
$HostExpect = @("diag:board", "diag:truck", "diag:joined", "diag:panel", "diag:card", "diag:host-answered", "diag:found", "diag:casebook", "diag:saved", "diag:field", "diag:clipboard-back", "diag:tests-wrote", "diag:found-by-tests", "diag:diagnosed", "diag:host-done")
if ($Perf -gt 0) { $HostExpect += "perf:60fps" }
Check "Host" $HostLog $HostExpect
Check "Guest" $GuestLog @("diag:have-board", "diag:guest-answered", "diag:guest-sees-found", "diag:guest-done")
if ($Ok) { Write-Host "DIAGNOSIS TEST: PASS"; exit 0 } else { Write-Host "DIAGNOSIS TEST: FAILED"; exit 1 }
