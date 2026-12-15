# The loading check (UI/DILoadingScreen.h, Docs/Loading.md): the packaged game started as a player starts it,
# the splash waited for over the title, Start Solo, the splash waited for again, then the first minute of
# play timed frame by frame with a slow look round the yard. Logs "DI TEST load: ..." lines (how long each
# splash took, the minute's average and 1% low fps, hitches) and "DI TEST PASS load" or "DI TEST FAILED
# load: <why>". Passes on 60 fps average, a 1% low of 50 fps or better and no more than 3 frames over 50 ms.
#
#   powershell -ExecutionPolicy Bypass -File Tools\load_test.ps1 -Game "G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.6.1\Windows\DeadIronUE-0.6.1.exe"
#   ... -LogPSO    also records the pipeline states the game met that precaching missed (for the bundled cache)
#
# Leave the window alone while it runs (two to four minutes). Exit code 0 on a pass.

param(
	[Parameter(Mandatory = $true)][string]$Game,
	[int]$ResX = 1920,
	[int]$ResY = 1080,
	[switch]$LogPSO,
	[int]$TimeoutMin = 8
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if (-not (Test-Path $Game)) { Write-Host "LOAD TEST: FAILED (nothing at $Game)"; exit 2 }
$Win = Split-Path $Game -Parent
$Log = Join-Path $Win "DeadIron\Saved\Logs\load_test.log"
New-Item -ItemType Directory -Force -Path (Split-Path $Log -Parent) | Out-Null
Remove-Item -ErrorAction SilentlyContinue $Log
# Windowed at the player's size; no -nosplash: the splash is what's being checked.
$Args = @("-DILoadTest", "-windowed", "-ResX=$ResX", "-ResY=$ResY", "-log", "-ABSLOG=`"$Log`"")
if ($LogPSO) { $Args += "-logPSO" }
# Timed alone: wait for any earlier check's game of this package (e.g. coop's guest) to close first.
DIWaitPackageGamesClosed $Win
Write-Host "Loading check: $Game $($Args -join ' ')"
$Proc = Start-Process -FilePath $Game -ArgumentList $Args -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
if (-not $Proc.HasExited) { Write-Warning "Stopping $($Proc.Id) (failed or timed out after $TimeoutMin min)" }
# (Only this check's launcher and the game under it: never every DeadIron* process, which would close
# other copies' games and the person's own.)
DIStopTree @($Proc.Id) $Win
if (-not (Test-Path $Log)) { Write-Host "LOAD TEST: FAILED (no log at $Log)"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|Loading: " | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { Write-Host "LOAD TEST: FAILED"; exit 1 }
if (-not ($Lines | Where-Object { $_ -match "DI TEST PASS load" })) { Write-Host "LOAD TEST: FAILED (no DI TEST PASS load: it never finished)"; exit 1 }
Write-Host "LOAD TEST: PASS"
exit 0
