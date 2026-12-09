# The help's pictures, hands off, on the PC (Docs/Help.md). For each map that has shots in
# Data/Help/shots.json (and is built: Content/Maps/<Map>.umap), runs the game alone on it with
# -DIHelpShots=all: it checks the help (every topic opens on F1's screen), stands a camera for each
# shot, writes Saved/HelpShots/<id>.png and quits (Source/DeadIron/Help/DIHelpShots.h). Then each is
# made a 1280-wide JPEG in Saved/HelpShots/ready/, to go into Data/Help/Shots in the repository.
# Shots with a "light" or "tint" are also checks (the light test, Docs/Weather.md "Light check"): the
# picture's brightness must be in range and not burnt out ("light"), or a box of it must show a colour
# ("tint": a hand tool's paint, not white). Each prints LIGHT PASS/FAILED; check-only shots ("check":
# true) make no JPEG.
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
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
# A packaged game writes under its own folder (Windows\DeadIron\Saved); the editor's under the project's. (0.11.0
# ran it with -Game and then judged the project's old pictures from 0.10.0.)
$Saved = if ($Game -ne "") { Join-Path (Split-Path $Game -Parent) "DeadIron\Saved" } else { Join-Path $Root "Saved" }
$Logs = Join-Path $Saved "Logs"
$Out = Join-Path $Saved "HelpShots"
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

Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @"
using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
public static class DILight
{
	// Over the box (fractions of the picture): mean luminance (0..1, sRGB-weighted), the share of pixels
	// burnt out (luminance over 0.94), and the share whose hue is within [hueLo, hueHi] degrees with
	// saturation over satMin (a hue range with hueLo > hueHi wraps through red).
	public static double[] Measure(string path, double x0, double y0, double x1, double y1, double hueLo, double hueHi, double satMin)
	{
		using (Bitmap b = new Bitmap(path))
		{
			Rectangle r = new Rectangle(0, 0, b.Width, b.Height);
			BitmapData d = b.LockBits(r, ImageLockMode.ReadOnly, PixelFormat.Format24bppRgb);
			byte[] px = new byte[d.Stride * d.Height];
			Marshal.Copy(d.Scan0, px, 0, px.Length);
			b.UnlockBits(d);
			int X0 = (int)(x0 * b.Width), X1 = (int)(x1 * b.Width), Y0 = (int)(y0 * b.Height), Y1 = (int)(y1 * b.Height);
			double sum = 0; long n = 0, clip = 0, hue = 0;
			for (int y = Y0; y < Y1; y += 2)
				for (int x = X0; x < X1; x += 2)
				{
					int i = y * d.Stride + x * 3;
					double B = px[i] / 255.0, G = px[i + 1] / 255.0, R = px[i + 2] / 255.0;
					double L = 0.2126 * R + 0.7152 * G + 0.0722 * B;
					sum += L; n++;
					if (L > 0.94) clip++;
					double mx = Math.Max(R, Math.Max(G, B)), mn = Math.Min(R, Math.Min(G, B));
					if (mx < 0.12 || mx - mn < satMin * mx) continue;
					double h;
					if (mx == R) h = 60.0 * (((G - B) / (mx - mn) + 6.0) % 6.0);
					else if (mx == G) h = 60.0 * ((B - R) / (mx - mn) + 2.0);
					else h = 60.0 * ((R - G) / (mx - mn) + 4.0);
					bool inside = hueLo <= hueHi ? (h >= hueLo && h <= hueHi) : (h >= hueLo || h <= hueHi);
					if (inside) hue++;
				}
			if (n == 0) return new double[] { 0, 0, 0 };
			return new double[] { sum / n, (double)clip / n, (double)hue / n };
		}
	}
}
"@

# The light checks: brightness in range, little burnt out; a tool's colour where it is held.
foreach ($S in @($Shots | Where-Object { $_.light -or $_.tint }))
{
	if ($Maps -notcontains $S.map) { continue }
	if ($Game -eq "" -and -not (Test-Path (Join-Path $Root "Content\Maps\$($S.map).umap"))) { continue }
	$Png = Join-Path $Out ($S.id + ".png")
	if (-not (Test-Path $Png)) { Write-Host "  LIGHT FAILED $($S.id): no picture"; $Ok = $false; continue }
	if ($S.light)
	{
		# Over the whole picture, or a "box" of it; "clip_min": at least that share must be burnt out (a lamp
		# that should glare, e.g. the shed's lit roof lamps from under them).
		$Bx = if ($S.light.box) { $S.light.box } else { @(0, 0, 1, 1) }
		$M = [DILight]::Measure($Png, $Bx[0], $Bx[1], $Bx[2], $Bx[3], 0, 0, 1)
		$Why = @()
		if ($null -ne $S.light.clip_min -and $M[1] -lt $S.light.clip_min) { $Why += ("{0:P1} burnt out (least {1:P0}): not glowing" -f $M[1], $S.light.clip_min) }
		if ($M[0] -gt $S.light.mean_max) { $Why += ("too bright (mean {0:N2} > {1})" -f $M[0], $S.light.mean_max) }
		if ($M[0] -lt $S.light.mean_min) { $Why += ("too dark (mean {0:N2} < {1})" -f $M[0], $S.light.mean_min) }
		if ($M[1] -gt $S.light.clip_max) { $Why += ("{0:P0} burnt out (most {1:P0})" -f $M[1], $S.light.clip_max) }
		$Line = ("{0}: mean {1:N2}, {2:P1} burnt out" -f $S.id, $M[0], $M[1])
		if ($Why.Count -eq 0) { Write-Host "  LIGHT PASS $Line" } else { Write-Host "  LIGHT FAILED $Line : $($Why -join '; ')"; $Ok = $false }
	}
	if ($S.tint)
	{
		$Bx = $S.tint.box
		$M = [DILight]::Measure($Png, $Bx[0], $Bx[1], $Bx[2], $Bx[3], $S.tint.hue[0], $S.tint.hue[1], $S.tint.sat_min)
		$Line = ("{0}: {1:P1} of the box is {2} (needs {3:P1}), mean {4:N2}" -f $S.id, $M[2], $S.tint.name, $S.tint.share_min, $M[0])
		if ($M[2] -ge $S.tint.share_min) { Write-Host "  LIGHT PASS $Line" } else { Write-Host "  LIGHT FAILED $Line"; $Ok = $false }
	}
}

# 1280-wide JPEGs, ready for the repository (not the check-only shots').
$CheckOnly = @($Shots | Where-Object { $_.check } | ForEach-Object { $_.id })
$Codec = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq "image/jpeg" }
$Params = New-Object System.Drawing.Imaging.EncoderParameters(1)
$Params.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter([System.Drawing.Imaging.Encoder]::Quality, [long]85)
Get-ChildItem -Path $Out -Filter *.png | Where-Object { $CheckOnly -notcontains $_.BaseName } | ForEach-Object {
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
