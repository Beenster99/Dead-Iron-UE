# The packaged game's sound check (Docs/Sound.md): opens each map in the packaged exe with -DISoundCheck,
# which listens to what the game sends to the speakers, loads every recorded sound the code plays, plays a
# few, and quits with its verdict.
#
#   powershell -ExecutionPolicy Bypass -File G:\Dev\Dead-Iron-UE\Tools\sound_test.ps1 -Exe <...\DeadIronUE-x.y.z.exe>
#
# Tools/release/package.ps1 runs it after every package. Hands off: one small window per map, each closes
# itself (under a minute each; leave them alone, and you will hear a moment of engine, a clink and a bird).
# Ends with "SOUND TEST: PASS" or "SOUND TEST: FAILED: <maps>", after one "sound: ..." line per map.
param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [string[]]$Maps = @("Estate"),   # (the Yard is editor-only now, not packaged)
    [int]$Wait = 12
)
$ErrorActionPreference = "Stop"
if (-not (Test-Path $Exe)) { Write-Output "SOUND TEST: FAILED: no $Exe"; exit 1 }
$LogDir = Join-Path (Split-Path $Exe -Parent) "SoundTest"
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null
$Failed = @()
foreach ($Map in $Maps) {
    $Log = Join-Path $LogDir "sound_$Map.log"
    Remove-Item $Log -ErrorAction SilentlyContinue
    $ArgList = "/Game/Maps/$Map -windowed -ResX=1280 -ResY=720 -DISoundCheck=$Wait -log -ABSLOG=`"$Log`""
    $p = Start-Process -FilePath $Exe -ArgumentList $ArgList -PassThru
    if (-not $p.WaitForExit(300000)) { $p | Stop-Process -Force; Write-Output "sound: ${Map}: didn't close itself in 5 minutes" }
    $Line = $null
    if (Test-Path $Log) {
        $Line = Select-String -Path $Log -Pattern "DI TEST (PASS|FAILED) sound:" | Select-Object -Last 1
        Select-String -Path $Log -Pattern "\[DeadIron\] ambience:|LogAudioMixer: Display: Using Audio Hardware Device|sound: the player|LogDeadIron: Display: sound: " | Select-Object -First 12 | ForEach-Object { Write-Output "sound: $($_.Line)" }
    }
    if ($Line) { Write-Output "sound: $($Line.Line)" } else { Write-Output "sound: ${Map}: no verdict in $Log (did the map load?)" }
    if (-not $Line -or $Line.Line -match "FAILED") { $Failed += $Map }
}
if ($Failed.Count) { Write-Output "SOUND TEST: FAILED: $($Failed -join ', ')"; exit 1 }
Write-Output "SOUND TEST: PASS"
exit 0
