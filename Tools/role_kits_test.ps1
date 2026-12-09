# The ground and workshop kits' hands-off check (vehicle upgrades V5 part C: Docs/VehicleUpgrades.md,
# Source/DeadIron/VehicleUpgrades/DIRoleKitTest.h). One copy loads the estate on its own, orders a box trailer
# and fits her the workshop fit-out: a field press rides in her, a bent wing is laid in it and pumped straight
# there, away from the shed. Then a Drover gets the dozer blade and recovery spade: driven forward with the
# blade down it levels as she goes, and stopped with the spade down its teeth dig in. Exit code 0 only if
# every step passed. About 2 minutes; leave the window alone.
#
#   powershell -ExecutionPolicy Bypass -File Tools\role_kits_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   powershell -ExecutionPolicy Bypass -File Tools\role_kits_test.ps1 -Game <packaged DeadIron.exe>
#
# Needs Tools/vehicles/ue_import_vehicles.py run since the role kits' models came in (parts/upg_*.glb).

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path $PSScriptRoot -Parent) "DeadIron.uproject"),
	[int]$TimeoutMin = 12
)

. (Join-Path $PSScriptRoot "release\failfast.ps1")
$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIron.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }   # (no Live Coding in a test's editor: it holds the DLLs a later compile needs)
$Logs = Join-Path (Split-Path $Project -Parent) "Saved\Logs"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$Log = Join-Path $Logs "rolekit.log"
Remove-Item -ErrorAction SilentlyContinue $Log

$RunArgs = $Pre + @("/Game/Maps/Estate?DIName=RoleKit", "-DIRoleKitTest", "-ABSLOG=`"$Log`"", "-windowed", "-ResX=1280", "-ResY=720", '-ExecCmds="t.MaxFPS 60"', "-log", "-nosplash")
Write-Host "Role kits check: the estate, on its own"
$Proc = Start-Process -FilePath $Exe -ArgumentList $RunArgs -PassThru
$Deadline = (Get-Date).AddMinutes($TimeoutMin)
while (-not $Proc.HasExited -and (Get-Date) -lt $Deadline -and -not (DIFailedLong @($Log))) { Start-Sleep -Seconds 5 }
if (-not $Proc.HasExited) { Write-Warning "Killing $($Proc.Id) after $TimeoutMin min"; Stop-Process -Id $Proc.Id -Force }

if (-not (Test-Path $Log)) { Write-Host "NO LOG ($Log)"; Write-Host "ROLE KITS TEST: FAILED"; exit 1 }
$Lines = Select-String -Path $Log -Pattern "DI TEST" | ForEach-Object { $_.Line }
$Lines | ForEach-Object { Write-Host "  $_" }
$Ok = $true
$Expect = @("rolekit:order", "rolekit:press-rides", "rolekit:press-lay", "rolekit:press-straight", "rolekit:generator", "rolekit:press-off", "rolekit:drover", "rolekit:blade",
	"rolekit:spade", "rolekit:stove", "rolekit:done")
foreach ($E in $Expect)
{
	if (-not ($Lines | Where-Object { $_ -match ("DI TEST PASS " + [regex]::Escape($E)) })) { Write-Host "  MISSING PASS: $E"; $Ok = $false }
}
if ($Lines | Where-Object { $_ -match "DI TEST FAILED" }) { $Ok = $false }
if ($Ok) { Write-Host "ROLE KITS TEST: PASS"; exit 0 } else { Write-Host "ROLE KITS TEST: FAILED"; exit 1 }
