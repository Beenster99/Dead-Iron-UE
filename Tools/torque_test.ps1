# The torque wrench check (Docs/Workshop.md "Torque"): the game (packaged, or the editor as a game) on the
# Estate with -DITorqueTest. Key 2 puts the torque wrench in hand (its model, its LCD drawn at 50 Nm); the
# mouse wheel sets it up and down; a Ranger is ordered to the bay and one of her bolts taken out; the right
# mouse held does it up to half its torque (the reading climbs, the LEDs light, it beeps, the bolt is in but
# slack), then the wrench set to its torque pulls it up (it beeps, no longer slack). Then one of her wheel
# nuts (named over its ring), every nut of that wheel out, her corner jacked clear, the wheel lifted off with
# left mouse (the wrench still in hand) and put back on with left mouse. Each step logs
# "DI TEST PASS/FAILED torque:..."; exit code 0 only if it passed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\torque_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\torque_test.ps1 -Game "G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-x\Windows\DeadIronUE-x.exe"
#
# Leave the window alone while it runs (about two minutes). Tools/release/package.ps1 runs it on every package.

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[string]$Map = "Estate",
	[int]$TimeoutMin = 5
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIronUE-x.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$Log = Join-Path $Logs "torque_test.log"
Remove-Item -ErrorAction SilentlyContinue $Log
$Args = $Pre + @("/Game/Maps/$Map", "-DITorqueTest", "-DIFault=healthy", "-ABSLOG=`"$Log`"", "-windowed", "-ResX=1280", "-ResY=720", "-log", "-nosplash", "-WinX=40", "-WinY=40")
Write-Host "Torque wrench check on $Map"
$Proc = Start-Process -FilePath $Exe -ArgumentList $Args -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
if (-not $Proc.HasExited) { Write-Warning "Killing $($Proc.Id) after $TimeoutMin min"; Stop-Process -Id $Proc.Id -Force }
if (-not (Test-Path $Log)) { Write-Host "NO LOG ($Log)"; Write-Host "TORQUE TEST: FAILED"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|\[DeadIron\] torque" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
$Ok = ($Lines | Where-Object { $_ -match "DI TEST PASS torque$" }) -and -not ($Lines | Where-Object { $_ -match "DI TEST FAILED" })
if ($Ok) { Write-Host "TORQUE TEST: PASS"; exit 0 } else { Write-Host "TORQUE TEST: FAILED"; exit 1 }
