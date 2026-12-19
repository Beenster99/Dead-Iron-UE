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
    [switch]$NoLaunch,
    # Which checks run after packaging: "all" (the default), "none", or a comma list of the names below
    # (props,start,sound,hoist,pit,pad,coop,push,shop,bay,torque,wash,leak,bake_screen,smooth,load,play,pso).
    # Tools/release/pick_tests.py picks them for a quick run (Docs/Releases.md "Test time").
    [string]$Checks = "all",
    # Package without NVIDIA's DLSS plugin (TSR only). By default it's installed (install_dlss.ps1) and the
    # packaged game must carry its DLLs.
    [switch]$NoDlss
)
$ErrorActionPreference = "Stop"
$Repo = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$Project = Join-Path $Repo "DeadIron.uproject"

$CheckList = @($Checks -split '[,\s]+' | Where-Object { $_ })
function Want([string]$Name) { (-not $NoLaunch) -and (($CheckList -contains "all") -or ($CheckList -contains $Name)) }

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

# The map baker's Python (Make a Map, Docs/MapBaker.md): Python's embeddable build with numpy and Pillow in
# Python/, staged beside the game (Config/DefaultGame.ini). Made once and kept; checked every time.
$Py = Join-Path $Repo "Python"
$PyExe = Join-Path $Py "python.exe"
$PyVersion = "3.12.8"
# A failed import writes to stderr, and under $ErrorActionPreference = "Stop" Windows PowerShell turns a native
# program's redirected stderr into a stopping error: 0.20.0 (build 41) died here instead of installing the
# weather modules. So these run with Continue and only the output is judged.
function PyCan([string]$Mods) {
    if (-not (Test-Path $PyExe)) { return $false }
    $Old = $ErrorActionPreference; $ErrorActionPreference = "Continue"
    try { $Out = & $PyExe -I -c "import $Mods; print('ok')" 2>$null } finally { $ErrorActionPreference = $Old }
    return ("$Out" -eq "ok")
}
function PyRun {
    $Old = $ErrorActionPreference; $ErrorActionPreference = "Continue"
    try { & $PyExe @args 2>&1 | ForEach-Object { "$_" } | Select-Object -Last 2 } finally { $ErrorActionPreference = $Old }
}
function PyReady { PyCan "numpy, PIL" }
if (-not (PyReady)) {
    Write-Output "release: making the map baker's Python $PyVersion in $Py"
    Remove-Item $Py -Recurse -Force -ErrorAction SilentlyContinue
    New-Item -ItemType Directory -Force -Path $Py | Out-Null
    $Zip = Join-Path $env:TEMP "python-$PyVersion-embed-amd64.zip"
    Invoke-WebRequest -UseBasicParsing "https://www.python.org/ftp/python/$PyVersion/python-$PyVersion-embed-amd64.zip" -OutFile $Zip
    Expand-Archive $Zip -DestinationPath $Py -Force
    # Let it find what pip installs (site-packages) and run site.
    $Pth = Get-ChildItem $Py -Filter "python*._pth" | Select-Object -First 1
    $Lines = (Get-Content $Pth.FullName) | ForEach-Object { if ($_ -eq "#import site") { "import site" } else { $_ } }
    Set-Content -Path $Pth.FullName -Value ($Lines + "Lib\site-packages") -Encoding ASCII
    $GetPip = Join-Path $env:TEMP "get-pip.py"
    Invoke-WebRequest -UseBasicParsing "https://bootstrap.pypa.io/get-pip.py" -OutFile $GetPip
    PyRun $GetPip --no-warn-script-location
    PyRun -m pip install --no-warn-script-location numpy pillow
    if (-not (PyReady)) { Fail "the map baker's Python in $Py can't import numpy and Pillow" }
}
# The place's real weather records (Tools/mapbaker/fetch_records.py: Open-Meteo's ERA5 copy on AWS) need omfiles and
# fsspec with s3fs; added to a Python made before they were.
if (-not (PyCan "omfiles, fsspec, s3fs")) {
    PyRun -m pip install --no-warn-script-location omfiles fsspec s3fs
    if (-not (PyCan "omfiles, fsspec, s3fs")) { Fail "the map baker's Python in $Py can't import omfiles, fsspec and s3fs" }
}
# The baker runs there: its own checks, offline (as CI's Map baker job).
$BakeCheck = & $PyExe -I (Join-Path $Repo "Tools\mapbaker\test_bake.py") 2>&1 | Select-Object -Last 1
if ("$BakeCheck" -notmatch "map baker: PASS") { Fail "the map baker's checks with the game's Python: $BakeCheck" }
Write-Output "release: map baker's Python ready ($BakeCheck)"
# And again from only the folders DefaultGame.ini stages beside the game (Tools/mapbaker/test_staged.py):
# 0.8.0 left Tools/water out and every bake in the packaged game stopped at the places.
$StagedCheck = & $PyExe -I (Join-Path $Repo "Tools\mapbaker\test_staged.py") 2>&1 | Select-Object -Last 1
if ("$StagedCheck" -notmatch "map baker staged: PASS") { Fail "the map baker from the staged folders: $StagedCheck" }
Write-Output "release: $StagedCheck"

