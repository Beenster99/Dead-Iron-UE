param([ValidateSet('Quality','Balanced','Performance')][string]$Mode='Quality', [switch]$ProfileGPU, [switch]$Shots)
$ErrorActionPreference='Stop'
Set-Location (Join-Path $PSScriptRoot '../..')
if((git branch --show-current) -ne 'codex/graphics-integration'){throw 'Use the graphics integration worktree'}
if((Test-Path Saved/BikeRide.csv) -or (Get-Process UnrealEditor*,DeadIron* -ErrorAction SilentlyContinue)){throw 'Output or GPU in use'}
$scale=@{Quality=1;Balanced=2;Performance=3}[$Mode]
$phase="KTM_"+$Mode+"_"+(Get-Date -Format yyyyMMdd_HHmmss)
if($ProfileGPU -or $Shots){$phase+='_Diagnostic'}
$dest="$PWD/Saved/$phase"
if(Test-Path $dest){throw 'Existing results'}
New-Item -ItemType Directory $dest|Out-Null
$a=@("$PWD/DeadIron.uproject",'/Game/Maps/Estate','-game','-DIKTMProfile','-DIBikeTest=ktm_1390sa','-DISettings','-DIQuality=3','-DIResX=3840','-DIResY=2160','-ResX=3840','-ResY=2160','-DIWindowMode=2','-ForceRes','-RenderOffScreen','-LiveCoding=0','-DIWeather=dry','-DIClock=11','-DIWeatherSeed=1','-DIConditionSeed=1977','-unattended','-nosplash','-DINoUpnp',"-ini:GameUserSettings:[DeadIron.Settings]:DrivingView=1,[DeadIron.Settings]:UpscaleMode=$scale","-ABSLOG=$dest/run.log",'"-ExecCmds=r.RayTracing.ResidentGeometryMemoryPoolSizeInMB 2048,r.ViewDistanceScale,r.Tonemapper.Sharpen,Log LogDIFoliageCover Verbose"')
if($ProfileGPU){
    $a[-1]=$a[-1].TrimEnd('"')+',r.ProfileGPU.ShowUI 0,r.ProfileGPU.ThresholdPercent 0.35,r.ProfileGPU.TableFormatting 0,r.ProfileGPU.Sort 1"'
    $a+='-DIKTMGPU'
}
if($Shots){
    if(Get-ChildItem Saved/KTM_??.png -ErrorAction SilentlyContinue){throw 'Archive previous KTM images before capturing'}
    $a+='-DIKTMShots'
}
$p=Start-Process -FilePath 'G:/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe' -ArgumentList $a -WindowStyle Hidden -PassThru
while(!$p.WaitForExit(2000)){nvidia-smi --query-gpu=timestamp,utilization.gpu,memory.used,power.draw --format=csv,noheader,nounits|Select-Object -First 1|Add-Content "$dest/gpu.csv"}
rg 'KTM t |DI TEST FAILED|Fatal error' "$dest/run.log"|Select-Object -Last 4
if(Test-Path Saved/BikeRide.csv){Move-Item -LiteralPath "$PWD/Saved/BikeRide.csv" -Destination "$dest/"}

if(!(Test-Path "$dest/BikeRide.csv") -or !(Select-String 'KTM t 70\..*first 0' "$dest/run.log")){throw "Incomplete ride. See $dest/run.log"}
if($Shots){
    foreach($second in '05','23','45','61'){Move-Item -LiteralPath "$PWD/Saved/KTM_$second.png" -Destination "$dest/"}
}
if($ProfileGPU -and @(Select-String 'LogRHI: Display:.*Nanite::VisBuffer' "$dest/run.log").Count -lt 4){throw 'Missing GPU captures'}
Write-Output $dest
