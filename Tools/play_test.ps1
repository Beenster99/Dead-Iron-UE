# The real-play release gate (Source/DeadIron/Game/DIPlayTest.h, Docs/Releases.md "The play check"): the packaged
# game at the player's own saved settings with the Epic preset at 4K, started from the title as a player starts
# it, then about three and a half minutes of play: on foot in the shed by day, a Ranger driven out across the
# estate, and the same drive at night with her lamps on. Every frame timed. Each part fails on a frame over
# 100 ms, a 1% low under 40 fps or repeating hitches. Prints the DI TEST lines; exit 0 only on "DI TEST PASS play".
#
#   powershell -ExecutionPolicy Bypass -File Tools\play_test.ps1 -Game "G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.20.2\Windows\DeadIronUE-0.20.2.exe"
#   ... -Quality 4 -ResX 2560 -ResY 1440     another preset or screen (nothing is saved over the player's settings)
#
# It takes the screen at 4K: leave the PC alone while it runs (four to eight minutes). Run it alone: it waits
# for any earlier check's game of this package to close first, as the loading check does.

param(
	[Parameter(Mandatory = $true)][string]$Game,
	[int]$Quality = 3,
	[int]$ResX = 3840,
	[int]$ResY = 2160,
	[int]$TimeoutMin = 16
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if (-not (Test-Path $Game)) { Write-Host "PLAY TEST: FAILED (nothing at $Game)"; exit 2 }
$Win = Split-Path $Game -Parent
$Log = Join-Path $Win "DeadIron\Saved\Logs\play_test.log"
New-Item -ItemType Directory -Force -Path (Split-Path $Log -Parent) | Out-Null
Remove-Item -ErrorAction SilentlyContinue $Log
# -DISettings: the player's own settings (DLSS, frame cap, window), with the preset and screen given here.
# -DILoadTest takes the title through Start Solo; -DIPlayTest then plays and judges (no minute of its own).
$Args = @("-DILoadTest", "-DIPlayTest", "-DISettings", "-DIQuality=$Quality", "-DIResX=$ResX", "-DIResY=$ResY", "-log", "-ABSLOG=`"$Log`"")
DIWaitPackageGamesClosed $Win
Write-Host "Play check: $Game $($Args -join ' ')"
$Proc = Start-Process -FilePath $Game -ArgumentList $Args -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
# (No fail-fast: one part failing still lets the others be timed, so one run shows everything.)
while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline) { Start-Sleep -Seconds 3 }
if (-not $Proc.HasExited) { Write-Warning "Stopping $($Proc.Id) (timed out after $TimeoutMin min)" }
DIStopTree @($Proc.Id) $Win
if (-not (Test-Path $Log)) { Write-Host "PLAY TEST: FAILED (no log at $Log)"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|settings: applying" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { Write-Host "PLAY TEST: FAILED"; exit 1 }
if (-not ($Lines | Where-Object { $_ -match "DI TEST PASS play$" })) { Write-Host "PLAY TEST: FAILED (no DI TEST PASS play: it never finished)"; exit 1 }
Write-Host "PLAY TEST: PASS"
exit 0
