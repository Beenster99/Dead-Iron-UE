# The part carry check (Docs/Workshop.md "Carrying"): the game (packaged, or the editor as a game) on the
# Yard with -DIPartCarryTest. A Ranger's rear wing is laid loose on the floor; one left mouse click picks it
# up and it must stay in hand, the orange square shows and the mouse wheel moves it further, and a second
# left mouse click puts it down where the square was. Each step logs "DI TEST PASS/FAILED partcarry:...";
# exit code 0 only if it passed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\part_carry_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\part_carry_test.ps1 -Game "G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-x\Windows\DeadIronUE-x.exe"
#
# Leave the window alone while it runs (under a minute).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[string]$Map = "Yard",
	[int]$TimeoutMin = 4
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIronUE-x.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$Log = Join-Path $Logs "part_carry_test.log"
Remove-Item -ErrorAction SilentlyContinue $Log
$Args = $Pre + @("/Game/Maps/$Map", "-DIPartCarryTest", "-ABSLOG=`"$Log`"", "-windowed", "-ResX=1280", "-ResY=720", "-log", "-nosplash", "-WinX=40", "-WinY=40")
Write-Host "Part carry check on $Map"
$Proc = Start-Process -FilePath $Exe -ArgumentList $Args -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
if (-not $Proc.HasExited) { Write-Warning "Killing $($Proc.Id) after $TimeoutMin min"; Stop-Process -Id $Proc.Id -Force }
if (-not (Test-Path $Log)) { Write-Host "NO LOG ($Log)"; Write-Host "PART CARRY TEST: FAILED"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|\[DeadIron\] part carry|partcarry" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
$Ok = ($Lines | Where-Object { $_ -match "DI TEST PASS partcarry$" }) -and -not ($Lines | Where-Object { $_ -match "DI TEST FAILED" })
if ($Ok) { Write-Host "PART CARRY TEST: PASS"; exit 0 } else { Write-Host "PART CARRY TEST: FAILED"; exit 1 }
