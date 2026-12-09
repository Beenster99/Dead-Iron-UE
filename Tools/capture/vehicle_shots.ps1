# The vehicle rebuild's pictures, hands off, on the PC (Docs/VehicleRebuild.md, stage B0c). Runs the game
# on the Estate with -DIVehicleShots=<kinds> (Source/DeadIron/Vehicle/DIVehicleShots.h): for each kind,
# today's model and the rebuild (if any of it is imported), in each condition, in the truck bay and on open
# ground outside, it stands the truck and takes the same views every time: both sides, front, back, top,
# three-quarters, arm's-length close-ups, under her and her cab. Then:
#   Saved\VehicleShots\<kind>\<look>\<place>-<condition>-<view>.png   the pictures as taken
#   Saved\VehicleShots\ready\<kind>\<look>\...jpg                     1600 wide, to hand round
#   Saved\VehicleShots\ready\<kind>\compare\...jpg                    today's | rebuilt, one picture
# Exit code 0 only if every picture was taken. A window opens: leave it alone, it shuts itself.
# Make the file STOP next to the builds (-StopFile) and it closes the game at once.
#
#   powershell -ExecutionPolicy Bypass -File Tools\capture\vehicle_shots.ps1 -Game <packaged DeadIronUE-x.exe> -Kinds scout
#   ... -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"   (the editor's game, uncooked)
#   ... -Conditions new,wreck -Places shed -Looks old      fewer
#   ... -Clock 19 -Weather steady                          other light

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) "DeadIron.uproject"),
	[string]$Kinds = "scout",
	[string]$Looks = "",
	[string]$Conditions = "new,rough,dead,wreck",
	[string]$Places = "shed,outdoors",
	[string]$Clock = "13",
	[string]$Weather = "dry",
	[double]$Wait = 2.5,
	[int]$ResX = 1920,
	[int]$ResY = 1080,
	[string]$StopFile = "G:\Dev\Dead-Iron-UE-Builds\STOP",
	[int]$TimeoutMin = 90,
	# Render without a window (no SCREEN booking needed on Si-Beast); pictures are still written by the game.
	[switch]$OffScreen
)

$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIronUE-x.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Root = Split-Path $Project -Parent
# A packaged game writes under its own folder (Windows\DeadIron\Saved); the editor's under the project's.
$Saved = if ($Game -ne "") { Join-Path (Split-Path $Game -Parent) "DeadIron\Saved" } else { Join-Path $Root "Saved" }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game") }
$Logs = Join-Path $Saved "Logs"
$Out = Join-Path $Saved "VehicleShots"
$Ready = Join-Path $Out "ready"
New-Item -ItemType Directory -Force -Path $Logs, $Out | Out-Null
foreach ($K in ($Kinds -split ",")) { Remove-Item -Recurse -Force -ErrorAction SilentlyContinue (Join-Path $Out $K), (Join-Path $Ready $K) }

