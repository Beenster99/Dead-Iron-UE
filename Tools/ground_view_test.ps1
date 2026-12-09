# The ground view check (Source/DeadIron/Map/DIGroundViewTest.h, Docs/Map.md "The ground view check"): each
# map played straight in, a camera 18 m over the player looking round in eight directions, and every view's
# depth and base colour judged against the sim's own ground: no holes through the ground (the sky, or ground
# far behind), and a real ground's colours (not dark, not orange). The estate, and the baked level drawing
# the estate's own pack at run time (the way every map a player bakes is drawn).
# Pictures (base colour, holes magenta) in Saved/GroundView. Logs "DI TEST PASS/FAILED groundview..." lines.
# Exit code 0 only if every map passed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\ground_view_test.ps1 -Game "G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.10.0\Windows\DeadIronUE.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\ground_view_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#
# Leave the window alone while it runs (about a minute a map).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[string[]]$Maps = @("Estate", "Baked"),
	[int]$TimeoutMin = 7
)

$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIronUE.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Root = Split-Path $Project -Parent
$Logs = Join-Path $Root "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$Common = @("-windowed", "-ResX=1280", "-ResY=720", "-log", "-nosplash", "-WinX=40", "-WinY=40")

$Ok = $true
$Ran = 0
foreach ($Map in $Maps)
{
	$Log = Join-Path $Logs "groundview_$Map.log"
	Remove-Item -ErrorAction SilentlyContinue $Log
	# The baked level draws the estate's own pack (the map option every made map is played by).
	$Url = if ($Map -eq "Baked") { "/Game/Maps/Baked?DIMap=estate" } else { "/Game/Maps/$Map" }
	$Args = $Pre + @($Url, "-DIGroundViewTest", "-ABSLOG=`"$Log`"") + $Common
	Write-Host "Ground view check on $Map"
	$Proc = Start-Process -FilePath $Exe -ArgumentList $Args -PassThru
	$Deadline = (Get-Date).AddMinutes($TimeoutMin)
	while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline) { Start-Sleep -Seconds 3 }
	if (-not $Proc.HasExited) { Write-Warning "Killing $($Proc.Id) after $TimeoutMin min"; Stop-Process -Id $Proc.Id -Force }
	if (-not (Test-Path $Log)) { Write-Host "$Map : NO LOG ($Log)"; $Ok = $false; continue }
	$Lines = Select-String -Path $Log -Pattern "DI TEST|\[DeadIron\] groundview" | ForEach-Object { $_.Line }
	$Ran++
	Write-Host "== $Map ($Log)"
	$Lines | ForEach-Object { Write-Host "  $_" }
	if (-not ($Lines | Where-Object { $_ -match "DI TEST PASS groundview$" })) { Write-Host "  MISSING: DI TEST PASS groundview"; $Ok = $false }
	if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { $Ok = $false }
}
Write-Host "pictures: Saved\GroundView (the project's, or beside the packaged game's exe)"
if ($Ran -eq 0) { Write-Host "GROUND VIEW TEST: FAILED (no map ran)"; exit 1 }
if ($Ok) { Write-Host "GROUND VIEW TEST: PASS"; exit 0 } else { Write-Host "GROUND VIEW TEST: FAILED" }
exit 1
