# The diesel conversion check (Docs/DieselConversion.md): the game (packaged, or the editor as a game) on the
# Yard with -DIDieselTest. A Scout is ordered to the bay: the conversion's parts are drawn and off her; a glow
# plug won't go in beside her spark plug; the diesel engine and its parts go in (as a saved game puts them
# back); her tuning and the fixing become the diesel four's; she starts and runs, and the conversion contract's
# goal holds; a spark plug is refused by the diesel; her own petrol engine goes back. Each step logs
# "DI TEST PASS/FAILED diesel:..."; exit code 0 only if it passed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\diesel_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\diesel_test.ps1 -Game "G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-x\Windows\DeadIronUE-x.exe"
#
# Leave the window alone while it runs (about a minute).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[string]$Map = "Yard",
	[int]$TimeoutMin = 4,
	[switch]$OffScreen   # no window (-RenderOffScreen) and no log console, so it can run while someone else has the screen
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIronUE-x.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$Log = Join-Path $Logs "diesel_test.log"
Remove-Item -ErrorAction SilentlyContinue $Log
$Args = $Pre + @("/Game/Maps/$Map", "-DIDieselTest", "-ABSLOG=`"$Log`"") + $(if ($OffScreen) { @("-RenderOffScreen", "-unattended", "-nosplash") } else { @("-windowed", "-ResX=1280", "-ResY=720", "-log", "-nosplash", "-WinX=40", "-WinY=40") })
Write-Host "Diesel conversion check on $Map"
$Proc = Start-Process -FilePath $Exe -ArgumentList $Args -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
if (-not $Proc.HasExited) { Write-Warning "Killing $($Proc.Id) after $TimeoutMin min"; Stop-Process -Id $Proc.Id -Force }
if (-not (Test-Path $Log)) { Write-Host "NO LOG ($Log)"; Write-Host "DIESEL TEST: FAILED"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|\[DeadIron\] diesel conversion check|diesel:" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
$Ok = ($Lines | Where-Object { $_ -match "DI TEST PASS diesel$" }) -and -not ($Lines | Where-Object { $_ -match "DI TEST FAILED" })
if ($Ok) { Write-Host "DIESEL TEST: PASS"; exit 0 } else { Write-Host "DIESEL TEST: FAILED"; exit 1 }
