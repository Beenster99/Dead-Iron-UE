# The bundled PSO cache (Docs/Loading.md): turns the pipeline states a packaged game recorded with -logPSO
# (Tools/load_test.ps1 -LogPSO) into Build\Windows\PipelineCaches\PSO_DeadIron_PCD3D_SM6.spc, which the next
# package cooks in. At start the game compiles them behind the loading splash, so whatever PSO precaching
# misses (global shaders, things spawned later) isn't compiled in play. Precaching still does most of it;
# this file only adds to it, and an out-of-date one is harmless (unknown states are skipped).
#
#   powershell -ExecutionPolicy Bypass -File Tools\release\pso_cache.ps1 -Game "<the packaged exe>"
#
# Needs the shader stable keys the cook writes ([DevOptions.Shaders] NeedsShaderStableKeys in
# Config/DefaultEngine.ini) under Saved\Cooked\Windows\DeadIron\Metadata\PipelineCaches. Ends with
# "PSO CACHE: <n> recordings, <size> KB" or "PSO CACHE: SKIPPED (<why>)"; never fails a release.
param(
	[Parameter(Mandatory = $true)][string]$Game,
	[string]$Engine = "G:\Epic Games\UE_5.8\Engine"
)
$ErrorActionPreference = "Continue"
$Repo = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$Project = Join-Path $Repo "DeadIron.uproject"
$Win = Split-Path $Game -Parent
$Recorded = @(Get-ChildItem -Path (Join-Path $Win "DeadIron\Saved\CollectedPSOs") -Filter "*.rec.upipelinecache" -ErrorAction SilentlyContinue)
$Keys = @(Get-ChildItem -Path (Join-Path $Repo "Saved\Cooked\Windows\DeadIron\Metadata\PipelineCaches") -Filter "*-PCD3D_SM6.shk" -ErrorAction SilentlyContinue)
# Only the SM6 keys: expanding against SM5 and SM6 keys mixed made a .spc that broke the cook (0.8.0, BuildCookRun exit 25).
if ($Recorded.Count -eq 0) { Write-Output "PSO CACHE: SKIPPED (no recordings in $Win\DeadIron\Saved\CollectedPSOs: run load_test.ps1 -LogPSO first)"; exit 0 }
if ($Keys.Count -eq 0) { Write-Output "PSO CACHE: SKIPPED (no shader stable keys (*-PCD3D_SM6.shk) from the cook)"; exit 0 }
$Dest = Join-Path $Repo "Build\Windows\PipelineCaches"
New-Item -ItemType Directory -Force -Path $Dest | Out-Null
# Keep every recording made so far, so the cache grows build by build.
$Store = Join-Path $Dest "Recorded"
New-Item -ItemType Directory -Force -Path $Store | Out-Null
$Recorded | ForEach-Object { Copy-Item $_.FullName (Join-Path $Store $_.Name) -Force }
$Spc = Join-Path $Dest "PSO_DeadIron_PCD3D_SM6.spc"
$Cmd = Join-Path $Engine "Binaries\Win64\UnrealEditor-Cmd.exe"
$Out = & $Cmd "$Project" -run=ShaderPipelineCacheTools expand (Join-Path $Store "*.rec.upipelinecache") ($Keys | ForEach-Object { $_.FullName }) "$Spc" -unattended -nullrhi 2>&1
$Out | Select-Object -Last 5 | ForEach-Object { Write-Output "pso: $_" }
if (-not (Test-Path $Spc)) { Write-Output "PSO CACHE: SKIPPED (the expand made no $Spc)"; exit 0 }
$Kb = [Math]::Round((Get-Item $Spc).Length / 1KB)
Write-Output "PSO CACHE: $(@(Get-ChildItem $Store).Count) recordings, $Kb KB at $Spc (cooked into the next package)"
exit 0
