# The lifting bag, hands off, on one PC (Source/DeadIron/Recovery/DILiftBagTest.h, Docs/Recovery.md "The lifting bag"):
# a Scout laid on its side on the shed's truck bay; Backspace does nothing; the bag from the backpack laid by a left
# click; the foot pump trodden on it until the Scout stands; its hose put on the Scout's exhaust and taken off; the bag
# let down and rolled up. Exit code 0 only if every step passed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\liftbag_test.ps1 -Game <packaged DeadIron.exe>
#   powershell -ExecutionPolicy Bypass -File Tools\liftbag_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#
# Leave the window alone while it runs (about four minutes).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[string]$Map = "/Game/Maps/Estate",
	[int]$TimeoutMin = 8
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIron.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$Log = Join-Path $Logs "liftbag.log"
Remove-Item -ErrorAction SilentlyContinue $Log

$Args = $Pre + @("$Map`?play", "-DILiftBagTest", "-ABSLOG=`"$Log`"", "-windowed", "-unattended", "-ResX=1280", "-ResY=720", '-ExecCmds="t.MaxFPS 60"', "-log", "-nosplash")
$Proc = Start-Process -FilePath $Exe -ArgumentList $Args -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
if (-not $Proc.HasExited) { Write-Warning "Killing $($Proc.Id) after $TimeoutMin min"; Stop-Process -Id $Proc.Id -Force }

$Ok = $true
if (-not (Test-Path $Log)) { Write-Host "NO LOG ($Log)"; Write-Host "LIFTBAG TEST: FAILED"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
foreach ($E in @("liftbag:setup", "liftbag:nokey", "liftbag:lay", "liftbag:pump", "liftbag:hoseon", "liftbag:hoseoff", "liftbag:rollup"))
{
	if (-not ($Lines | Where-Object { $_ -match ("DI TEST PASS " + [regex]::Escape($E)) })) { Write-Host "  MISSING PASS: $E"; $Ok = $false }
}
if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { $Ok = $false }
if ($Ok) { Write-Host "LIFTBAG TEST: PASS"; exit 0 } else { Write-Host "LIFTBAG TEST: FAILED"; exit 1 }