$Log = Join-Path $Logs "vehicle_shots.log"
Remove-Item -ErrorAction SilentlyContinue $Log
$RunArgs = $Pre + @("/Game/Maps/Estate", "-DIVehicleShots=$Kinds", "-DIShotConditions=$Conditions", "-DIShotPlaces=$Places",
	"-DIShotClock=$Clock", "-DIShotWeather=$Weather", "-DIShotWait=$Wait", "-ABSLOG=`"$Log`"", "-windowed", "-ResX=$ResX", "-ResY=$ResY",
	"-WinX=0", "-WinY=40", "-log", "-nosplash", "-DINoUpnp", "-LiveCoding=0")
# (-windowed with -RenderOffScreen still put a window up over another thread's screen run, 8 Dec 2026.)
if ($OffScreen) { $RunArgs = @($RunArgs | Where-Object { $_ -notin @("-windowed", "-WinX=0", "-WinY=40") }) + @("-RenderOffScreen", "-unattended") }
if ($Looks -ne "") { $RunArgs += "-DIShotLooks=$Looks" }
Write-Host "== vehicle shots: $Kinds ($Conditions; $Places; clock $Clock, $Weather)"
$P = Start-Process -FilePath $Exe -ArgumentList $RunArgs -PassThru
$Ok = $true
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $P.HasExited)
{
	if (Test-Path $StopFile) { Write-Host "STOP file: closing the game"; & taskkill /T /F /PID $P.Id | Out-Null; exit 3 }
	if ((Get-Date) -gt $Deadline) { Write-Warning "Killing $($P.Id) after $TimeoutMin min"; & taskkill /T /F /PID $P.Id | Out-Null; $Ok = $false; break }
	Start-Sleep -Seconds 5
}
if (-not (Test-Path $Log)) { Write-Host "NO LOG ($Log)"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|vehicleshot:|LogDITruckModel: (Warning|Display): .*rebuilt" | ForEach-Object { $_.Line }
$Lines | Where-Object { $_ -notmatch "DI TEST PASS vehicleshot:" } | ForEach-Object { Write-Host "  $_" }
$Taken = @($Lines | Where-Object { $_ -match "DI TEST PASS vehicleshot:" }).Count
$Bad = @($Lines | Where-Object { $_ -match "DI TEST FAILED" })
Write-Host "  $Taken pictures taken, $($Bad.Count) failed"
if ($Bad.Count -gt 0 -or $Taken -eq 0) { $Ok = $false }

# Ready to hand round: 1600-wide JPEGs, and today's beside the rebuild's for each view both have.
Add-Type -AssemblyName System.Drawing
$Codec = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq "image/jpeg" }
$Params = New-Object System.Drawing.Imaging.EncoderParameters(1)
$Params.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter([System.Drawing.Imaging.Encoder]::Quality, [long]88)
$Font = New-Object System.Drawing.Font("Segoe UI", 22, [System.Drawing.FontStyle]::Bold)
function Save-Jpeg($Img, $W, $Dest)
{
	$H = [int]($Img.Height * $W / $Img.Width)
	$Bmp = New-Object System.Drawing.Bitmap($W, $H)
	$G = [System.Drawing.Graphics]::FromImage($Bmp)
	$G.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
	$G.DrawImage($Img, 0, 0, $W, $H)
	New-Item -ItemType Directory -Force -Path (Split-Path $Dest -Parent) | Out-Null
	$Bmp.Save($Dest, $Codec, $Params)
	$G.Dispose(); $Bmp.Dispose()
}
foreach ($K in ($Kinds -split ","))
{
	$KDir = Join-Path $Out $K
	if (-not (Test-Path $KDir)) { continue }
	Get-ChildItem -Path $KDir -Recurse -Filter *.png | ForEach-Object {
		$Look = Split-Path (Split-Path $_.FullName -Parent) -Leaf
		$Img = [System.Drawing.Image]::FromFile($_.FullName)
		Save-Jpeg $Img ([Math]::Min(1600, $Img.Width)) (Join-Path $Ready "$K\$Look\$($_.BaseName).jpg")
		$Img.Dispose()
	}
	$OldDir = Join-Path $KDir "old"; $NewDir = Join-Path $KDir "rebuild"
	if (-not ((Test-Path $OldDir) -and (Test-Path $NewDir))) { continue }
	$Pairs = 0
	Get-ChildItem -Path $OldDir -Filter *.png | ForEach-Object {
		$NewPng = Join-Path $NewDir $_.Name
		if (-not (Test-Path $NewPng)) { return }
		$A = [System.Drawing.Image]::FromFile($_.FullName); $B = [System.Drawing.Image]::FromFile($NewPng)
		$W = 1280; $H = [int]($A.Height * $W / $A.Width)
		$Bmp = New-Object System.Drawing.Bitmap(($W * 2 + 8), $H)
		$G = [System.Drawing.Graphics]::FromImage($Bmp)
		$G.Clear([System.Drawing.Color]::Black)
		$G.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
		$G.DrawImage($A, 0, 0, $W, $H); $G.DrawImage($B, $W + 8, 0, $W, $H)
		$G.DrawString("Today's", $Font, [System.Drawing.Brushes]::White, 16, 12)
		$G.DrawString("Rebuilt", $Font, [System.Drawing.Brushes]::White, $W + 24, 12)
		$Dest = Join-Path $Ready "$K\compare\$($_.BaseName).jpg"
		New-Item -ItemType Directory -Force -Path (Split-Path $Dest -Parent) | Out-Null
		$Bmp.Save($Dest, $Codec, $Params)
		$G.Dispose(); $Bmp.Dispose(); $A.Dispose(); $B.Dispose()
		$Pairs++
	}
	Write-Host "  $K : $Pairs before-and-after pictures in $Ready\$K\compare"
}
Write-Host "  ready: $Ready"
if ($Ok) { Write-Host "VEHICLE SHOTS: PASS"; exit 0 } else { Write-Host "VEHICLE SHOTS: FAILED"; exit 1 }
