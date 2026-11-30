# Packages a playable Windows build of Dead Iron UE, named by its version (Docs/Releases.md).
#
#   powershell -ExecutionPolicy Bypass -File G:\Dev\Dead-Iron-UE\Tools\release\package.ps1
#
# Reads the version from VERSION, gives the build the next build number, writes Data/build.json (the
# game shows "Version 0.1.0 (build 1)" on the title and in the F1 help, and only the same build can
# join in co-op), runs BuildCookRun, and leaves
#   G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-<version>\DeadIronUE-<version>.exe
# Packaging the same version again (no bump) gives DeadIronUE-<version>-b<build> instead, so nothing is
# overwritten. Ends with one line "DI RELEASE PASS: <exe> <GB> GB" or "DI RELEASE FAILED: <why>".
# Hands-off: never asks anything. Run it after the levels are built (the maps must exist to be cooked).
param(
    [string]$Engine = "G:\Epic Games\UE_5.8\Engine",
    [string]$Out = "G:\Dev\Dead-Iron-UE-Builds",
    [string]$Config = "Development",
    [switch]$NoLaunch
)
$ErrorActionPreference = "Stop"
$Repo = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$Project = Join-Path $Repo "DeadIron.uproject"

function Fail($why) { Write-Output "DI RELEASE FAILED: $why"; exit 1 }

$Version = (Get-Content (Join-Path $Repo "VERSION") -Raw).Trim()
if ($Version -notmatch '^\d+\.\d+\.\d+$') { Fail "VERSION holds '$Version', not MAJOR.MINOR.PATCH" }

# The build number: one more than the highest any earlier package on this PC was given.
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$Log = Join-Path $Out "builds.txt"
$Round = 1
if (Test-Path $Log) {
    foreach ($line in Get-Content $Log) {
        if ($line -match '^\s*(\d+)\s') { $Round = [Math]::Max($Round, [int]$Matches[1] + 1) }
    }
}

$Commit = (& git -C $Repo rev-parse HEAD).Trim()
$Dirty = (& git -C $Repo status --porcelain --untracked-files=no) -ne $null
$Built = Get-Date -Format "yyyy-MM-dd HH:mm"
$Name = "DeadIronUE-$Version"
if (Test-Path (Join-Path $Out $Name)) { $Name = "$Name-b$Round" }
$Archive = Join-Path $Out $Name
Write-Output "release: $Name, version $Version, build $Round, commit $Commit$(if ($Dirty) {' (with local changes)'})"

# Data/build.json is staged with Data/ (Config/DefaultGame.ini) and read by Net/DINetVersion.
$Json = [ordered]@{ version = $Version; round = $Round; commit = $Commit; built = $Built; local_changes = [bool]$Dirty } | ConvertTo-Json
[IO.File]::WriteAllText((Join-Path $Repo "Data\build.json"), $Json, (New-Object Text.UTF8Encoding $false))

