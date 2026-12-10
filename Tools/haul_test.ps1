# The Carrier's deck's hands-off check (Docs/Haul.md, Source/DeadIron/Haul/DIHaulTest.h). One copy loads
# the estate on its own, stands a Carrier on clear ground with a dead Ranger behind her, bolts on her
# hydraulic ramps, starts her, lets the ramps down at a touch, puts her winch hook on the Ranger's front
# tow point and winds in: the ramps take the Ranger, she goes up to the headboard and stands on the deck,
# and the ramps fold up with her home. A picture is saved (Saved/Screenshots/.../haul_home.png). Then a
# Sixty low trailer is stood near by and her ramps let down by hand (haul_sixty.png). Exit code 0 only if
# every step passed. About 4 minutes; leave the window alone.
#
#   powershell -ExecutionPolicy Bypass -File Tools\haul_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\haul_test.ps1 -Game <packaged DeadIron.exe>
#
# Needs Tools/vehicles/ue_import_vehicles.py run since the hauling kits' models came in (parts/upg_*.glb).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[int]$TimeoutMin = 17
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIron.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$Log = Join-Path $Logs "haul.log"
Remove-Item -ErrorAction SilentlyContinue $Log

$RunArgs = $Pre + @("/Game/Maps/Estate?DIName=Haul", "-DIHaulTest", "-ABSLOG=`"$Log`"", "-windowed", "-ResX=1280", "-ResY=720", '-ExecCmds="t.MaxFPS 60"', "-log", "-nosplash")
Write-Host "Haul check: the estate, on its own"
$Proc = Start-Process -FilePath $Exe -ArgumentList $RunArgs -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 5 }
if (-not $Proc.HasExited) { Write-Warning "Killing $($Proc.Id) after $TimeoutMin min"; Stop-Process -Id $Proc.Id -Force }

if (-not (Test-Path $Log)) { Write-Host "NO LOG ($Log)"; Write-Host "HAUL TEST: FAILED"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST|haul" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
$Ok = $true
$Expect = @("haul:ramps", "haul:start", "haul:ramps-down", "haul:hook", "haul:taken", "haul:home", "haul:on-deck", "haul:ramps-up", "haul:sixty", "haul:sixty-ramps", "haul:car-hitched", "haul:car-tilt", "haul:car-drive-on", "haul:car-straps", "haul:car-level", "haul:car-tow", "haul:rear-winch", "haul:done")
foreach ($E in $Expect)
{
	if (-not ($Lines | Where-Object { $_ -match ("DI TEST PASS " + [regex]::Escape($E)) })) { Write-Host "  MISSING PASS: $E"; $Ok = $false }
}
if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { $Ok = $false }
$Shots = Get-ChildItem -Recurse -ErrorAction SilentlyContinue (Join-Path (Split-Path $Project -Parent) "Saved\Screenshots") -Filter "haul_*.png"
$Shots | ForEach-Object { Write-Host "  picture: $($_.FullName)" }
if ($Ok) { Write-Host "HAUL TEST: PASS"; exit 0 } else { Write-Host "HAUL TEST: FAILED"; exit 1 }
