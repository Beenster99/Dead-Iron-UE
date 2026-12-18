# Copies the photo-scanned trees and plants (Megaplants and Megascans, Fab Standard License) into this copy's
# Content folder from the person's Torque Shed project on Si-Beast. They can't be redistributed as files, so
# they're never in git (/Content/* is ignored outside Content/Authored); only the packaged game carries them,
# cooked. Copied at the same /Game paths as in Torque Shed (/Game/Megaplant_Library, /Game/Fab/Megascans), so
# every material and texture reference inside them still holds. Data/Foliage/scanned.json points at them.
#
#   powershell -ExecutionPolicy Bypass -File G:\Dev\Dead-Iron-UE-A\Tools\release\install_scans.ps1
#
# Sources, in order (18 Dec): the Torque Shed project, the main Dead Iron project and every working copy (A to E),
# read only: the person's Fab downloads count wherever they land (this copy itself is skipped); -From takes any list. What's in several is copied from each (newer wins, robocopy /XO).
# Copies only what's missing or newer (robocopy); deletes nothing. Ends "DI SCANS PASS: <files>" or
# "DI SCANS FAILED: <why>". Without them the game draws its own trees and plants (the same as the setting off).
param([string[]]$From = @("G:\Dev\torque-shed-ue\Content", "G:\Dev\Dead-Iron-UE\Content",
    "G:\Dev\Dead-Iron-UE-A\Content", "G:\Dev\Dead-Iron-UE-B\Content", "G:\Dev\Dead-Iron-UE-C\Content",
    "G:\Dev\Dead-Iron-UE-D\Content", "G:\Dev\Dead-Iron-UE-E\Content"))
$ErrorActionPreference = "Stop"
function Fail($why) { Write-Output "DI SCANS FAILED: $why"; exit 1 }
$Repo = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$Total = 0
# (14 Dec) The Megascans rocks' materials are instances of Fab's own masters under Fab\Materials, which use
# Fab\MaterialFunctions, Fab\MaterialParameterCollection and Fab\Textures: copied too (when Torque Shed has
# them), or the rocks would lose their look.
$Needed = @("Megaplant_Library", "Fab\Megascans")
$Shared = @("Fab\Materials", "Fab\MaterialFunctions", "Fab\MaterialParameterCollection", "Fab\Textures")
foreach ($Sub in $Needed + $Shared) {
    $Dst = Join-Path (Join-Path $Repo "Content") $Sub
    $Got = 0
    foreach ($F in $From) {
        $Src = Join-Path $F $Sub
        if ((-not (Test-Path $Src)) -or ((Resolve-Path $Src).Path -eq $Dst)) { continue }
        robocopy $Src $Dst /E /XO /NFL /NDL /NJH /NJS /NP | Out-Null
        if ($LASTEXITCODE -ge 8) { Fail "robocopy $Src -> $Dst failed ($LASTEXITCODE)" }
        $Got++
    }
    if ($Got -eq 0) {
        if ($Needed -contains $Sub) { Fail "no $Sub in any of $($From -join ', ') (the scans come from those projects' Content)" }
        Write-Output "scans: no $Sub in the sources (skipped)"
        continue
    }
    $N = (Get-ChildItem $Dst -Recurse -File -Filter *.uasset).Count
    Write-Output "scans: $Sub, $N assets"
    $Total += $N
}
Write-Output "DI SCANS PASS: $Total"