$Uat = Join-Path $Engine "Build\BatchFiles\RunUAT.bat"
& $Uat BuildCookRun "-project=$Project" -platform=Win64 "-clientconfig=$Config" -build -cook -stage -pak -archive `
    "-archivedirectory=$Archive" -unattended -nop4 -utf8output 2>&1 | Tee-Object -FilePath (Join-Path $Out "$Name-package.log")
$UatExit = $LASTEXITCODE
Remove-Item (Join-Path $Repo "Data\build.json") -ErrorAction SilentlyContinue
if ($UatExit -ne 0) { Fail "BuildCookRun exited $UatExit (log: $Out\$Name-package.log)" }

$Win = Join-Path $Archive "Windows"
$Launcher = Join-Path $Win "DeadIron.exe"
if (-not (Test-Path $Launcher)) { Fail "no $Launcher after packaging" }
# The top-level exe is a small launcher that starts DeadIron\Binaries\Win64\DeadIron.exe, so renaming it is safe.
$Exe = Join-Path $Win "$Name.exe"
Move-Item $Launcher $Exe -Force
Set-Content -Path (Join-Path $Archive "README.txt") -Encoding UTF8 -Value @(
    "Dead Iron UE $Version (build $Round), commit $($Commit.Substring(0,7)), packaged $Built.",
    "Run Windows\$Name.exe. Press F1 in the game for help and the controls.",
    "Friends need this same build to join you in co-op.",
    "What's new: CHANGELOG.md in the repository, https://github.com/Beenster99/Dead-Iron-UE")

Add-Content -Path $Log -Value "$Round $Version $($Commit.Substring(0,7)) $Built $Name"
$GB = [Math]::Round(((Get-ChildItem $Archive -Recurse -File | Measure-Object Length -Sum).Sum / 1GB), 2)

if (-not $NoLaunch) {
    # One hands-off launch to see it reaches the game; it closes itself after 30 s.
    $p = Start-Process -FilePath $Exe -ArgumentList "-windowed -ResX=1920 -ResY=1080 -DIPerf=30 -log" -PassThru
    if (-not $p.WaitForExit(240000)) { $p | Stop-Process -Force; Write-Output "release: the test launch didn't close itself in 4 minutes" }
    $GameLog = Join-Path $Win "DeadIron\Saved\Logs\DeadIron.log"
    if (Test-Path $GameLog) {
        Select-String -Path $GameLog -Pattern "DI TEST|Net: network version|Error:" | Select-Object -First 40 | ForEach-Object { Write-Output "game: $($_.Line)" }
    } else { Write-Output "release: no game log at $GameLog" }
}
$Failed = New-Object System.Collections.Generic.List[string]
if (-not $NoLaunch) {
    # Nothing ships as a placeholder: every shipped map (only the Estate) opened once, every visible mesh looked at
    # (Tools/shed/props_test.ps1, Docs/Shed.md). A grey box, a missing mesh or the checker fails the release.
    $Props = & (Join-Path $Repo "Tools\shed\props_test.ps1") -Exe $Exe -Maps @("Estate")
    $Props | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("placeholders in the package ($(($Props | Select-Object -Last 1)))") }
}
if (-not $NoLaunch) {
    # A new player can get her going: Start Solo, to her door, the real keys to get in, start and drive
    # (Tools/start_test.ps1, Game/DIStartTest.h). 0.2.0 shipped a truck nobody could start.
    $Start = & (Join-Path $Repo "Tools\start_test.ps1") -Game $Exe -Maps @("Estate")
    $Start | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("the truck can't be started and driven in the package ($(($Start | Select-Object -Last 1)))") }
}
if (-not $NoLaunch) {
    # The game makes sound: every recorded sound the code plays is in the package, the world's wind, rain
    # and birds run, and something actually reaches the speakers (Tools/sound_test.ps1, Docs/Sound.md).
    $Sound = & (Join-Path $Repo "Tools\sound_test.ps1") -Exe $Exe
    $Sound | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("no sound in the package ($(($Sound | Select-Object -Last 1)))") }
}
if (-not $NoLaunch) {
    # The shed's overhead hoist works from its remote: the remote taken, the Ranger's back lifted by her
    # bumper and let down, the remote hung back (Tools/hoist_test.ps1, Hoist/DIHoistTest.h).
    $Hoist = & (Join-Path $Repo "Tools\hoist_test.ps1") -Game $Exe -Maps @("Estate")
    $Hoist | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("the overhead hoist doesn't work in the package ($(($Hoist | Select-Object -Last 1)))") }
}
if (-not $NoLaunch) {
    # The controller plays the game (Tools/pad_test.ps1, Pad/DIPadTest.h): the title, walking, the menus,
    # a truck's pedals and buttons, and a plugged-in DualSense or DualShock 4 read. 0.2.0 shipped with a
    # DualSense doing nothing.
    $Pad = & (Join-Path $Repo "Tools\pad_test.ps1") -Game $Exe -Maps @("Estate")
    $Pad | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("the controller doesn't play the package ($(($Pad | Select-Object -Last 1)))") }
}
# Every check runs even when an earlier one fails, so one run reports everything that is wrong.
if ($Failed.Count -gt 0) {
    $Failed | ForEach-Object { Write-Output "release check failed: $_" }
    Fail "$($Failed -join '; ') (the exe is still at $Exe, $GB GB)"
}
Write-Output "DI RELEASE PASS: $Exe $GB GB"
