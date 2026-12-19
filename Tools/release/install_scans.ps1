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
# (19 Dec, the person: yes) The Medieval Village Megascans sample (Quixel, UE-only Megascans content: fine cooked in a
# UE game, never as files): its 3D assets at their own /Game/Megascans/3D_Assets path, so their references hold.
# Optional: Data/Foliage/scanned.json "scenes" takes its wooden trough (scenesAlsoRoots).
$Medieval = "G:\Dev\MedievalVillageMegascansS\Content\Megascans"
if (Test-Path $Medieval) {
    $Dst = Join-Path (Join-Path $Repo "Content") "Megascans"
    robocopy $Medieval $Dst /E /XO /NFL /NDL /NJH /NJS /NP | Out-Null
    if ($LASTEXITCODE -ge 8) { Fail "robocopy $Medieval -> $Dst failed ($LASTEXITCODE)" }
    $N = (Get-ChildItem $Dst -Recurse -File -Filter *.uasset).Count
    Write-Output "scans: Medieval Village Megascans, $N assets"
    $Total += $N
    # (Bridge-era Megascans materials are instances of masters in Content\MSPresets: copied too, when there.)
    $Presets = Join-Path (Split-Path $Medieval -Parent) "MSPresets"
    if (Test-Path $Presets) {
        robocopy $Presets (Join-Path (Join-Path $Repo "Content") "MSPresets") /E /XO /NFL /NDL /NJH /NJS /NP | Out-Null
        if ($LASTEXITCODE -ge 8) { Fail "robocopy $Presets failed ($LASTEXITCODE)" }
    }
    # (Its logs, stumps and trough wear instances of the sample's own masters outside Megascans: M_BlendMaster,
    # M_StandardMaster, the landscape RVTs, PhysMat... A package's name table holds every /Game/ path it imports
    # in plain text, so walk them from the Megascans assets and copy only what they need, at the same paths.)
    $SampleContent = Split-Path $Medieval -Parent
    $Seen = @{}
    $Queue = New-Object System.Collections.Queue
    Get-ChildItem $Medieval -Recurse -File -Include *.uasset, *.umap | ForEach-Object { $Queue.Enqueue($_.FullName) }
    $Deps = 0
    $Latin = [System.Text.Encoding]::GetEncoding(28591)
    while ($Queue.Count -gt 0) {
        $F = $Queue.Dequeue()
        $Text = $Latin.GetString([System.IO.File]::ReadAllBytes($F))
        foreach ($M in [regex]::Matches($Text, '/Game/[A-Za-z0-9_\-/]+')) {
            $Rel = $M.Value.Substring(6).TrimEnd('/')
            if ($Seen.ContainsKey($Rel) -or $Rel -like 'Megascans/*') { continue }
            $Seen[$Rel] = $true
            $Base = Join-Path $SampleContent ($Rel -replace '/', '\')
            foreach ($Ext in '.uasset', '.umap') {
                if (-not (Test-Path ($Base + $Ext))) { continue }
                foreach ($Side in $Ext, '.uexp', '.ubulk', '.uptnl') {
                    $From = $Base + $Side
                    if (-not (Test-Path $From)) { continue }
                    $To = Join-Path (Join-Path $Repo "Content") (($Rel -replace '/', '\') + $Side)
                    New-Item -ItemType Directory -Force (Split-Path $To -Parent) | Out-Null
                    if (-not (Test-Path $To) -or (Get-Item $From).LastWriteTime -gt (Get-Item $To).LastWriteTime) {
                        Copy-Item $From $To -Force
                    }
                }
                $Deps += 1
                $Queue.Enqueue($Base + $Ext)
            }
        }
    }
    Write-Output "scans: Medieval Village masters and textures they need, $Deps packages"
} else { Write-Output "scans: no Medieval Village sample at $Medieval (skipped)" }
Write-Output "DI SCANS PASS: $Total"
