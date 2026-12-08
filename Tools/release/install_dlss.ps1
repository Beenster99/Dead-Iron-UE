# Installs NVIDIA's DLSS 4.5 plugin for UE 5.8 (DLSS super resolution + ray reconstruction, and Streamline's
# frame generation and Reflex) into this copy's Plugins folder, from the unzipped download NVIDIA gives on
# developer.nvidia.com/rtx/dlss/get-started (it can't be redistributed, so it isn't in git: .gitignore).
#
#   powershell -ExecutionPolicy Bypass -File G:\Dev\Dead-Iron-UE-B\Tools\release\install_dlss.ps1
#
# DeadIron.uproject lists DLSS, StreamlineCore, StreamlineDLSSG and StreamlineReflex as Optional, so a copy
# without them still builds (TSR only). package.ps1 runs this and then checks the packaged game has the DLLs.
# Copies only what's missing or older; deletes nothing but a stale Streamline umbrella plugin. Ends "DI DLSS PASS: <version>" or "DI DLSS FAILED: <why>".
param(
    [string]$From = "G:\Dev\DLSS\unz\Plugins",
    [string]$Zip = "G:\Dev\DLSS\2026.10.16_UE5.8_DLSS4.5Plugin_v8.9.0.zip"
)
$ErrorActionPreference = "Stop"
function Fail($why) { Write-Output "DI DLSS FAILED: $why"; exit 1 }
$Repo = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$To = Join-Path $Repo "Plugins"

# What the game uses (the movie pipeline's support and NIS aren't needed). Not the "Streamline" umbrella: it
# needs StreamlineDeepDVC (not used), and DLSS and the three Streamline* plugins the uproject lists don't need it.
New-Item -ItemType Directory -Force -Path $To | Out-Null
$Want = @("DLSS", "StreamlineNGXCommon", "StreamlineCore", "StreamlineDLSSG", "StreamlineReflex")
# A copy that got the umbrella from an earlier run of this script: it would ask for DeepDVC.
$Umbrella = Join-Path $To "Streamline"
if ((Test-Path (Join-Path $Umbrella "Streamline.uplugin")) -and -not (Test-Path (Join-Path $To "StreamlineDeepDVC"))) {
    Write-Output "dlss: taking out the Streamline umbrella plugin (it needs StreamlineDeepDVC)"
    Remove-Item $Umbrella -Recurse -Force
}

if (-not (Test-Path (Join-Path $From "DLSS\DLSS.uplugin"))) {
    if (-not (Test-Path $Zip)) { Fail "no plugin at $From and no download at $Zip (NVIDIA's developer site, DLSS 4.5 for UE 5.8)" }
    $Unz = Split-Path $From -Parent
    Write-Output "dlss: unzipping $Zip to $Unz"
    Expand-Archive $Zip -DestinationPath $Unz -Force
    if (-not (Test-Path (Join-Path $From "DLSS\DLSS.uplugin"))) { Fail "the zip has no Plugins\DLSS\DLSS.uplugin" }
}
$Version = ""
foreach ($P in $Want) {
    $Src = Join-Path $From $P
    $Info = Join-Path $Src "$P.uplugin"
    if (-not (Test-Path $Info)) { Fail "$P isn't in $From" }
    $U = Get-Content $Info -Raw | ConvertFrom-Json
    if ("$($U.EngineVersion)" -notlike "5.8*") { Fail "$P is for UE $($U.EngineVersion), not 5.8" }
    if ($P -eq "DLSS") { $Version = "$($U.VersionName)" }
    $Dst = Join-Path $To $P
    $Have = Join-Path $Dst "$P.uplugin"
    if ((Test-Path $Have) -and ((Get-Content $Have -Raw | ConvertFrom-Json).VersionName -eq $U.VersionName)) {
        Write-Output "dlss: $P $($U.VersionName) already here"
        continue
    }
    Write-Output "dlss: installing $P $($U.VersionName)"
    # robocopy: exit codes below 8 are success.
    & robocopy $Src $Dst /E /NFL /NDL /NJH /NJS /NP | Out-Null
    if ($LASTEXITCODE -ge 8) { Fail "copying $P to $Dst (robocopy $LASTEXITCODE)" }
}
Write-Output "DI DLSS PASS: $Version in $To"
