# The cab dials and driving panel check (Docs/Dash.md): the game (packaged, or the editor as a game) on the
# estate with -DIDashTest. A healthy Ranger is stood beside you; you get in: her five dials and three lamps on
# her dash, the centred panel saying N / HIGH / 2WD / OPEN / ON, then LOW / 4WD / LOCKED / OFF, the master on
# (faces lit, volts up), started (rev counter and oil up), and the panel from behind her. Pictures go to
# Saved\DashTest. Each step logs "DI TEST PASS/FAILED dash:..."; exit code 0 only if it passed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\dash\dash_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\dash\dash_test.ps1 -Game "G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-x\Windows\DeadIronUE-x.exe"
#
# Run Tools/dash/ue_build_dash.py first (the faces' material). Leave the window alone while it runs (about a minute).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) "DeadIron.uproject"),
	[string]$Map = "Estate",
	[int]$TimeoutMin = 5
)

. (Join-Path $PSScriptRoot "..\release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIronUE-x.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$Log = Join-Path $Logs "dash_test.log"
Remove-Item -ErrorAction SilentlyContinue $Log
$Args = $Pre + @("/Game/Maps/$Map", "-DIDashTest", "-ABSLOG=`"$Log`"", "-windowed", "-ResX=1280", "-ResY=720", "-log", "-nosplash", "-WinX=40", "-WinY=40")
Write-Host "Dash check on $Map"
$Proc = Start-Process -FilePath $Exe -ArgumentList $Args -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
if (-not $Proc.HasExited) { Write-Warning "Killing $($Proc.Id) after $TimeoutMin min"; Stop-Process -Id $Proc.Id -Force }
if (-not (Test-Path $Log)) { Write-Host "NO LOG ($Log)"; Write-Host "DASH TEST: FAILED"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|dash: " | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
$Ok = ($Lines | Where-Object { $_ -match "DI TEST PASS dash$" }) -and -not ($Lines | Where-Object { $_ -match "DI TEST FAILED" })
if ($Ok) { Write-Host "DASH TEST: PASS"; exit 0 } else { Write-Host "DASH TEST: FAILED"; exit 1 }
