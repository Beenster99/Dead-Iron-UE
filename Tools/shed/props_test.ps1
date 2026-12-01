# The packaged game's placeholder check (Docs/Shed.md): opens each cooked map in the packaged exe with
# -DIPropCheck, which looks at every visible mesh after 15 s and quits, and collects its verdict.
#
#   powershell -ExecutionPolicy Bypass -File G:\Dev\Dead-Iron-UE\Tools\shed\props_test.ps1 -Exe <...\DeadIronUE-x.y.z.exe>
#
# Tools/release/package.ps1 runs it after every package. Hands off: one small window per map, each
# closes itself (about a minute each; leave them alone). Ends with "PROPS TEST: PASS" or
# "PROPS TEST: FAILED: <maps>", after one "props: ..." line per map (the game's DI TEST line).
param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [string[]]$Maps = @("Yard", "Estate", "Proving"),
    [int]$Wait = 15
)
$ErrorActionPreference = "Stop"
if (-not (Test-Path $Exe)) { Write-Output "PROPS TEST: FAILED: no $Exe"; exit 1 }
$LogDir = Join-Path (Split-Path $Exe -Parent) "PropsTest"
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null
$Failed = @()
foreach ($Map in $Maps) {
    $Log = Join-Path $LogDir "props_$Map.log"
    Remove-Item $Log -ErrorAction SilentlyContinue
    $ArgList = "/Game/Maps/$Map -windowed -ResX=1280 -ResY=720 -DIPropCheck=$Wait -log -ABSLOG=`"$Log`""
    $p = Start-Process -FilePath $Exe -ArgumentList $ArgList -PassThru
    if (-not $p.WaitForExit(300000)) { $p | Stop-Process -Force; Write-Output "props: ${Map}: didn't close itself in 5 minutes" }
    $Line = $null
    if (Test-Path $Log) {
        $Line = Select-String -Path $Log -Pattern "DI TEST (PASS|FAILED) props:" | Select-Object -Last 1
        Select-String -Path $Log -Pattern "props: placeholder " | Select-Object -First 30 | ForEach-Object { Write-Output "props: $($_.Line)" }
    }
    if ($Line) { Write-Output "props: $($Line.Line)" } else { Write-Output "props: ${Map}: no verdict in $Log (did the map load?)" }
    if (-not $Line -or $Line.Line -match "FAILED") { $Failed += $Map }
    # The flung mud's check rides on the same run (Docs/Mud.md; the mud thread's lines): real meshes, triangles, fps.
    $Mud = $null
    if (Test-Path $Log) { $Mud = Select-String -Path $Log -Pattern "DI TEST (PASS|FAILED) mud:" | Select-Object -Last 1 }
    if ($Mud) { Write-Output "mud: ${Map}: $($Mud.Line)" } else { Write-Output "mud: ${Map}: no verdict in $Log" }
    if (-not $Mud -or $Mud.Line -match "FAILED") { $Failed += "$Map (mud)" }
}
if ($Failed.Count) { Write-Output "PROPS TEST: FAILED: $($Failed -join ', ')"; exit 1 }
Write-Output "PROPS TEST: PASS"
exit 0
