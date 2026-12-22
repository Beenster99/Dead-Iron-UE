param([Parameter(Mandatory)][string]$Ride, [switch]$Windows)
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
if(!$Windows){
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
$rsp="$d/$name.rsp"
$commands|Set-Content $rsp -Encoding ascii
$argsList=@("-OpenTraceFile=$trace","-ABSLOG=$d/$name.log",'-AutoQuit','-NoUI',"-ExecOnAnalysisCompleteCmd=@=$rsp")
$p=Start-Process -FilePath $exe -ArgumentList $argsList -WindowStyle Hidden -PassThru -Wait
if($p.ExitCode){throw "Insights failed with $($p.ExitCode)"}
Get-ChildItem "$d/*.csv"|Select-Object Name,Length
