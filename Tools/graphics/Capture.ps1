param([switch]$Reference)
$ErrorActionPreference='Stop'
Set-Location (Join-Path $PSScriptRoot '../..')
if ((git branch --show-current) -ne 'codex/graphics-integration'){throw 'Use the integration worktree'}
if(Get-Process UnrealEditor* -ErrorAction SilentlyContinue){throw 'Another Unreal session is active'}
$batch=if($Reference){'ShedCheck'}else{'FleetCheck'}
if ((Test-Path "Saved/$batch") -or (Test-Path "Saved/LightRef")){throw 'Output in use'}
$w=if($Reference){960}else{1920}
$h=if($Reference){540}else{1080}
$a=@("`"$PWD/DeadIron.uproject`"",'/Game/Maps/Estate','-game','-ForceRes','-LiveCoding=0','-DIConditionSeed=1977','-DIWeatherSeed=1','-DISettings','-DIQuality=3',"-DIResX=$w","-DIResY=$h",'-DIWindowMode=2',"-ResX=$w","-ResY=$h",'-RenderOffScreen','-unattended','-nosplash','-DINoUpnp','-NoSound',"`"-ABSLOG=$PWD/Saved/$batch.log`"",'"-ExecCmds=r.RayTracing.ResidentGeometryMemoryPoolSizeInMB 2048,r.PathTracing.EnableReferenceAtmosphere 0,r.PathTracing.MaxBounces 8"')
if($Reference){$a+=@('-DILightRef=shed-inside-out,shed-from-yard','-DILightRefSpp=128')}
else{$a+=@('-DIFleetRef','-DILightRef=all','-DILightRefNoPath')}
$p=Start-Process -FilePath 'G:/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe' -ArgumentList $a -WindowStyle Hidden -PassThru
$p.WaitForExit()
if(!(Test-Path Saved/LightRef)){throw "See Saved/$batch.log"}
Rename-Item -LiteralPath "$PWD/Saved/LightRef" -NewName $batch
$expected=if($Reference){4}else{19}
$count=@(Get-ChildItem "Saved/$batch/*.png").Count
if($count -ne $expected){throw "$count of $expected images, see Saved/$batch.log"}
Write-Host "$batch complete, $count images"

