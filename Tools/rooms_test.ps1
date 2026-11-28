# The blast and paint rooms' hands-off check (Source/DeadIron/Rooms/DIRoomsTest.h), on one PC: the
# yard, solo, hosting. A rusty panel comes off the truck, is hung in the blast room and blasted to bare
# metal, moved to the paint room, refused grit there, primed and painted. It logs "DI TEST PASS
# rooms:<step>" / "DI TEST FAILED rooms:<step>" lines and quits; this script prints them. Exit code 0
# only if every step passed. Screenshots: Saved/Screenshots/rooms_*.png.
#
#   powershell -ExecutionPolicy Bypass -File Tools\rooms_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\rooms_test.ps1 -Game <packaged DeadIron.exe>
#
# Needs Tools/shed/ue_shed.py (the rooms' walls and fittings) and Tools/rooms/ue_rooms.py (the jets'
# materials) run once in the editor.

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[int]$TimeoutMin = 20
)

$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIron.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game") }
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$Log = Join-Path $Logs "rooms_test.log"
Remove-Item -ErrorAction SilentlyContinue $Log

$Args = $Pre + @("/Game/Maps/Yard?listen?play?DIName=Rooms", "-DIRoomsTest", "-DISeed=3", "-ABSLOG=`"$Log`"",
	"-windowed", "-ResX=1280", "-ResY=720", '-ExecCmds="t.MaxFPS 60"', "-log", "-nosplash")
Write-Host "The yard, blasting and painting a panel"
$Proc = Start-Process -FilePath $Exe -ArgumentList $Args -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline) { Start-Sleep -Seconds 5 }
if (-not $Proc.HasExited) { Write-Warning "Killing $($Proc.Id) after $TimeoutMin min"; Stop-Process -Id $Proc.Id -Force }

$Ok = $true
if (-not (Test-Path $Log)) { Write-Host "NO LOG ($Log)"; Write-Host "ROOMS TEST: FAILED"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|\[DeadIron\] rooms" | ForEach-Object { $_.Line }
Write-Host "== $Log"
$Lines | ForEach-Object { Write-Host "  $_" }
$Expect = @("rooms:found", "rooms:part", "rooms:hung", "rooms:blasted", "rooms:jet", "rooms:dust", "rooms:fps",
	"rooms:moved", "rooms:primed", "rooms:painted", "rooms:done")
foreach ($E in $Expect)
{
	if (-not ($Lines | Where-Object { $_ -match ("DI TEST PASS " + [regex]::Escape($E)) })) { Write-Host "  MISSING PASS: $E"; $Ok = $false }
}
if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { $Ok = $false }
if ($Ok) { Write-Host "ROOMS TEST: PASS"; exit 0 } else { Write-Host "ROOMS TEST: FAILED"; exit 1 }
