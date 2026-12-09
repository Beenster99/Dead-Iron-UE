# The recce and carrying check, hands off, on one PC: one copy hosts the yard, a second joins it at
# 127.0.0.1. The host makes a Ranger a job of class 2; the guest reports her, sees its report stand once
# she is moved and get paid once she is put right; then picks up a door, puts it in her bed, takes it out
# and puts it in a box trailer (Source/DeadIron/Severity/DIRecceTest.h). Each copy logs "DI TEST PASS" /
# "DI TEST FAILED" lines and quits; this script prints them. Exit code 0 only if every step passed on both.
#
#   powershell -ExecutionPolicy Bypass -File Tools\recce_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\recce_test.ps1 -Game <packaged DeadIron.exe>

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[int]$TimeoutMin = 12
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIron.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$HostLog = Join-Path $Logs "recce_host.log"
$GuestLog = Join-Path $Logs "recce_guest.log"
Remove-Item -ErrorAction SilentlyContinue $HostLog, $GuestLog

$Common = @("-windowed", "-ResX=1280", "-ResY=720", '-ExecCmds="t.MaxFPS 60"', "-log", "-nosplash")

Write-Host "Host: the yard, listening on 7777"
$HostArgs = $Pre + @("/Game/Maps/Yard?listen?play?DIName=RecceHost", "-DIRecceTest=host", "-DISeed=3", "-ABSLOG=`"$HostLog`"", "-WinX=0", "-WinY=40") + $Common
$HostProc = Start-Process -FilePath $Exe -ArgumentList $HostArgs -PassThru
Start-Sleep -Seconds 40   # loaded and hosting before the guest knocks

Write-Host "Guest: joining 127.0.0.1"
$GuestArgs = $Pre + @("127.0.0.1?DIName=RecceGuest", "-DIRecceTest=guest", "-ABSLOG=`"$GuestLog`"", "-WinX=1290", "-WinY=40") + $Common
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
$HostExpect = @("recce:joined", "recce:classes", "recce:report", "recce:locked", "recce:paid", "recce:in-bed", "recce:out-of-bed", "recce:in-trailer", "recce:done")
$GuestExpect = @("recce:guest-sees-report", "recce:guest-locked", "recce:guest-paid", "recce:guest-sees-it-in-her-bed", "recce:guest-sees-it-in-the-trailer", "recce:guest-done")
Check "Host" $HostLog $HostExpect
Check "Guest" $GuestLog $GuestExpect
if ($Ok) { Write-Host "RECCE TEST: PASS"; exit 0 } else { Write-Host "RECCE TEST: FAILED"; exit 1 }
