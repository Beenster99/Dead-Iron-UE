param([Parameter(Mandatory)][string]$Ride, [switch]$Windows, [switch]$Stalls, [switch]$Memory, [switch]$Submission, [switch]$Late)
$ErrorActionPreference='Stop'
Set-Location (Join-Path $PSScriptRoot '../..')
if((git branch --show-current) -ne 'codex/graphics-integration'){throw 'Use the integration worktree'}
if($Ride -notmatch '^Trace_\d{8}_\d{6}$'){throw 'Expected Trace_YYYYMMDD_HHMMSS'}
$d="$PWD/Saved/Phase2/$Ride"
$trace="$d/ride.utrace"
if(!(Test-Path $trace)){throw "Missing $trace"}
$exe="G:/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealInsights.exe"
$cols='-columns=ThreadName,TimerName,StartTime,EndTime,Depth'
$export='TimingInsights.ExportTimingEvents'
if(($Windows -and $Stalls) -or ($Memory -and ($Windows -or $Stalls))){throw 'Export a single window set at a time'}
if($Late -and !$Submission){throw 'Use -Late with -Submission'}
if($Submission){
    if($Memory -or $Windows -or $Stalls){throw 'Export submission separately'}
    $name='submission'
    $times=@{}
    foreach($m in (Import-Csv "$d/markers.csv")){
        if($m.TimerName -match '^KTM_Ride_(\d+)$'){$times[[int]$Matches[1]]=$m.StartTime}
    }
    if(!$times[43] -or !$times[49]){throw 'Run the index export first'}
    $range="-startTime=$($times[43]) -endTime=$($times[49])"
    $prefix=''
    if($Late){
        # Include the original elapsed-time trigger and the same road at reduced speed.
        $last=if(Test-Path "$d/pace.txt"){82}else{70}
        if(!$times[65] -or !$times[$last]){throw 'Incomplete ride markers'}
        $range="-startTime=$($times[65]) -endTime=$($times[$last])"
        $prefix='late_'
        $name='late'
    }
    $commands=@(
        "$export $d/${prefix}submission.csv $cols -threads=RHISubmissionThread,RHIInterruptThread $range",
        "$export $d/${prefix}pipeline.csv $cols -threads=RHIThread,RenderThread*,GameThread -timers=*Wait*,*Fence*,*Flush*,*Submit*,*Occlusion*,*Sync_RenderingThread* $range",
        "$export $d/${prefix}queries.csv $cols -threads=*Worker*,RenderThread* -timers=GPUBound_WaitingForGPUForOcclusionQueries_SeeGPUTrack,RHIGetRenderQueryResult_GPU_Wait $range",
        "$export $d/${prefix}queues.csv $cols -threads=GPU0* $range"
    )
    if($Late){
        $commands+="$export $d/late_resources.csv $cols -threads=GameThread,*Worker*,RHI*,RenderThread* -timers=*Streaming*,*Cell*,*PipelineState*,*PSO*,*Reserved*,*CreateCommittedResource*,*Fence*,*PageUpload*,*StreamIn*,*StreamOut* $range"
    }
}elseif($Memory){
    $name='memory'
    $commands=@(
        "$export $d/commits.csv $cols -threads=RHISubmissionThread,RHIThread,RenderThread* -timers=CommitReservedResource",
        "$export $d/stream.csv $cols -threads=GameThread,RenderThread*,RHISubmissionThread -timers=*Streaming*,*Resize*,*Reserved*,*CreateCommittedResource*,*PageUpload*,*StreamIn*,*StreamOut*"
    )
}elseif(!$Windows -and !$Stalls){
    $name='index'
    $commands=@("TimingInsights.ExportThreads $d/threads.csv","$export $d/markers.csv $cols -threads=GameThread -timers=KTM_Ride_*")
}else{
    $name='windows'
    $samples=Get-Content "$d/Saved/BikeRide.csv" | ConvertFrom-Csv -Header seconds,frame,speed,gt,rt,gpu,wp,x,y,off,before,actors,after,outside,gc,visual,build,retire,append,rut,cover,tracks
    $marks=@{}
    foreach($m in (Import-Csv "$d/markers.csv")){
        if($m.TimerName -match '^KTM_Ride_(\d+)$'){$marks[[int]$Matches[1]]=[double]$m.StartTime}
    }
    if($marks.Count -lt 68){throw "Incomplete timing markers: $($marks.Count)"}
    if($Stalls){
        $name='stalls'
        $centres=@()
        # Keep distinct spikes and the surrounding GPU work.
        $commands=foreach($r in ($samples | Where-Object {[double]$_.seconds -ge 5 -and [double]$_.seconds -lt 69} | Sort-Object {[double]$_.frame} -Descending)){
            $t=[double]$r.seconds
            if($centres | Where-Object {[Math]::Abs($t-$_) -lt 0.4}){continue}
            $centres+=$t
            $sec=[int][Math]::Floor($t)
            if(!$marks[$sec]){throw 'Missing ride marker'}
            $stamp=$samples | Where-Object {[double]$_.seconds -ge $sec} | Select-Object -First 1
            $cross=$marks[$sec]+$t-[double]$stamp.seconds
            $a=($cross-0.20).ToString('F6',[cultureinfo]::InvariantCulture)
            $b=($cross+0.07).ToString('F6',[cultureinfo]::InvariantCulture)
            "$export $d/stall$($centres.Count).csv $cols -threads=GameThread,RenderThread*,RHI*,*Worker*,GPU0* -startTime=$a -endTime=$b"
            if($centres.Count -ge 5){break}
        }
        $centres | Set-Content "$d/stall_times.txt" -Encoding ascii
        $commands+="$export $d/gpu_events.csv $cols -threads=*GPU*,*Graphics*,*Compute* -startTime=$($marks[43]) -endTime=$($marks[49])"
    }else{
        $commands=foreach($wp in 49,94,139,156,184,223,266){
            $near=$samples|Where-Object {[Math]::Abs([int]$_.wp-$wp) -le 3}
            if(!$near){throw "Missing waypoint $wp"}
            $first=[int][Math]::Floor([double]$near[0].seconds)
            $last=[int][Math]::Ceiling([double]$near[-1].seconds)
            if(!$marks[$first] -or !$marks[$last]){throw "Missing marker at $wp"}
            $start=($marks[$first]-0.15).ToString('F6',[cultureinfo]::InvariantCulture)
            $end=($marks[$last]+0.15).ToString('F6',[cultureinfo]::InvariantCulture)
            if($wp -ne 156){
                $peak=$near|Sort-Object {[double]$_.rt} -Descending|Select-Object -First 1
                $second=[int][Math]::Floor([double]$peak.seconds)
                $stamp=$samples|Where-Object {[double]$_.seconds -ge $second}|Select-Object -First 1
                $cross=$marks[$second]+[double]$peak.seconds-[double]$stamp.seconds
                $a=($cross-0.12).ToString('F6',[cultureinfo]::InvariantCulture)
                $b=($cross+0.08).ToString('F6',[cultureinfo]::InvariantCulture)
                "$export $d/worker$wp.csv $cols -threads=*Worker*,*ThreadPool*,RenderThread*,RHIThread* -startTime=$a -endTime=$b"
            }
            "$export $d/wp$wp.csv $cols -threads=RenderThread*,GameThread,RHIThread* -startTime=$start -endTime=$end"
        }
        $commands+="$export $d/gpu_events.csv $cols -threads=*GPU*,*Graphics*,*Compute* -startTime=$($marks[43]) -endTime=$($marks[49])"
    }
}
$rsp="$d/$name.rsp"
$commands|Set-Content $rsp -Encoding ascii
$argsList=@("-OpenTraceFile=$trace","-ABSLOG=$d/$name.log",'-AutoQuit','-NoUI',"-ExecOnAnalysisCompleteCmd=@=$rsp")
$p=Start-Process -FilePath $exe -ArgumentList $argsList -WindowStyle Hidden -PassThru -Wait
if($p.ExitCode){throw "Insights failed with $($p.ExitCode)"}
Get-ChildItem "$d/*.csv"|Select-Object Name,Length
