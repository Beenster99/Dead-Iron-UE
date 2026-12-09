# The front end's hands-off check (UI/DIMenus.h, Docs/Menus.md), on one PC, in two runs of the game:
#
#  1. From the title: every Settings page, each of its rows stepped on and back (every setting's apply
#     runs), a key rebound, the Gameplay page set (start date 8 September, 12:00, a one-hour day, fog),
#     the help opened and shut, then Start Solo > New Game on the estate. In the game it checks the
#     weather took all four, changes the weather from the Esc menu (thunderstorm), and saves.
#     Before saving it orders a second truck at the shed and marks one (fuel, battery, a tyre, a cap, rust).
#  2. Start Solo > Load Game > Game 1: checks the weather, the clock's speed and the date came back
#     from the save, both trucks are back and the marked one still has its marks (Vehicle/DITruckSaves),
#     returns to the title through the Esc menu and deletes the game.
#
# The check's settings and keys are never written over the player's, and its games are its own slots
# (DITest_<n>). Each run logs "title: ..." lines and "DI TEST PASS title" / "DI TEST FAILED title ...".
# Exit code 0 only if both runs passed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\menu_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#
# Needs the estate built (Tools/map/ue_build_estate.py) and, for the sky, Tools/ue_build_weather.py.

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[int]$TimeoutMin = 8
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIron.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$Common = @("-windowed", "-ResX=1280", "-ResY=720", "-log", "-nosplash")

$Run1 = @(
	"wipe", "still",
	# Make a Map while baking (bake.py's lines fed in, no Python): the bars drawn apart and inside the panel,
	# never remade (0.9.0 flickered and drew every row on top of each other), and moving on.
	"makemap", "bakestart", "wait:1", "bakecheck", "bakefeed", "wait:1", "bakecheck", "bakefeed", "wait:1", "bakecheck",
	"bakedone", "wait:1", "expect:page=MAKE_A_MAP", "back",
	"settings", "expect:page=SETTINGS", "still",
	"graphics", "still", "sweep",
	"set:Draw_distance=-4", "expect:cvar=di.FoliageCull/0.80", "expect:cvar=di.TreeNearScale/0.80", "expect:cvar=r.ViewDistanceScale/0.80",
	"set:Draw_distance=+4", "expect:cvar=di.FoliageCull/1.00", "back",
	"sound", "sweep", "back",
	"controller", "sweep",
	"keys", "still", "bind:Drop=J", "expect:key=Drop/J", "bind:Jump=pad:LB+Gamepad_FaceButton_Top", "expect:pad=Jump/LB_+_Y", "expect:pad=Starter/LB_+_A", "back",
	"padcheck", "back", "back",
	"profile", "back",
	"gameplay", "set:Start_date=+1", "set:Start_time=+4", "set:Day_length=-1", "set:Weather=+8", "back",
	"back",
	"help", "wait:3", "closehelp",
	"solo", "map:Estate", "new", "wait:30",
	"expect:playing=yes", "expect:weather=fog", "expect:timescale=0.0625", "expect:date=8_September_2026", "expect:clock=12",
	# (0.13.0: "continuing an existing game deletes my trucks") A second truck ordered at the shed beside the start's,
	# and marks a new game never has put on one (fuel, battery, a tyre, its radiator cap, a part's rust).
	"order:ranger", "wait:5", "marktruck",
	"pause", "settings", "debug", "maxmoney", "maxrep", "expect:purse=1000000", "expect:tier=5", "back",
	"gameplay", "set:Weather=-1", "back", "back", "save", "expect:saves=1", "resume", "wait:3",
	"expect:weather=heavy",
	"quit") -join ","
$Run2 = @(
	"expect:saves=1",
	"solo", "load:1", "wait:30",
	"expect:playing=yes", "expect:weather=heavy", "expect:timescale=0.0625", "expect:date=8_September_2026", "expect:purse=1000000", "expect:tier=5",
	# Both trucks back, the start's and the ordered one (no third: the level's own start truck gives way to the
	# save's), and the marked one with its marks.
	"expect:trucks=2", "expect:marked=yes",
	"pause", "totitle", "wait:30",
	"solo", "delete:1", "yes", "expect:saves=0",
	"quit") -join ","

$Ok = $true
function RunOnce([string]$Name, [string]$Steps)
{
	$Log = Join-Path $Logs "menu_$Name.log"
	Remove-Item -ErrorAction SilentlyContinue $Log
	Write-Host "Run $Name : $Steps"
	$Args = $Pre + @("/Game/Maps/Estate", "-DITitleTest=$Steps", "-ABSLOG=`"$Log`"", "-WinX=40", "-WinY=40") + $Common
	$Proc = Start-Process -FilePath $Exe -ArgumentList $Args -PassThru
	$Deadline = (Get-Date).AddMinutes($TimeoutMin)
	while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 3 }
	if (-not $Proc.HasExited) { Write-Warning "Killing $($Proc.Id) after $TimeoutMin min"; Stop-Process -Id $Proc.Id -Force }
	if (-not (Test-Path $Log)) { Write-Host "$Name : NO LOG ($Log)"; $script:Ok = $false; return }
	$Lines = Select-String -Path $Log -Pattern "DI TEST|title: (page|expect|step|swept|test|ordered|marked)|\[DeadIron\] (saves|settings: gameplay|weather: (clock|restored|now))" | ForEach-Object { $_.Line }
	Write-Host "== $Name ($Log)"
	$Lines | ForEach-Object { Write-Host "  $_" }
	if (-not ($Lines | Where-Object { $_ -match "DI TEST PASS title" })) { Write-Host "  MISSING: DI TEST PASS title"; $script:Ok = $false }
	if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { $script:Ok = $false }
}
RunOnce "1" $Run1
RunOnce "2" $Run2
if ($Ok) { Write-Host "MENU TEST: PASS"; exit 0 } else { Write-Host "MENU TEST: FAILED"; exit 1 }
