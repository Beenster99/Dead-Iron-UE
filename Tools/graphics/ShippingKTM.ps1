param([ValidateSet('Off','Full','SkipShadow','SkipDraw')][string]$CoverAudit='Off', [switch]$Casters, [switch]$Memory, [switch]$NoPolling, [switch]$NightPackage, [switch]$RenderTrial, [switch]$ShadowTrial, [switch]$VSM, [switch]$VisibilityTrial, [switch]$Insights, [switch]$PeakGPU, [switch]$Shots, [switch]$Slow, [switch]$Terrain, [switch]$Peaks, [ValidateSet('Default','Visibility','Enhanced','Overlap','Combined','Hardware','Compute','Patches','Clear','Buffer','HZB','Dynamic','Control','Water','WaterDynamic','FullPages','Masked','LegacySun','LegacyFull','StaticCull','Cards','SortTiles','CombinedGPU','SceneBuffers','NaniteBuffers','Pool1G','Pool2G','Primitive','PoolPrimitive','Batch','Translate','VertexRaster','BatchVertex','NearBins','UnsortedMask','SerialRaster','SerialReflections','Heap64')][string]$Experiment='Default')
$ErrorActionPreference='Stop'
Set-Location (Join-Path $PSScriptRoot '../..')
if((git branch --show-current) -ne 'codex/graphics-integration'){throw 'Use the graphics integration worktree'}
if($NightPackage){$RenderTrial=$true}
if($CoverAudit -ne 'Off' -and (!$Insights -or $Experiment -ne 'Default')){throw 'Use an isolated -Insights capture for cover attribution'}
if(Get-Process UnrealEditor*,DeadIron* -ErrorAction SilentlyContinue){throw 'Another game or editor is running'}
$busy=@(1..3|ForEach-Object {
    $sample=nvidia-smi --query-gpu=utilization.gpu --format=csv,noheader,nounits|Select-Object -First 1
    if($LASTEXITCODE -ne 0 -or "$sample" -notmatch '^\s*\d+\s*$'){throw 'Cannot verify GPU availability'}
    [int]$sample
    Start-Sleep -Seconds 1
})
$limit=if($CoverAudit -ne 'Off' -or $RenderTrial){10}else{20}
if(($busy|Measure-Object -Average).Average -gt $limit){throw "GPU busy before launch ($busy percent). Retry when idle."}
$root="$PWD/Saved/Phase2"
if(!$Peaks -and $Experiment -in 'Hardware','Compute','Patches','Clear'){throw 'New Nanite experiments require -Peaks for runtime verification'}
if($VisibilityTrial -and ($Terrain -or $Peaks -or $Insights -or $PeakGPU -or $VSM)){throw 'Select only the visibility package'}
if(!$VisibilityTrial -and $Experiment -in 'Buffer','HZB','Dynamic','Control','Water','WaterDynamic'){throw 'Use -VisibilityTrial to check applied occlusion settings'}
if($Terrain -and $Peaks){throw 'Select only one package'}
$memoryExperiment=$Experiment -in 'Pool1G','Pool2G','Primitive','PoolPrimitive'
if($memoryExperiment -and !($RenderTrial -or $Insights -or $Memory)){throw 'Select RenderTrial, Memory or Insights'}
$renderFullPages=$RenderTrial -and $Experiment -eq 'LegacyFull'
$renderExperiment=$memoryExperiment -or $renderFullPages -or $Experiment -in 'Batch','Translate','VertexRaster','BatchVertex','NearBins','UnsortedMask','SerialRaster','SerialReflections','Heap64','StaticCull','Cards','SortTiles','CombinedGPU','SceneBuffers','NaniteBuffers'
if($NoPolling -and !$RenderTrial){throw 'NoPolling requires -RenderTrial'}
if($renderExperiment -and !$RenderTrial -and !$memoryExperiment){throw 'Use -RenderTrial for rendering experiments'}
if($RenderTrial -and ($ShadowTrial -or $VisibilityTrial -or $Peaks -or $Terrain -or $VSM -or $Insights -or $PeakGPU -or (!$renderExperiment -and $Experiment -ne 'Default'))){throw 'Select only the Render package'}
$shadowExperiment=$Experiment -in 'FullPages','Masked','LegacySun','LegacyFull'
if($shadowExperiment -and !($ShadowTrial -or $VSM -or $renderFullPages)){throw 'Use -ShadowTrial or -VSM for shadow comparisons'}
if($ShadowTrial -and ($Terrain -or $Peaks -or $VisibilityTrial -or $Insights -or $PeakGPU -or $VSM)){throw 'Select only the shadow trial package'}
if($Memory -and ($VisibilityTrial -or $ShadowTrial -or $RenderTrial -or $Insights -or $PeakGPU -or $VSM)){throw 'Run the memory diagnostic separately'}
$dev=$Insights -or $PeakGPU -or $VSM -or $Memory
if($dev -and ($Terrain -or $Peaks -or $Shots -or ($Slow -and !$Insights) -or ($Experiment -ne 'Default' -and !$memoryExperiment -and !($VSM -and $shadowExperiment)) -or ($Insights -and $PeakGPU) -or ($VSM -and ($Insights -or $PeakGPU)))){throw 'Run trace and GPU capture separately on the diagnostic package'}
$package=if($NightPackage){"$root/Night/Stage"}elseif($RenderTrial){"$root/Render/Stage"}elseif($ShadowTrial){"$root/Shadows/Stage"}elseif($VisibilityTrial){"$root/Visibility/Stage"}elseif($dev){"$root/Insights/Stage"}elseif($Peaks){"$root/Peaks/Stage"}elseif($Terrain){"$root/Terrain/Stage"}else{"$root/Stage"}
$exe="$package/Windows/DeadIron/Binaries/Win64/DeadIron-Win64-Shipping.exe"
if($dev){$exe="$package/Windows/DeadIron/Binaries/Win64/DeadIron.exe"}
if(!(Test-Path -LiteralPath $exe)){throw "Missing $exe"}
$label=if($Memory){'Memory'}elseif($VSM){'VSM'}elseif($Insights){'Trace'}elseif($PeakGPU){'GPU'}elseif($Slow){"SlowRide"}elseif($Shots){'Diagnostic'}else{'Shipping'}
$dest=Join-Path $root ($label+'_'+(Get-Date -Format yyyyMMdd_HHmmss))
New-Item -ItemType Directory -Path $dest|Out-Null
Write-Output $dest
$busy|Set-Content "$dest/preflight.txt"
$index="$package/Windows/DeadIron/Content/Paks/DeadIron-Windows.utoc"
@("Package=$package","IndexSHA256=$((Get-FileHash -LiteralPath $index).Hash)","ExeSHA256=$((Get-FileHash -LiteralPath $exe).Hash)")|Set-Content "$dest/package.txt" -Encoding ascii
$overrides=switch($Experiment){
    'SerialRaster' { 'r.Nanite.AsyncRasterization=0' }
    'SerialReflections' { 'r.Lumen.Reflections.AsyncCompute=0' }
    'Heap64' { 'd3d12.ReservedResourceHeapSizeMB=64' }
    'Pool2G' { 'r.Streaming.PoolSize=2048' }
    'Primitive' { 'r.Streaming.PoolSize=1000'; 'r.GPUScene.UseReservedResources=0' }
    'PoolPrimitive' { 'r.Streaming.PoolSize=2048'; 'r.GPUScene.UseReservedResources=0' }
    'Batch' { 'r.RHICmd.ParallelTranslate.BatchSubmissions=1' }
    'Translate' { 'r.RHICmd.ParallelTranslate.MaxCommandsPerTranslate=1024' }
    'NearBins' { 'r.Nanite.DepthBucketsMinZ=100'; 'r.Nanite.DepthBucketsMaxZ=25000' }
    'UnsortedMask' { 'r.Nanite.DepthBucketPixelProgrammable=0' }
    'BatchVertex' { 'r.RHICmd.ParallelTranslate.BatchSubmissions=1'; 'r.Nanite.MeshShaderRasterization=0' }
    'VertexRaster' { 'r.Nanite.MeshShaderRasterization=0' }
    'Pool1G' { 'r.Streaming.PoolSize=1000' }
    'SceneBuffers' { 'r.GPUScene.InstanceDataTileSizeLog2=-1'; 'r.GPUScene.UseReservedResources=0' }
    'NaniteBuffers' { 'r.Nanite.Streaming.ReservedResources=0' }
    'StaticCull' { 'r.Nanite.StaticGeometryInstanceCull=1' }
    'Cards' { 'r.LumenScene.SurfaceCache.Nanite.AsyncRasterization=1' }
    'SortTiles' { 'r.Lumen.RadianceCache.SortTraceTiles=1' }
    'CombinedGPU' { 'r.Nanite.StaticGeometryInstanceCull=1'; 'r.LumenScene.SurfaceCache.Nanite.AsyncRasterization=1'; 'r.Lumen.RadianceCache.SortTraceTiles=1' }
    'FullPages' { 'r.Shadow.Virtual.UseReceiverMaskDirectional=0' }
    'Masked' { 'r.Shadow.Virtual.UseReceiverMaskDirectional=1' }
    'LegacySun' { 'di.SunRayStep=0' }
    'LegacyFull' { 'di.SunRayStep=0'; 'r.Shadow.Virtual.UseReceiverMaskDirectional=0' }
    'Control' { 'r.Water.WaterInfo.RenderMethod=2' }
    'Water' { 'r.Water.WaterInfo.RenderMethod=1' }
    'WaterDynamic' { 'r.Water.WaterInfo.RenderMethod=1'; 'r.Shadow.Virtual.DynamicHZB=1' }
    'Dynamic' { 'r.Water.WaterInfo.RenderMethod=2'; 'r.Shadow.Virtual.DynamicHZB=1' }
    'Buffer' { 'r.Water.WaterInfo.RenderMethod=2'; 'r.NumBufferedOcclusionQueries=2' }
    'HZB' { 'r.Water.WaterInfo.RenderMethod=2'; 'r.HZBOcclusion=1' }
    'Hardware' { 'r.Nanite.MinPixelsPerEdgeHW=12' }
    'Compute' { 'r.Nanite.MinPixelsPerEdgeHW=64' }
    'Patches' { 'r.Nanite.MaxPatchesPerGroup=4' }
    'Clear' { 'r.Nanite.FastVisBufferClear=2' }
    'Visibility' { 'r.Nanite.MaterialVisibility=1' }
    'Enhanced' { 'r.D3D12.PreferredBarrierImplementation=2' }
    'Combined' { 'r.D3D12.PreferredBarrierImplementation=2'; 'r.Nanite.AsyncRasterization.ShadowDepths=0' }
    'Overlap' { 'r.Nanite.AsyncRasterization.ShadowDepths=0' }
}
# Keep the ray-angle experiment isolated from ordinary game launches.
if(($ShadowTrial -or $VSM) -and $Experiment -notin 'LegacySun','LegacyFull'){
    $overrides=@('di.SunRayStep=1') + @($overrides | Where-Object {$_})
}
if($overrides){
    $overrides | Set-Content "$dest/experiment.txt" -Encoding ascii
    $config="$dest/Saved/Config/Windows"
    New-Item -ItemType Directory -Path $config -Force|Out-Null
    @('[SystemSettings]') + @($overrides) | Set-Content "$config/Engine.ini" -Encoding ascii
}
$a=@('/Game/Maps/Estate','-d3d12','-sm6','-DIKTMProfile','-DIKTM4K','-DIBikeTest=ktm_1390sa','-DISettings','-DIQuality=3',
    '-DIResX=3840','-DIResY=2160','-ResX=3840','-ResY=2160','-DIWindowMode=2','-ForceRes','-RenderOffScreen',
    '-DIWeather=dry','-DIClock=11','-DIWeatherSeed=1','-DIConditionSeed=1977','-unattended','-nosplash','-DINoUpnp',
    ('"-UserDir='+$dest+'"'))
