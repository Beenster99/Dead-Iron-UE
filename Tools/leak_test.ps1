# The leaks' hands-off check (Docs/Leaks.md "Tests"; Source/DeadIron/Leak/DILeakSubsystem.h): in the
# estate (or -Map), alone, a Ranger stood in front of the player with a weeping sump plug and a leaking
# radiator, a cup of diesel and of water spilt by her; after 25 s the drops, the puddles (under her engine,
# her nose and her fuel filter), how every fluid is drawn (never the checker) and the frame time are checked.
# Exit 0 only if "DI TEST PASS leak" and nothing failed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\leak_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\leak_test.ps1 -Game <packaged exe>
#
# Leave the window alone while it runs (under a minute).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[string]$Map = "Estate",
	[int]$ResX = 2560,
	[int]$ResY = 1440,
	[int]$TimeoutMin = 5,
	[switch]$OffScreen       # drawn off screen (no window, no console): -ABSLOG still writes the log
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Root = Split-Path $Project -Parent
$Logs = Join-Path $Root "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$Log = Join-Path $Logs "leak_test.log"
Remove-Item -ErrorAction SilentlyContinue $Log

$RunArgs = $Pre + @("/Game/Maps/$Map", "-DILeakTest", "-DIWeather=dry", "-DIClock=11", "-ABSLOG=`"$Log`"", "-windowed", "-ResX=$ResX", "-ResY=$ResY", "-log", "-nosplash", "-unattended")
# (-log opens a console window that -RenderOffScreen does not hide: off screen, -ABSLOG writes the log without it.)
if ($OffScreen) { $RunArgs = @($RunArgs | Where-Object { $_ -ne "-log" -and $_ -ne "-windowed" }) + "-RenderOffScreen" }
Write-Host "The $Map : a Ranger dripping oil and coolant (leave the window alone)"
$P = Start-Process -FilePath $Exe -ArgumentList $RunArgs -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $P.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
if (-not $P.HasExited) { Write-Warning "Killing it after $TimeoutMin min"; Stop-Process -Id $P.Id -Force }

if (-not (Test-Path $Log)) { Write-Host "LEAK TEST: NO LOG ($Log)"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|leak test:|DI LEAK|\[DeadIron\] leaks" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
$Ok = ($Lines | Where-Object { $_ -match "DI TEST PASS leak$" }) -and -not ($Lines | Where-Object { $_ -match "DI TEST FAILED" })
if ($Ok) { Write-Host "LEAK TEST: PASS"; exit 0 } else { Write-Host "LEAK TEST: FAILED"; exit 1 }
