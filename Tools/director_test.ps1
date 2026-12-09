# The director's co-op check, hands off (Docs/Director.md "Checks"): one copy hosts the estate, a second joins it
# at 127.0.0.1. A CB jump start is dealt inside her own wedge; the guest hears it by the shed's set, calls back
# (the wedge narrows, the pay drops) and takes it over the air; the host walks out and finds her; the guest's
# pencil mark reaches the host; a chance encounter is come upon and taken; the director saves and loads the same
# (Source/DeadIron/Director/DIDirectorTest.h). Each copy logs "DI TEST PASS" / "DI TEST FAILED" lines and quits;
# this script prints them. Exit code 0 only if every step passed on both. Build the estate and dress its shed
# first (the estate builder, Tools/shed/ue_shed.py), so the shed has its noticeboard.
#
#   powershell -ExecutionPolicy Bypass -File Tools\director_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\director_test.ps1 -Game <packaged DeadIron.exe>

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[int]$TimeoutMin = 20
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIron.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$HostLog = Join-Path $Logs "director_host.log"
$GuestLog = Join-Path $Logs "director_guest.log"
Remove-Item -ErrorAction SilentlyContinue $HostLog, $GuestLog

$Common = @("-windowed", "-ResX=1280", "-ResY=720", '-ExecCmds="t.MaxFPS 60"', "-log", "-nosplash")

Write-Host "Host: the estate, listening on 7777"
$HostArgs = $Pre + @("/Game/Maps/Estate?listen?play?DIName=DirectorHost", "-DIDirectorTest=host", "-DISeed=4242", "-ABSLOG=`"$HostLog`"", "-WinX=0", "-WinY=40") + $Common
$HostProc = Start-Process -FilePath $Exe -ArgumentList $HostArgs -PassThru
Start-Sleep -Seconds 60   # the estate loaded and hosting before the guest knocks

Write-Host "Guest: joining 127.0.0.1"
$GuestArgs = $Pre + @("127.0.0.1?DIName=DirectorGuest", "-DIDirectorTest=guest", "-ABSLOG=`"$GuestLog`"", "-WinX=1290", "-WinY=40") + $Common
$GuestProc = Start-Process -FilePath $Exe -ArgumentList $GuestArgs -PassThru

$Deadline = (Get-Date).AddMinutes($TimeoutMin)
# (Once the host has quit, the guest has a minute and a half to finish and quit too: it has nothing left to do.)
$HostGone = $null
while ((-not $HostProc.HasExited -or -not $GuestProc.HasExited) -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($GuestLog, $HostLog)))
{
	if ($HostProc.HasExited -and $HostGone -eq $null) { $HostGone = Get-Date }
	if ($HostGone -ne $null -and (Get-Date) -gt $HostGone.AddSeconds(90)) { Write-Warning "The host quit 90 s ago; the guest hasn't"; break }
	Start-Sleep -Seconds 5
}
foreach ($P in @($HostProc, $GuestProc)) { if (-not $P.HasExited) { Write-Warning "Killing $($P.Id) after $TimeoutMin min"; Stop-Process -Id $P.Id -Force } }

$Ok = $true
function Check([string]$Name, [string]$Path, [string[]]$Expect)
{
	if (-not (Test-Path $Path)) { Write-Host "$Name : NO LOG ($Path)"; $script:Ok = $false; return }
	$Lines = Select-String -Path $Path -Pattern "DI TEST|Net: network failure|Net: travel failure|Net: .* joined|LogDIDirector" | ForEach-Object { $_.Line }
	Write-Host "== $Name ($Path)"
	$Lines | ForEach-Object { Write-Host "  $_" }
	foreach ($E in $Expect)
	{
		if (-not ($Lines | Where-Object { $_ -match ("DI TEST PASS " + [regex]::Escape($E)) })) { Write-Host "  MISSING PASS: $E"; $script:Ok = $false }
	}
	if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { $script:Ok = $false }
}
Check "Host" $HostLog @("director:joined", "director:paper-map", "director:cb-dealt", "director:cb-sets", "director:called-back", "director:guest-took", "director:found", "director:pencil", "director:chance", "director:saved", "director:host-done")
Check "Guest" $GuestLog @("director:guest-heard", "director:guest-heard-back", "director:guest-saw-found", "director:guest-done")
if ($Ok) { Write-Host "DIRECTOR TEST: PASS"; exit 0 } else { Write-Host "DIRECTOR TEST: FAILED"; exit 1 }
