# The frame-rate sweep (Docs/Performance.md; Source/DeadIron/Game/DIPlayTest.h -DIPlaySweep, Game/DIPerfProbe.h): the play
# check at the player's own settings with Epic at 4K, plus, with the Ranger parked on the estate track and the view from
# her seat held still, a census of the world, one change at a time from Data/Perf/sweep.txt timed against the
# unchanged picture, and each truck kind stood out twice with its spawn timed. Then the play check's shed, drive, rain
# and night as usual, each thread's time logged. A CSV capture (-csvGpuStats) runs through the sweep and is split by
# try into each GPU pass's time (Tools/perf/csv_sweep.py). Prints the DI PERF and DI TEST lines and the split.
#
#   powershell -ExecutionPolicy Bypass -File Tools\perf_sweep.ps1 -Game "G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.20.2\Windows\DeadIronUE-0.20.2.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\perf_sweep.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" -Project G:\Dev\Dead-Iron-UE-B\DeadIron.uproject
#   ... -Trace     also an Insights trace (cpu, gpu, frame, bookmark, region, loadtime; named events) next to the log
#   ... -List <file>   another sweep list
#   ... -SpawnsOnly   only each truck kind stood out twice (no shed walk, tries or drive; about 5 minutes), best with -Trace
#
# Needs the GPU to itself (book GPU-EXCLUSIVE and SCREEN in slots.md): it takes the screen at 4K for about 12 minutes.
param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[int]$Quality = 3,
	[int]$ResX = 3840,
	[int]$ResY = 2160,
	[string]$List = "",
	[switch]$Trace,
	[switch]$SpawnsOnly,
	[switch]$OffScreen,
	[int]$TimeoutMin = 25,
	[string]$Python = ""
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Host "PERF SWEEP: FAILED (nothing at $Exe)"; exit 2 }
if ($Game -ne "") {
	$Win = Split-Path $Game -Parent
	$Saved = Join-Path $Win "DeadIron\Saved"
	$Pre = @()
} else {
	$Win = ""
	$Saved = Join-Path (Split-Path $Project -Parent) "Saved"
	$Pre = @("`"$Project`"", "-game", "-LiveCoding=0")
}
$Log = Join-Path $Saved "Logs\perf_sweep.log"
New-Item -ItemType Directory -Force -Path (Split-Path $Log -Parent) | Out-Null
Remove-Item -ErrorAction SilentlyContinue $Log
$Started = Get-Date
$RunArgs = $Pre + @("-DILoadTest", "-DIPlayTest", "-DIPlaySweep", "-DISettings", "-DIQuality=$Quality", "-DIResX=$ResX", "-DIResY=$ResY", "-csvGpuStats", "-log", "-ABSLOG=`"$Log`"")
if ($List -ne "") { $RunArgs += "-DIPerfList=`"$List`"" }
if ($SpawnsOnly) { $RunArgs += "-DIPerfSpawnsOnly" }
# (-OffScreen: no window, for game-thread scopes on a shared PC; frame and GPU times then mean little.)
if ($OffScreen) { $RunArgs += "-RenderOffScreen" }
if ($Trace) {
	$TraceFile = Join-Path $Saved "Logs\perf_sweep.utrace"
	Remove-Item -ErrorAction SilentlyContinue $TraceFile
	$RunArgs += @("-trace=cpu,gpu,frame,bookmark,region,log,loadtime", "-statnamedevents", "-tracefile=`"$TraceFile`"")
}
if ($Win -ne "") { DIWaitPackageGamesClosed $Win }
Write-Host "Frame-rate sweep: $Exe $($RunArgs -join ' ')"
$Proc = Start-Process -FilePath $Exe -ArgumentList $RunArgs -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline) { Start-Sleep -Seconds 3 }
if (-not $Proc.HasExited) { Write-Warning "Stopping $($Proc.Id) (timed out after $TimeoutMin min)" }
DIStopTree @($Proc.Id) $Win
if (-not (Test-Path $Log)) { Write-Host "PERF SWEEP: FAILED (no log at $Log)"; exit 1 }
Select-String -Path $Log -Pattern "DI PERF|DI TEST|settings: applying|stood a " | ForEach-Object { Write-Host "  $($_.Line)" }

# The CSV capture the sweep took (the newest since the start), split by try.
$Csv = Get-ChildItem -Path (Join-Path $Saved "Profiling\CSV"), (Join-Path $env:LOCALAPPDATA "UnrealEngine") -Recurse -Filter *.csv -ErrorAction SilentlyContinue |
	Where-Object { $_.LastWriteTime -ge $Started } | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if ($Python -eq "") {
	# (Si-Beast has no python on its PATH: Unreal's own does.)
	$Python = if (Get-Command python -ErrorAction SilentlyContinue) { "python" } else { "G:\Epic Games\UE_5.8\Engine\Binaries\ThirdParty\Python3\Win64\python.exe" }
}
if ($Csv -and -not $SpawnsOnly) {
	$Out = Join-Path $Saved "Logs\perf_sweep_passes.txt"
	& $Python -I (Join-Path $PSScriptRoot "perf\csv_sweep.py") $Csv.FullName --out $Out
	Write-Host "Passes by try: $Out (from $($Csv.FullName))"
	Get-Content $Out | ForEach-Object { Write-Host "  $_" }
} else { Write-Host "(no CSV capture found: was it a Shipping build?)" }
if ($Trace) { Write-Host "Insights trace: $TraceFile" }
Write-Host "PERF SWEEP: DONE (log $Log)"
exit 0
