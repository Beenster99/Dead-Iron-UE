# The lighting's reference pictures, hands off, on the PC (lighting plan L0, Docs/Lighting.md "Reference moments").
# Runs the game alone on each map that has moments in Data/Lights/moments.json with -DILightRef=all
# (Source/DeadIron/Lights/DILightRef.h): for each moment its frame rate, the game's picture and the same view
# path traced, and the eye-adjustment walks; then Tools/lights/light_ref_report.py makes the comparison page
# (Saved/LightRef/report/index.html: game | path traced | where the game is too dark or bright, the grit, the walk
# curves) and report.json. Exit code 0 only if every moment passed.
#
#   powershell -ExecutionPolicy Bypass -File Tools\lights\light_ref.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
#   ... -Only noon-yard,walk-in      only these moments
#   ... -NoPath                      the game's pictures and frame rates only (quick: about 8 min)
#   ... -Spp 1024                    path tracer samples per pixel (default 512; 4K about 1-3 min a moment)
#   ... -OffScreen                   -RenderOffScreen (while another thread holds the screen)
#   ... -Tag before-L1               the run's name: pictures kept in Saved\LightRef\runs\<tag> for later comparison
#   ... -Against before-L1           the report also compares with that earlier run
#   ... -ProjectSettings             the project's own render settings (TSR at full size); by default the player's
#                                    saved settings (DLSS, quality), so the frame rates are what is played

param(
	[string]$Game = "",
	[string]$Editor = "",
	[string]$Project = (Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) "DeadIron.uproject"),
	[string]$Only = "",
	[switch]$NoPath,
	[int]$Spp = 512,
	[switch]$OffScreen,
	[int]$ResX = 3840,
	[int]$ResY = 2160,
	[string]$Tag = "",
	[string]$Against = "",
	[string]$Python = "python",
	[switch]$ProjectSettings,
	[switch]$ProfileGpu,
	[switch]$Albedo,
	[switch]$FullScreen,
	[string[]]$Extra = @(),
	[int]$Quality = -1,
	[int]$TimeoutMin = 150
)

$ErrorActionPreference = "Stop"
if ($Game -eq "" -and $Editor -eq "") { Write-Error "Give -Game <DeadIron.exe> or -Editor <UnrealEditor.exe>"; exit 2 }
$Exe = if ($Game -ne "") { $Game } else { $Editor }
if (-not (Test-Path $Exe)) { Write-Error "Nothing at $Exe"; exit 2 }
$Root = Split-Path $Project -Parent
$Pre = if ($Game -ne "") { @() } else { @("`"$Project`"", "-game", "-LiveCoding=0") }
$Saved = if ($Game -ne "") { Join-Path (Split-Path $Game -Parent) "DeadIron\Saved" } else { Join-Path $Root "Saved" }
$Logs = Join-Path $Saved "Logs"
$Out = Join-Path $Saved "LightRef"
if ($Tag -eq "") { $Tag = (Get-Date -Format "yyyyMMdd-HHmm") }
New-Item -ItemType Directory -Force -Path $Logs, $Out | Out-Null
Get-ChildItem $Out -File -ErrorAction SilentlyContinue | Remove-Item -Force

$Moments = (Get-Content -Raw (Join-Path $Root "Data\Lights\moments.json") | ConvertFrom-Json).moments
$Maps = @($Moments | ForEach-Object { $_.map } | Select-Object -Unique)
$Want = if ($Only -ne "") { $Only } else { "all" }

$Ok = $true
foreach ($Map in $Maps)
{
	$Here = @($Moments | Where-Object { $_.map -eq $Map -and ($Only -eq "" -or ($Only -split ",") -contains $_.id) })
	if ($Here.Count -eq 0) { continue }
	$Log = Join-Path $Logs "light_ref_$Map.log"
	Remove-Item -ErrorAction SilentlyContinue $Log
	Write-Host "== $Map : $($Here.Count) moments"
	$RunArgs = $Pre + @("/Game/Maps/$Map", "-DILightRef=$Want", "-DILightRefSpp=$Spp", "-ABSLOG=`"$Log`"", "-windowed", "-ResX=$ResX", "-ResY=$ResY", "-WinX=0", "-WinY=0", "-nosplash", "-DINoUpnp", "-unattended")
	# (-FullScreen: the window takes the screen and the focus, as a player has it; DLSS frame generation only runs then)
	if ($FullScreen) { $RunArgs = @($RunArgs | Where-Object { $_ -ne "-windowed" }) + "-fullscreen" }
	# (19 Dec) No lightning in references: a random flash made storm moments differ 4x between identical runs.
	$RunArgs += "-DINoLightning"
	# (19 Dec) and one weather seed, so the weather (fronts, showers, cover) is the same in every run.
	$RunArgs += "-DIWeatherSeed=1"
	if ($NoPath) { $RunArgs += "-DILightRefNoPath" }
	if ($ProfileGpu) { $RunArgs += "-DILightRefProfile" }
	if ($Albedo) { $RunArgs += "-DILightRefAlbedo" }
	if ($Quality -ge 0) { $RunArgs += "-DIQuality=$Quality" }
	# (-Extra: more of the game's own arguments, e.g. log categories for a diagnosis)
	$RunArgs += $Extra
	if (-not $ProjectSettings) { $RunArgs += "-DISettings" }
	if ($OffScreen) { $RunArgs += "-RenderOffScreen" } else { $RunArgs += "-log" }
	$P = Start-Process -FilePath $Exe -ArgumentList $RunArgs -PassThru
	if (-not $P.WaitForExit($TimeoutMin * 60 * 1000)) { Write-Warning "Killing $($P.Id) after $TimeoutMin min"; Stop-Process -Id $P.Id -Force; $Ok = $false }
	if (-not (Test-Path $Log)) { Write-Host "  NO LOG ($Log)"; $Ok = $false; continue }
	$Lines = Select-String -Path $Log -Pattern "DI TEST|Failed to compile Material" | ForEach-Object { $_.Line }
	$Lines | ForEach-Object { Write-Host "  $_" }
	if ($Lines | Where-Object { $_ -match "DI TEST FAILED|Failed to compile Material" }) { $Ok = $false }
	foreach ($M in $Here) { if (-not ($Lines | Where-Object { $_ -match ("DI TEST PASS lightref:" + [regex]::Escape($M.id) + " ") })) { Write-Host "  MISSING PASS: lightref:$($M.id)"; $Ok = $false } }
}

# Kept by its tag, for later runs to compare against.
$Keep = Join-Path $Out "runs\$Tag"
New-Item -ItemType Directory -Force -Path $Keep | Out-Null
Get-ChildItem $Out -File | Copy-Item -Destination $Keep -Force
$RepArgs = @("-I", (Join-Path $PSScriptRoot "light_ref_report.py"), "--dir", $Keep, "--out", (Join-Path $Keep "report"))
if ($Against -ne "") { $RepArgs += @("--against", (Join-Path $Out "runs\$Against")) }
& $Python @RepArgs
if ($LASTEXITCODE -ne 0) { Write-Host "REPORT FAILED (needs numpy and Pillow: $Python -m pip install --user numpy pillow)"; $Ok = $false }
Write-Host "Pictures and report: $Keep"
if ($Ok) { Write-Host "LIGHT REF PASS"; exit 0 } else { Write-Host "LIGHT REF FAILED"; exit 1 }
