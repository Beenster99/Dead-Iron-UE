# The sandblaster's check, hands off, on one PC (Source/DeadIron/Workshop/DIBlasterTest.h): one copy hosts
# the estate, a second joins it at 127.0.0.1, and each takes the blaster to a wing laid in front of it,
# blasts, lets go, blasts again and puts it away with the button still down. Each checks its own blaster
# stops and goes quiet, and watches the other's as it sees it (the person's 0.5.2 co-op test: the
# guest's blaster kept blasting and its sound never stopped). The host passes "guest" once it has seen
# the guest's blaster start and stop and the guest has gone. Exit code 0 only if every step passed on
# both. -Solo runs one copy alone instead.
#
#   powershell -ExecutionPolicy Bypass -File Tools\blaster_test.ps1 -Game <packaged DeadIron.exe>
#   powershell -ExecutionPolicy Bypass -File Tools\blaster_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#
# -Shots <folder> (with -Solo): screenshots of the look as it goes, at 1920 x 1080, for the side by side with
# the clip: python3 Tools/workshop/compare_shots.py --shots <folder> --clip <the clip> --out <folder>.

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[string]$Map = "/Game/Maps/Estate",
	[int]$Port = 17781,
	[switch]$Solo,
	[int]$TimeoutMin = 8,
	[int]$HostUpMin = 8,
	[string]$Shots = ""
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIron.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$HostLog = Join-Path $Logs "blaster_host.log"
$GuestLog = Join-Path $Logs "blaster_guest.log"
Remove-Item -ErrorAction SilentlyContinue $HostLog, $GuestLog

function PortTaken([int]$P)
{
	try { return [bool](Get-NetUDPEndpoint -LocalPort $P -ErrorAction SilentlyContinue) }
	catch { return $false }
}
while (PortTaken $Port) { $Port++ }

$Res = if ($Shots -ne "") { @("-ResX=1920", "-ResY=1080") } else { @("-ResX=1280", "-ResY=720") }
$Common = @("-windowed", "-unattended", "-Port=$Port") + $Res + @( '-ExecCmds="t.MaxFPS 60"', "-log", "-nosplash")
$Mode = if ($Solo) { "" } else { "=host" }
Write-Host "Host: $Map$(if (-not $Solo) { ", listening on $Port" })"
$HostArgs = $Pre + @("$Map`?listen?play?DIName=BlastHost", "-DIBlasterTest$Mode", "-ABSLOG=`"$HostLog`"", "-WinX=0", "-WinY=40") + $Common
if ($Shots -ne "") { $HostArgs += "-DIBlasterShots=`"$Shots`"" }
$HostProc = Start-Process -FilePath $Exe -ArgumentList $HostArgs -PassThru
$Procs = @($HostProc)

if (-not $Solo)
{
	# Up and hosting before the guest knocks ("DI TEST start: blaster host" once the map is loaded).
	$UpBy = (Get-Date).AddMinutes($HostUpMin)
	$Up = $false
	while (-not $Up -and -not $HostProc.HasExited -and (Get-Date) -lt $UpBy)
	{
		Start-Sleep -Seconds 2
		if (Test-Path $HostLog) { $Up = [bool](Select-String -Path $HostLog -Pattern "DI TEST start: blaster host" -Quiet) }
	}
	if (-not $Up)
	{
		Write-Host "Host never came up (no 'DI TEST start: blaster host' in $HostUpMin min)."
		if (-not $HostProc.HasExited) { Stop-Process -Id $HostProc.Id -Force }
		Write-Host "BLASTER TEST: FAILED"
		exit 1
	}
	Start-Sleep -Seconds 5
	Write-Host "Guest: joining 127.0.0.1:$Port"
	$GuestArgs = $Pre + @("127.0.0.1:$Port`?DIName=BlastGuest", "-DIBlasterTest=guest", "-ABSLOG=`"$GuestLog`"", "-WinX=1290", "-WinY=40") + $Common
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
$Steps = @("blaster:blaster", "blaster:fire", "blaster:letgo", "blaster:switch")
if ($Solo) { Check "Solo" $HostLog $Steps }
else
{
	Check "Host" $HostLog ($Steps + @("blaster:guest"))
	Check "Guest" $GuestLog $Steps
}
if ($Ok) { Write-Host "BLASTER TEST: PASS"; exit 0 } else { Write-Host "BLASTER TEST: FAILED"; exit 1 }
