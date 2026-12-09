# The Make a Map page while a map bakes (UI/DIMenus "bakestart/bakefeed/bakecheck", Docs/MapBaker.md "Baking"),
# hands off, in the packaged game or the editor: a bake with no Python (bake.py's own lines fed in), checked
# where it was drawn three times as it moves on. Every bar and its words apart and inside the panel, every row
# apart, the rows never remade while it bakes, and the bars further on each time. 0.9.0 remade every row four
# times a second: the screen flickered and drew the rows on top of each other.
# Logs "title: bake screen: ..." lines and "DI TEST PASS/FAILED title". Exit code 0 only if it passed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\bake_screen_test.ps1 -Game "G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.9.1\Windows\DeadIronUE-0.9.1.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\bake_screen_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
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
$Log = Join-Path $Logs "bake_screen.log"
Remove-Item -ErrorAction SilentlyContinue $Log
$Steps = @("makemap", "bakestart", "wait:1", "bakecheck", "bakefeed", "wait:1", "bakecheck", "bakefeed", "wait:1", "bakecheck",
	"bakedone", "wait:1", "expect:page=MAKE_A_MAP", "quit") -join ","
$Args = $Pre + @("/Game/Maps/Estate", "-DITitleTest=$Steps", "-ABSLOG=`"$Log`"", "-windowed", "-ResX=1280", "-ResY=720", "-log", "-nosplash", "-WinX=40", "-WinY=40")
Write-Host "Bake screen check: $Steps"
$Proc = Start-Process -FilePath $Exe -ArgumentList $Args -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 2 }
if (-not $Proc.HasExited) { Write-Warning "Killing $($Proc.Id) after $TimeoutMin min"; Stop-Process -Id $Proc.Id -Force }
if (-not (Test-Path $Log)) { Write-Host "BAKE SCREEN TEST: FAILED (no log at $Log)"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|title: (bake screen|expect|step|page)" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
$Checked = @($Lines | Where-Object { $_ -match "title: bake screen: .*laid out cleanly, ok" }).Count
if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { Write-Host "BAKE SCREEN TEST: FAILED"; exit 1 }
if (-not ($Lines | Where-Object { $_ -match "DI TEST PASS title" })) { Write-Host "BAKE SCREEN TEST: FAILED (no DI TEST PASS title)"; exit 1 }
if ($Checked -lt 3) { Write-Host "BAKE SCREEN TEST: FAILED (checked clean $Checked times of 3)"; exit 1 }
Write-Host "BAKE SCREEN TEST: PASS"
exit 0