if($dev){$a+=@("-ABSLOG=$dest/run.log",'-EnablePlugins=DLSS,StreamlineCore,StreamlineDLSSG,StreamlineReflex')}
if($Insights){
    if($Slow){ "Slow" | Set-Content "$dest/pace.txt" -Encoding ascii }
    $a+=@('-DIKTMTrace',"-tracefile=$dest/ride.utrace",'-trace=cpu,frame,gpu,bookmark,rendercommands,rhicommands')
}
if($CoverAudit -ne 'Off'){
    $CoverAudit|Set-Content "$dest/cover_mode.txt" -Encoding ascii
    $a+='-DICoverAudit'
    if($CoverAudit -ne 'Full'){$a+="-DICover$CoverAudit"}
}
if($PeakGPU){
    $a+=@('-DIKTMPeakGPU','"-ExecCmds=r.ProfileGPU.ShowUI 0,r.ProfileGPU.ThresholdPercent 0.2,r.ProfileGPU.TableFormatting 0,r.ProfileGPU.Sort 1"')
}
if($Memory){$a+='-DIKTMMemory'}
if($Casters){
    if(!$VSM){throw 'Use -Casters with -VSM'}
    $a+='-DIKTMCasters'
}
if($VSM){$a+='-DIKTMVSM'}
if($Slow){$a+="-DIKTMSlow"}
if($Shots){$a+='-DIKTMShots'}
$p=Start-Process -FilePath $exe -WorkingDirectory (Split-Path $exe) -ArgumentList $a -WindowStyle Hidden -PassThru
# Validate DLLs once during loading, then leave the measured ride alone.
if($NoPolling){
    'No periodic GPU queries'|Set-Content "$dest/no_polling.txt"
    if(!$p.WaitForExit(17000)){
        $p.Refresh()
        (Get-Process -Id $p.Id).Modules.ModuleName|Where-Object {$_ -match 'nvngx|DLSS|D3D12|sl\.'}|Set-Content "$dest/modules.txt"
        $p.WaitForExit()
    }
}
$checked=$false
while(!$NoPolling -and !$p.WaitForExit(2000)){
    # Supplement whole-device utilisation with process-specific Windows 3D counters.
    # Keep only aggregate numbers. Windows reports activity across adapters.
    $gpu3d=Get-CimInstance -ClassName Win32_PerfFormattedData_GPUPerformanceCounters_GPUEngine -Filter "Name LIKE '%engtype_3D' AND UtilizationPercentage > 0" -ErrorAction SilentlyContinue
    if($gpu3d){
        $game=0; $others=0
        foreach($engine in $gpu3d){
            if($engine.Name.StartsWith("pid_$($p.Id)_")){$game+=[int]$engine.UtilizationPercentage}
            else{$others+=[int]$engine.UtilizationPercentage}
        }
        "$([int]((Get-Date)-$p.StartTime).TotalSeconds),$game,$others"|Add-Content "$dest/engines.csv"
    }
    nvidia-smi --query-gpu=timestamp,utilization.gpu,memory.used,power.draw --format=csv,noheader,nounits|Select-Object -First 1|Add-Content "$dest/gpu.csv"
    if(!$checked -and ((Get-Date)-$p.StartTime).TotalSeconds -gt 45){
        $p.Refresh()
        (Get-Process -Id $p.Id).Modules.ModuleName|Where-Object {$_ -match 'nvngx|DLSS|D3D12|sl\.'}|Set-Content "$dest/modules.txt"
        $checked=$true
    }
}
"$($p.ExitCode)" | Set-Content "$dest/exit.txt" -Encoding ascii
if($p.ExitCode -ne 0){throw "Game exited with $($p.ExitCode)"}
if(Test-Path "$dest/Saved/DarkPatches"){throw "DarkWatch ran during the ride. Exclude this sample."}
$settings=Get-Content "$dest/Saved/BikeSettings.txt"
$settings
foreach($setting in $overrides){
    if($setting -match '^(r\.Shadow\.Virtual\.UseReceiverMaskDirectional|r\.Nanite\.StaticGeometryInstanceCull|r\.GPUScene\.UseReservedResources|r\.RHICmd\.ParallelTranslate\.BatchSubmissions)=([01])$'){
        $setting=$Matches[1]+'='+([bool][int]$Matches[2]).ToString().ToLowerInvariant()
    }
    if($settings -notcontains $setting){throw "Experiment inactive: $setting"}
}
if($dev -or $VisibilityTrial -or $ShadowTrial -or $RenderTrial){
    if($Experiment -eq 'Default' -and $settings -notcontains 'r.Water.WaterInfo.RenderMethod=1'){throw 'Water method inactive'}
    $libraries=Get-Content "$dest/modules.txt"
    foreach($lib in 'nvngx_dlss.dll','nvngx_dlssd.dll'){
        if($libraries -notcontains $lib){throw "Missing $lib during DLSS Quality validation"}
    }
}
if($dev -and !(Select-String -Path "$dest/run.log" -Pattern 'Mounting Project plugin DLSS$')){throw 'DLSS plugin not mounted'}
if($PeakGPU -and @(Select-String 'LogRHI: Display:.*DLSS-RR' "$dest/run.log").Count -lt 5){throw 'DLSS RR passes missing'}
if($Memory -and @(Select-String 'KTM pool [0-9]+ ' "$dest/run.log").Count -ne 70){throw 'Incomplete streaming pool snapshots'}
if($VSM -and @(Get-ChildItem "$dest/Saved/Profiling/VSMStats*.csv").Count -ne 1){throw 'Missing VSM page counters'}
if($Insights -and (!(Test-Path "$dest/ride.utrace") -or (Get-Item "$dest/ride.utrace").Length -lt 1MB)){throw 'Missing Insights capture'}
if($PeakGPU -and @(Select-String 'LogRHI: Display:.*Nanite::VisBuffer' "$dest/run.log").Count -lt 5){throw 'Check GPU pass captures'}
$shipping=if($dev){'Shipping=0'}else{'Shipping=1'}
foreach($line in $shipping,'Passed=1','Viewport=3840x2160','ThirdPerson=1','Quality=3','UpscaleMode=1','r.Nanite.BinningTechnique=0','r.ScreenPercentage=66.7','r.ViewDistanceScale=2','r.DynamicRes.OperationMode=0','r.NGX.DLSS.Enable=1','r.NGX.DLSS.DenoiserMode=1','r.Lumen.HardwareRayTracing.LightingMode=2'){
    if($settings -notcontains $line){throw "Unverified setting $line"}
}
$last=Get-Content "$dest/Saved/BikeRide.csv" -Tail 1
$duration=if($Slow){82}else{70}
if([double]($last.Split(',')[0]) -lt $duration){throw 'Ride incomplete'}
Write-Output $last