# Data/build.json is staged with Data/ (Config/DefaultGame.ini) and read by Net/DINetVersion.
$Json = [ordered]@{ version = $Version; round = $Round; commit = $Commit; built = $Built; local_changes = [bool]$Dirty } | ConvertTo-Json
[IO.File]::WriteAllText((Join-Path $Repo "Data\build.json"), $Json, (New-Object Text.UTF8Encoding $false))

# NVIDIA's DLSS plugin (Q2: DLSS with ray reconstruction is the default upscaler on RTX cards).
if (-not $NoDlss) {
    $DlssOut = & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Repo "Tools\release\install_dlss.ps1") 2>&1
    $DlssLast = "$($DlssOut | Select-Object -Last 1)"
    if ($DlssLast -notmatch "DI DLSS PASS") { Fail "NVIDIA's DLSS plugin: $DlssLast (or package with -NoDlss for TSR only)" }
    Write-Output "release: $DlssLast"
}

$Uat = Join-Path $Engine "Build\BatchFiles\RunUAT.bat"
& $Uat BuildCookRun "-project=$Project" -platform=Win64 "-clientconfig=$Config" -build -cook -stage -pak -archive `
    "-archivedirectory=$Archive" -unattended -nop4 -utf8output 2>&1 | Tee-Object -FilePath (Join-Path $Out "$Name-package.log")
$UatExit = $LASTEXITCODE
Remove-Item (Join-Path $Repo "Data\build.json") -ErrorAction SilentlyContinue
if ($UatExit -ne 0) { Fail "BuildCookRun exited $UatExit (log: $Out\$Name-package.log)" }

$Win = Join-Path $Archive "Windows"
$Launcher = Join-Path $Win "DeadIron.exe"
if (-not (Test-Path $Launcher)) { Fail "no $Launcher after packaging" }
if (-not $NoDlss) {
    # The plugin's runtime DLLs must have been staged, or the game quietly falls back to TSR.
    $Ngx = @(Get-ChildItem $Win -Recurse -Filter "nvngx_dlss*.dll" -ErrorAction SilentlyContinue)
    $Sl = @(Get-ChildItem $Win -Recurse -Filter "sl.interposer.dll" -ErrorAction SilentlyContinue)
    if ($Ngx.Count -eq 0 -or $Sl.Count -eq 0) { Fail "the packaged game has no DLSS DLLs (nvngx_dlss: $($Ngx.Count), sl.interposer: $($Sl.Count))" }
    Write-Output "release: DLSS staged ($($Ngx.Name -join ', '))"
}
# The top-level exe is a small launcher that starts DeadIron\Binaries\Win64\DeadIron.exe, so renaming it is safe.
$Exe = Join-Path $Win "$Name.exe"
Move-Item $Launcher $Exe -Force
Set-Content -Path (Join-Path $Archive "README.txt") -Encoding UTF8 -Value @(
    "Dead Iron UE $Version (build $Round), commit $($Commit.Substring(0,7)), packaged $Built.",
    "Run Windows\$Name.exe. Press F1 in the game for help and the controls.",
    "Friends need this same build to join you in co-op.",
    "What's new: CHANGELOG.md in the repository, https://github.com/Beenster99/Dead-Iron-UE")

# (The rebuilt trucks are the game's only trucks now: no "Rebuilt trucks" or "Side by side" .bat.)
Add-Content -Path $Log -Value "$Round $Version $($Commit.Substring(0,7)) $Built $Name"
$GB = [Math]::Round(((Get-ChildItem $Archive -Recurse -File | Measure-Object Length -Sum).Sum / 1GB), 2)

if (-not $NoLaunch) {
    # One hands-off launch to see it reaches the game; it closes itself after 30 s.
    $p = Start-Process -FilePath $Exe -ArgumentList "-windowed -ResX=1920 -ResY=1080 -DIPerf=30 -log" -PassThru
    if (-not $p.WaitForExit(240000)) { Write-Output "release: the test launch didn't close itself in 4 minutes" }
    # (Launcher and game both: the game under the launcher must not run on into the checks below.)
    . (Join-Path $Repo "Tools\release\failfast.ps1")
    DIStopTree @($p.Id) $Win
    $GameLog = Join-Path $Win "DeadIron\Saved\Logs\DeadIron.log"
    if (Test-Path $GameLog) {
        Select-String -Path $GameLog -Pattern "DI TEST|Net: network version|Error:" | Select-Object -First 40 | ForEach-Object { Write-Output "game: $($_.Line)" }
    } else { Write-Output "release: no game log at $GameLog" }
}
$Failed = New-Object System.Collections.Generic.List[string]
# A check's reason: its last FAILED or FAIL line, else its last non-empty line (an empty reason hid three failures in 0.4.0).
function Why($Out) { $f = @($Out | Where-Object { "$_" -match 'FAIL' }); if ($f.Count) { return "$($f[-1])".Trim() }; $n = @($Out | Where-Object { "$_".Trim() }); if ($n.Count) { return "$($n[-1])".Trim() }; return 'no output' }
if (Want "props") {
    # Nothing ships as a placeholder: every shipped map (only the Estate) opened once, every visible mesh looked at
    # (Tools/shed/props_test.ps1, Docs/Shed.md). A grey box, a missing mesh or the checker fails the release.
    $Props = & (Join-Path $Repo "Tools\shed\props_test.ps1") -Exe $Exe -Maps @("Estate") *>&1
    $Props | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("placeholders in the package ($(Why $Props))") }
}
if (Want "start") {
    # A new player can get her going: Start Solo, to her door, the real keys to get in, start and drive
    # (Tools/start_test.ps1, Game/DIStartTest.h). 0.2.0 shipped a truck nobody could start.
    $Start = & (Join-Path $Repo "Tools\start_test.ps1") -Game $Exe -Maps @("Estate") *>&1
    $Start | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("the truck can't be started and driven in the package ($(Why $Start))") }
}
if (Want "sound") {
    # The game makes sound: every recorded sound the code plays is in the package, the world's wind, rain
    # and birds run, and something actually reaches the speakers (Tools/sound_test.ps1, Docs/Sound.md).
    $Sound = & (Join-Path $Repo "Tools\sound_test.ps1") -Exe $Exe -Maps @("Estate") *>&1
    $Sound | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("no sound in the package ($(Why $Sound))") }
}
if (Want "hoist") {
    # The shed's overhead hoist works from its remote: the remote taken, the Ranger's back lifted by her
    # bumper and let down, the remote hung back (Tools/hoist_test.ps1, Hoist/DIHoistTest.h).
    $Hoist = & (Join-Path $Repo "Tools\hoist_test.ps1") -Game $Exe -Maps @("Estate") *>&1
    $Hoist | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("the overhead hoist doesn't work in the package ($(Why $Hoist))") }
}
if (Want "pit") {
    # The shed's inspection pit is a hole you can walk down into, not ground (0.5.0 shipped it full of the
    # estate's ground): nothing fills it, a truck stands over it, the player walks down the steps, looks up
    # at her underside and walks out; the bays are painted (Tools/shed/pit_test.ps1, Shed/DIPitTest.h).
    $Pit = & (Join-Path $Repo "Tools\shed\pit_test.ps1") -Game $Exe -Maps @("Estate") *>&1
    $Pit | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("the shed's pit isn't a pit in the package ($(Why $Pit))") }
}
if (Want "pad") {
    # The controller plays the game (Tools/pad_test.ps1, Pad/DIPadTest.h): the title, walking, the menus,
    # a truck's pedals and buttons, and a plugged-in DualSense or DualShock 4 read. 0.2.0 shipped with a
    # DualSense doing nothing.
    $Pad = & (Join-Path $Repo "Tools\pad_test.ps1") -Game $Exe -Maps @("Estate") *>&1
    $Pad | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("the controller doesn't play the package ($(Why $Pad))") }
}
if (Want "coop") {
    # Two players can play together: a host and a joiner on this PC, each walking and each seeing the other
    # (Tools/coop_test.ps1, Game/DIAutoTest.h). The person plays co-op with friends from the packaged build.
    $Coop = & (Join-Path $Repo "Tools\coop_test.ps1") -Game $Exe *>&1
    $Coop | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("a friend can't join the package ($(Why $Coop))") }
}
if (Want "push") {
    # Pushing a vehicle by hand (Tools/push_test.ps1, Push/DIPushTest.h): a host and a joiner lean on the
    # trucks with the Push key: one person rolls a Scout in the shed (not with her handbrake on), she hardly
    # goes in the field, and the Ranger wants both of them.
    $Push = & (Join-Path $Repo "Tools\push_test.ps1") -Game $Exe *>&1
    $Push | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("pushing a vehicle doesn't work in the package ($(Why $Push))") }
}
if (Want "shop") {
    # The parts book sells: a co-op host and guest order, take delivery and send back, and each of the
    # Ranger's four conditions gives a truck (Tools/shop_test.ps1). 0.5.0 could only order "Won't run".
    $Shop = & (Join-Path $Repo "Tools\shop_test.ps1") -Game $Exe *>&1
    $Shop | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("the parts book doesn't sell in the package ($(Why $Shop))") }
}
if (Want "bay") {
    # A truck's lamps, engine bay, levers, winch and climbing (Tools/bay_test.ps1, Vehicle/DIBayTest.h):
    # one press of Jump gets you up onto her bonnet (0.5.2 shipped with nobody able to get up there, and
    # this check had never run on a package).
    $Bay = & (Join-Path $Repo "Tools\bay_test.ps1") -Game $Exe -Maps @("Estate") *>&1
    $Bay | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("a truck's bay, levers, winch or climbing fail in the package ($(Why $Bay))") }
}
if (Want "torque") {
    # The torque wrench and a wheel off and on (Tools/torque_test.ps1, Workshop/DITorqueTest.h): a bolt done up
    # slack and pulled up, a wheel nut named over its ring, then every nut of that wheel out, the corner jacked
    # clear, the wheel lifted off with left mouse and put back on. 0.8.0's wheels could be unbolted but not
    # taken off with the wrench in hand, and the wheel nut names were wrong only in a package.
    $Torque = & (Join-Path $Repo "Tools\torque_test.ps1") -Game $Exe *>&1
    $Torque | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("the torque wrench or taking a wheel off fails in the package ($(Why $Torque))") }
}
if (Want "wash") {
    # The pressure washer on a muddy truck (Tools/washer/wash_test.ps1, Washer/DIWashTest.h, Docs/Washer.md): found
    # by looking at it, plugged in, the jet aimed at her side washing the mud off there and not her wheels, and
    # at 80% the rest coming off. 0.8.0 and 0.9.0 shipped a jet that cleaned her wheels and not her body, never
    # checked on a package.
    $Wash = & (Join-Path $Repo "Tools\washer\wash_test.ps1") -Game $Exe -Maps @("Estate") *>&1
    $Wash | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("the pressure washer fails in the package ($(Why $Wash))") }
}
if (Want "ground_view") {
    # The ground as drawn (Tools/ground_view_test.ps1, Map/DIGroundViewTest.h, Docs/Map.md "The ground view check"):
    # looking round the yard on the estate and on the baked level, nothing seen through the ground and the ground
    # a real ground's colours. 0.9.0 showed holes in the hills and a near black hillside opposite the shed.
    $GroundView = & (Join-Path $Repo "Tools\ground_view_test.ps1") -Game $Exe *>&1
    $GroundView | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("the ground has holes or the wrong colours in the package ($(Why $GroundView))") }
}
if (Want "leak") {
    # Leaks drawn as fluids (Tools/leak_test.ps1, Leak/DILeakSubsystem, Docs/Leaks.md "Tests"): a Ranger dripping oil
    # and coolant with diesel and water spilt by her, every puddle and drop drawn with the leaks' own wet look.
    # 0.10.0 drew a diesel pool in the shed as the engine's grey checker (not allowed on instanced meshes).
    $Leak = & (Join-Path $Repo "Tools\leak_test.ps1") -Game $Exe *>&1
    $Leak | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("leaks or their puddles are wrong in the package ($(Why $Leak))") }
}
if (Want "bake_screen") {
    # Make a Map while baking (Tools/bake_screen_test.ps1, UI/DIMenus, Docs/MapBaker.md "Baking"): real bars, laid
    # out apart inside the panel, never remade, moving on. 0.9.0's bake page flickered and drew its rows on top of each other.
    $BakeScreen = & (Join-Path $Repo "Tools\bake_screen_test.ps1") -Game $Exe *>&1
    $BakeScreen | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("the map baking screen is garbled in the package ($(Why $BakeScreen))") }
}
if (Want "smooth") {
    # Driving looks smooth at speed (Tools/smooth_test.ps1, Vehicle/DISmoothTest.h, Docs/Smooth.md): a Ranger at
    # 90 km/h, from her seat and from behind, with even and uneven frames: she moves by each frame's time and
    # holds still in the camera's view. 0.7.1 ran at a steady 80-90 fps and still stuttered at speed.
    $Smooth = & (Join-Path $Repo "Tools\smooth_test.ps1") -Game $Exe *>&1
    $Smooth | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("driving judders at speed in the package ($(Why $Smooth))") }
}
if (Want "load") {
    # The start of the game as a player sees it (Tools/load_test.ps1, UI/DILoadingScreen.h, Docs/Loading.md):
    # the loading splash over the title and over Start Solo, then the first minute's frame rate. It records the
    # pipeline states met (-logPSO) for the bundled PSO cache the next package cooks in (Tools/release/pso_cache.ps1).
    # Reported, not yet a gate: until its first run on the PC shows what the first minute really is.
    # Measured without PSO logging (it can cost frames: 0.7.1's logged run gave 37 fps against the perf launch's 123),
    # then once more with -logPSO only to record the cache.
    $Load = & (Join-Path $Repo "Tools\load_test.ps1") -Game $Exe *>&1
    $Load | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { Write-Output "release: warning, the first minute is slow ($(Why $Load))" }
}
if (Want "play") {
    # Real play at the player's settings, Epic at 4K (Tools/play_test.ps1, Game/DIPlayTest.h, Docs/Releases.md
    # "The play check"): the shed on foot by day, a Ranger driven out across the estate, then the same at night.
    # A gate: a frame over 100 ms, a 1% low under 40 fps or repeating hitches fails the release. 0.20.1 shipped a
    # hitch every 4 s that the one-minute loading check at 1080p only called a warning.
    $Play = & (Join-Path $Repo "Tools\play_test.ps1") -Game $Exe *>&1
    $Play | ForEach-Object { Write-Output $_ }
    if ($LASTEXITCODE -ne 0) { $Failed.Add("real play stutters or runs slow at 4K Epic ($(Why $Play))") }
}
if (Want "pso") {
    # Recording the PSO cache needs a second launch with -logPSO; a quick run skips it unless materials changed.
    $Rec = & (Join-Path $Repo "Tools\load_test.ps1") -Game $Exe -LogPSO *>&1
    $Rec | Where-Object { "$_" -match "first minute|LOAD TEST" } | ForEach-Object { Write-Output "with -logPSO: $_" }
    & (Join-Path $Repo "Tools\release\pso_cache.ps1") -Game $Exe -Engine $Engine *>&1 | ForEach-Object { Write-Output $_ }
}
# Every check runs even when an earlier one fails, so one run reports everything that is wrong.
if ($Failed.Count -gt 0) {
    $Failed | ForEach-Object { Write-Output "release check failed: $_" }
    Fail "$($Failed -join '; ') (the exe is still at $Exe, $GB GB)"
}
Write-Output "DI RELEASE PASS: $Exe $GB GB"
