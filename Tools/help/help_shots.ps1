# The help's pictures, hands off, on the PC (Docs/Help.md). For each map that has shots in
# Data/Help/shots.json (and is built: Content/Maps/<Map>.umap), runs the game alone on it with
# -DIHelpShots=all: it checks the help (every topic opens on F1's screen), stands a camera for each
# shot, writes Saved/HelpShots/<id>.png and quits (Source/DeadIron/Help/DIHelpShots.h). Then each is
# made a 1280-wide JPEG in Saved/HelpShots/ready/, to go into Data/Help/Shots in the repository.
# Exit code 0 only if every step passed. A window opens for each map: leave it alone, it shuts itself.
#
#   powershell -ExecutionPolicy Bypass -File Tools\help\help_shots.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   ... -Maps Yard            only that map's shots
#   ... -Game <packaged DeadIron.exe>

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) "DeadIron.uproject"),
	[string[]]$Maps = @(),
	[int]$TimeoutMin = 8
)

$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIron.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Root = Split-Path $Project -Parent
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game") }
$Logs = Join-Path $Root "Saved\Logs"
$Out = Join-Path $Root "Saved\HelpShots"
$Ready = Join-Path $Out "ready"
New-Item -ItemType Directory -Force -Path $Logs, $Out, $Ready | Out-Null

$Shots = (Get-Content -Raw (Join-Path $Root "Data\Help\shots.json") | ConvertFrom-Json).shots
if ($Maps.Count -eq 0) { $Maps = @($Shots | ForEach-Object { $_.map } | Select-Object -Unique) }

$Ok = $true
foreach ($Map in $Maps)
{
	$Want = @($Shots | Where-Object { $_.map -eq $Map })
	if ($Want.Count -eq 0) { continue }
	if ($Game -eq "" -and -not (Test-Path (Join-Path $Root "Content\Maps\$Map.umap"))) { Write-Host "== $Map : not built here, its $($Want.Count) shots skipped"; continue }
	$Log = Join-Path $Logs "help_shots_$Map.log"
	Remove-Item -ErrorAction SilentlyContinue $Log
	Write-Host "== $Map : $($Want.Count) shots"
	$RunArgs = $Pre + @("/Game/Maps/$Map", "-DIHelpShots=all", "-ABSLOG=`"$Log`"", "-windowed", "-ResX=1600", "-ResY=900", "-WinX=0", "-WinY=40", "-log", "-nosplash", "-DINoUpnp")
	$P = Start-Process -FilePath $Exe -ArgumentList $RunArgs -PassThru
	if (-not $P.WaitForExit($TimeoutMin * 60 * 1000)) { Write-Warning "Killing $($P.Id) after $TimeoutMin min"; Stop-Process -Id $P.Id -Force; $Ok = $false }
	if (-not (Test-Path $Log)) { Write-Host "  NO LOG ($Log)"; $Ok = $false; continue }
	$Lines = Select-String -Path $Log -Pattern "DI TEST|LogDeadIron: (Warning|Error): Help" | ForEach-Object { $_.Line }
	$Lines | ForEach-Object { Write-Host "  $_" }
	if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { $Ok = $false }
	if (-not ($Lines | Where-Object { $_ -match "DI TEST PASS help:screen" })) { Write-Host "  MISSING PASS: help:screen"; $Ok = $false }
	foreach ($S in $Want) { if (-not ($Lines | Where-Object { $_ -match ("DI TEST PASS helpshot:" + [regex]::Escape($S.id) + " ") })) { Write-Host "  MISSING PASS: helpshot:$($S.id)"; $Ok = $false } }
}

# 1280-wide JPEGs, ready for the repository.
Add-Type -AssemblyName System.Drawing
$Codec = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq "image/jpeg" }
$Params = New-Object System.Drawing.Imaging.EncoderParameters(1)
$Params.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter([System.Drawing.Imaging.Encoder]::Quality, [long]85)
Get-ChildItem -Path $Out -Filter *.png | ForEach-Object {
	$Img = [System.Drawing.Image]::FromFile($_.FullName)
	$W = [Math]::Min(1280, $Img.Width); $H = [int]($Img.Height * $W / $Img.Width)
	$Bmp = New-Object System.Drawing.Bitmap($W, $H)
	$G = [System.Drawing.Graphics]::FromImage($Bmp)
	$G.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
	$G.DrawImage($Img, 0, 0, $W, $H)
	$Dest = Join-Path $Ready ($_.BaseName + ".jpg")
	$Bmp.Save($Dest, $Codec, $Params)
	$G.Dispose(); $Bmp.Dispose(); $Img.Dispose()
	Write-Host ("  ready: {0} ({1:N0} KB)" -f $Dest, ((Get-Item $Dest).Length / 1KB))
}

if ($Ok) { Write-Host "HELP SHOTS: PASS"; exit 0 } else { Write-Host "HELP SHOTS: FAILED"; exit 1 }
