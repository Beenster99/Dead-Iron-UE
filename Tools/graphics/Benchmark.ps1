param([ValidatePattern('^[a-z]+$')][string]$Vehicle='ranger',[ValidatePattern('^[a-zA-Z0-9_]+$')][string]$phase='Fleet4K',[int]$Width=3840,[int]$Height=2160)
$ErrorActionPreference='Stop'
Set-Location (Join-Path $PSScriptRoot '../..')
if ((git branch --show-current) -ne 'codex/graphics-integration'){throw 'Use the integration worktree'}
if((Test-Path "Saved/$phase") -or (Test-Path Saved/Stress_*.csv)){throw 'Output in use'}
if(Get-Process UnrealEditor* -ErrorAction SilentlyContinue){throw 'Another Unreal session is active'}
New-Item "Saved/$phase" -ItemType Directory|Out-Null
$a=@("`"$PWD/DeadIron.uproject`"",'-game','-ForceRes','-LiveCoding=0','-DILoadTest','-DIPlayTest',"-DIMotionVehicle=$Vehicle",'-DIConditionSeed=1977','-DIWeatherSeed=1','-DISettings','-DIQuality=3',"-DIResX=$Width","-DIResY=$Height",'-DIWindowMode=2',"-ResX=$Width","-ResY=$Height",'-RenderOffScreen','-unattended','-nosplash','-DINoUpnp','-NoSound',"`"-ABSLOG=$PWD/Saved/$phase/run.log`"",'"-ExecCmds=r.RayTracing.ResidentGeometryMemoryPoolSizeInMB 2048,r.RayTracing.ResidentGeometryMemoryPoolSizeInMB,r.DynamicRes.OperationMode,r.NGX.DLSS.DenoiserMode,r.Lumen.HardwareRayTracing.LightingMode,r.Shadow.Virtual.ResolutionLodBiasDirectional,r.Lumen.HardwareRayTracing,r.Lumen.Reflections.Allow,r.Lumen.DiffuseIndirect.Allow,r.ViewDistanceScale,r.Tonemapper.Sharpen,r.MotionBlurQuality"')
$p=Start-Process -FilePath 'G:/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe' -ArgumentList $a -WindowStyle Hidden -PassThru
while(!$p.WaitForExit(3000)){
$count=@(Get-Process UnrealEditor* -ErrorAction SilentlyContinue).Count
$gpu=nvidia-smi --query-gpu=timestamp,utilization.gpu,memory.used --format=csv,noheader,nounits|Select-Object -First 1
"$gpu,$count"|Add-Content "Saved/$phase/system.csv"
}
Get-ChildItem Saved/Stress_*.csv|ForEach-Object {Move-Item -LiteralPath $_.FullName -Destination "$PWD/Saved/$phase/"}
if(@(Get-ChildItem "Saved/$phase/Stress_*.csv").Count -ne 4){throw "Incomplete test, see Saved/$phase/run.log"}

