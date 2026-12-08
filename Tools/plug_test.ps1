# The plug check (Docs/SparkPlugs.md): the game (packaged, or the editor as a game) on the
# Yard with -DIPlugTest. A Scout and a Ranger are ordered to the bay: the Scout's four spark plugs and the
# Ranger's six glow plugs are drawn; a fouled plug is screwed out and lifted off carrying its fault; a new one
# goes in her empty hole on one left mouse click and is screwed down; a burnt-out glow plug is swapped for
# another kind's new one. Each step logs "DI TEST PASS/FAILED plugs:...";
# exit code 0 only if it passed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\plug_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\plug_test.ps1 -Game "G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-x\Windows\DeadIronUE-x.exe"
#
# Leave the window alone while it runs (about a minute).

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
$Log = Join-Path $Logs "plug_test.log"
Remove-Item -ErrorAction SilentlyContinue $Log
$Args = $Pre + @("/Game/Maps/$Map", "-DIPlugTest", "-ABSLOG=`"$Log`"", "-windowed", "-ResX=1280", "-ResY=720", "-log", "-nosplash", "-WinX=40", "-WinY=40")
Write-Host "Plug check on $Map"
$Proc = Start-Process -FilePath $Exe -ArgumentList $Args -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
if (-not $Proc.HasExited) { Write-Warning "Killing $($Proc.Id) after $TimeoutMin min"; Stop-Process -Id $Proc.Id -Force }
if (-not (Test-Path $Log)) { Write-Host "NO LOG ($Log)"; Write-Host "PLUG TEST: FAILED"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|\[DeadIron\] plug check|plugs:" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
$Ok = ($Lines | Where-Object { $_ -match "DI TEST PASS plugs$" }) -and -not ($Lines | Where-Object { $_ -match "DI TEST FAILED" })
if ($Ok) { Write-Host "PLUG TEST: PASS"; exit 0 } else { Write-Host "PLUG TEST: FAILED"; exit 1 }
