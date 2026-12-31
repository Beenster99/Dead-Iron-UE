#include "Game/DISettings.h"

#include "DeadIron.h"
#include "Front/FrontRules.h"
#include "Lights/DIGlare.h"
#include "Lights/DILumenQuality.h"
#include "Net/DISession.h"
#include "Weather/DIWeather.h"
#include "Weather/DIWeatherFx.h"

#include "AudioDevice.h"
#include "AudioDeviceManager.h"
#include "Components/AudioComponent.h"
#include "Components/ShapeComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameUserSettings.h"
#include "GenericPlatform/GenericApplication.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Containers/Ticker.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Scalability.h"
#include "RHIGlobals.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "UObject/UObjectIterator.h"

#include <algorithm>
#include "Widgets/SWindow.h"

namespace DISettingsDetail
{
const TCHAR* Section = TEXT("DeadIron.Settings");
// The settings file's format: 2 from 0.2.1 (the truck found healthy by default), 3 when the day became
// 24 real hours by default (a file older than that still on Dead Iron's 30 minutes takes the new default),
// 4 when DLSS (with ray reconstruction) became the default upscaler and Reflex the player's to turn on.
constexpr int32 FormatVersion = 5;

void SetCVar(const TCHAR* Name, float Value, EConsoleVariableFlags By = ECVF_SetByGameSetting)
{
	if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name)) V->Set(Value, By);
}
void SetCVar(const TCHAR* Name, int32 Value, EConsoleVariableFlags By = ECVF_SetByGameSetting)
{
	if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name)) V->Set(Value, By);
}
// A setting that either changes a console variable or leaves it as the game started with it: the
// starting value is kept the first time, to put back (Torque Shed's).
void SetCVarDefault(const TCHAR* Name, bool bChange, const FString& Value)
{
	static TMap<FString, FString> Started;
	IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name);
	if (!V) return;
	const FString* Was = Started.Find(Name);
	if (!Was) Was = &Started.Add(Name, V->GetString());
	if (bChange) V->Set(*Value, ECVF_SetByGameSetting);
	else if (V->GetString() != *Was) V->Set(**Was, ECVF_SetByGameSetting);
}

template <typename T> void Clamp(T& V, T Lo, T Hi) { V = FMath::Clamp(V, Lo, Hi); }

// Save's writers, one per kind of field (Load reads with GConfig's own GetInt / GetBool / ...).
void PutInt(const TCHAR* Key, int32 V, const FString& Ini) { GConfig->SetInt(Section, Key, V, Ini); }
void PutBool(const TCHAR* Key, bool V, const FString& Ini) { GConfig->SetBool(Section, Key, V, Ini); }
void PutFloat(const TCHAR* Key, float V, const FString& Ini) { GConfig->SetFloat(Section, Key, V, Ini); }
void PutString(const TCHAR* Key, const FString& V, const FString& Ini) { GConfig->SetString(Section, Key, *V, Ini); }
} // namespace DISettingsDetail

using namespace DISettingsDetail;

int32 FDISettings::Applied = 0;

FDISettings& FDISettings::Get()
{
	static FDISettings S;
	if (!S.bLoaded) S.Load();
	return S;
}

bool FDISettings::AppliesThisRun()
{
	return !UDISession::IsTestRun() || FParse::Param(FCommandLine::Get(), TEXT("DISettings")) || IsMenuTest();
}

bool FDISettings::IsMenuTest()
{
	static const bool bTest = [] {
		FString Steps;
		return FParse::Value(FCommandLine::Get(), TEXT("DITitleTest="), Steps, false);
	}();
	return bTest;
}

// Each field and its ini key, once, for both Load and Save.
#define DI_SETTINGS_FIELDS(X) \
	X(Int, Quality) X(Bool, bPerformance) X(Int, WindowMode) X(Int, Monitor) X(Int, Upscaler) X(Int, UpscaleMode) X(Bool, bHold60) \
	X(Int, FrameCap) X(Bool, bVSync) X(Bool, bFrameGen) X(Bool, bReflex) X(Bool, bRayRecon) X(Float, Brightness) X(Float, Sharpness) X(Int, AntiAliasing) \
	X(Int, Shadows) X(Int, Textures) X(Int, GlobalIllumination) X(Int, Reflections) X(Int, Effects) X(Int, Foliage) X(Int, PostProcess) \
	X(Int, Shading) X(Int, Anisotropy) X(Float, DrawDistance) X(Int, Fog) X(Int, Clouds) X(Int, RainSnow) X(Bool, bAmbientOcclusion) X(Bool, bCharacterShadows) X(Bool, bScannedPlants) \
	X(Float, Bloom) X(Float, FilmGrain) X(Float, Vignette) X(Bool, bMotionBlur) X(Bool, bDepthOfField) X(Bool, bLensFlares) X(Bool, bLightGlare) \
	X(Bool, bChromaticAberration) X(Bool, bHdr) X(Bool, bFpsCounter) X(Float, Fov) X(Float, HeadMotion) X(Float, CameraShake) \
	X(Float, Master) X(Float, Engine) X(Float, Sfx) X(Float, Ambience) X(Float, Radio) X(Int, EngineSounds) \
	X(Int, StartYear) X(Int, StartDay) X(Float, StartHour) X(Bool, bDayNight) X(Int, DayLength) X(String, Weather) X(String, Economy) X(Bool, bShowPrompts) X(Int, ClutchMode) X(Float, BikeAssist) \
	X(Float, MouseLook) X(Float, PadLook) X(Bool, bInvertLook) X(Float, SteerDeadZone) X(Float, SteerResponse) X(Int, DrivingView) \
	X(String, Name) X(Int, Colour)

void FDISettings::Load()
{
	bLoaded = true;
	if (!GConfig) return;
	const FString& Ini = GGameUserSettingsIni;
	GConfig->GetBool(Section, TEXT("Saved"), bSaved, Ini);
	int32 WasVersion = 0;
	GConfig->GetInt(Section, TEXT("Version"), WasVersion, Ini);
#define DI_LOAD(Kind, Field) GConfig->Get##Kind(Section, TEXT(#Field), Field, Ini);
	DI_SETTINGS_FIELDS(DI_LOAD)
#undef DI_LOAD
	GConfig->GetInt(Section, TEXT("ResX"), Resolution.X, Ini);
	GConfig->GetInt(Section, TEXT("ResY"), Resolution.Y, Ini);
	// The name the title's box kept before Settings > Profile had it.
	if (Name.IsEmpty()) GConfig->GetString(TEXT("DeadIronCoop"), TEXT("PlayerName"), Name, Ini);
	Clamp(Quality, 0, 4);
	Clamp(WindowMode, 0, 2);
	Clamp(Upscaler, 0, 1);
	// (a test run can try another preset without touching the saved settings: -DIQuality=0..4, with -DISettings)
	FParse::Value(FCommandLine::Get(), TEXT("DIQuality="), Quality);
	// (and another screen: -DIResX=3840 -DIResY=2160 -DIWindowMode=0..2, the play check's 4K: Game/DIPlayTest.h)
	FParse::Value(FCommandLine::Get(), TEXT("DIResX="), Resolution.X);
	FParse::Value(FCommandLine::Get(), TEXT("DIResY="), Resolution.Y);
	FParse::Value(FCommandLine::Get(), TEXT("DIWindowMode="), WindowMode);
	Clamp(WindowMode, 0, 2);
	// Mirror the editor road test without relying on Shipping console or ini overrides.
	const bool bKTM4K = (FParse::Param(FCommandLine::Get(), TEXT("DIKTMProfile")) && FParse::Param(FCommandLine::Get(), TEXT("DIKTM4K")))
		|| FParse::Param(FCommandLine::Get(), TEXT("DIStormBench"));
	if (bKTM4K)
	{
		DrivingView = 1;
		Upscaler = UpscaleMode = 1;
		bRayRecon = bFrameGen = true;
		bHold60 = bPerformance = false;
		DrawDistance = 2.f;
	}
	if (bKTM4K || FParse::Param(FCommandLine::Get(), TEXT("DIGraphicsTrial")))
		SetCVar(TEXT("r.RayTracing.ResidentGeometryMemoryPoolSizeInMB"), 2048, ECVF_SetByCode);
	Clamp(UpscaleMode, 0, 4);
	Clamp(FrameCap, 0, 1000);
	Clamp(Brightness, 0.5f, 1.5f);
	Clamp(Sharpness, 0.0f, 1.0f);
	Clamp(AntiAliasing, 0, 3);
	for (int32* G : {&Shadows, &Textures, &GlobalIllumination, &Reflections, &Effects, &Foliage, &PostProcess, &Shading, &Anisotropy, &Clouds, &RainSnow}) Clamp(*G, -1, 4);
	Clamp(Fog, -1, 2);
	Clamp(DrawDistance, 0.5f, 2.0f);
	for (float* V : {&Bloom, &FilmGrain, &Vignette}) Clamp(*V, 0.0f, 2.0f);
	Clamp(Fov, 60.0f, 120.0f);
	Clamp(HeadMotion, 0.0f, 1.0f);
	Clamp(CameraShake, 0.0f, 1.0f);
	for (float* V : {&Master, &Engine, &Sfx, &Ambience, &Radio}) Clamp(*V, 0.0f, 1.0f);
	EngineSounds = FMath::Clamp(EngineSounds, 0, 1);
	if (StartYear < 1900 || StartYear > 2200) StartYear = 0;
	if (StartYear == 0) StartDay = 0;
	Clamp(StartDay, 0, DeadIronFront::IsLeap(StartYear) ? 366 : 365);
	StartHour = StartHour < 0.0f ? -1.0f : FMath::Fmod(StartHour, 24.0f);
	if (std::find(DeadIronFront::DayLengths().begin(), DeadIronFront::DayLengths().end(), DayLength) == DeadIronFront::DayLengths().end())
		DayLength = DeadIronFront::DefaultDayMinutes;
	if (WasVersion < 3 && DayLength == DeadIronFront::DeadIronDayMinutes) DayLength = DeadIronFront::DefaultDayMinutes;
	if (bSaved && WasVersion < 4)
	{
		// Before 4 no build had NVIDIA's plugin, so TSR was never a choice: the new defaults.
		Upscaler = 1;
		bReflex = false;
		bRayRecon = true;
	}
	{
		// (lighting plan L2, 18 Dec) Frame generation on by default: the person's rule, "if 60 fps can't hold at 4K, turn
		// frame generation on first", and DLSS-RR at 4K costs 13-15 ms of GPU before frame generation (dynamic resolution
		// was pulling it to 50%). Saved settings from before get it once (its own key: the settings version is shared).
		bool bFrameGenDefaulted = false;
		GConfig->GetBool(Section, TEXT("FrameGenDefaulted"), bFrameGenDefaulted, Ini);
		if (bSaved && !bFrameGenDefaulted) bFrameGen = true;
	}
	// [L5] Before 5 the default was Dead Iron's made-up weather; now the place's real weather is (the person,
	// 17 Dec 2026: "The settings in the menu need to be more realistic or we use live weather").
	if (bSaved && WasVersion < 5 && Weather == TEXT("changing")) Weather = TEXT("real");
	Weather = UTF8_TO_TCHAR(DeadIronFront::WeatherPresets()[DeadIronFront::WeatherPresetIndex(TCHAR_TO_UTF8(*Weather))].Key);
	Clamp(MouseLook, 0.1f, 10.0f);
	Clamp(PadLook, 0.25f, 3.0f);
	Clamp(SteerDeadZone, 0.02f, 0.4f);
	Clamp(SteerResponse, 0.5f, 2.0f);
	Clamp(Colour, -1, ColourNames().Num() - 1);
	Name = Name.TrimStartAndEnd().Left(20);
}

void FDISettings::Save()
{
	if (!GConfig || IsMenuTest()) return;
	// A test run's own preset or screen (-DIQuality=, -DIResX= ...) is never saved over the player's.
	{
		const TCHAR* Cmd = FCommandLine::Get();
		for (const TCHAR* Key : {TEXT("DIQuality="), TEXT("DIResX="), TEXT("DIResY="), TEXT("DIWindowMode=")})
			if (FCString::Strifind(Cmd, Key)) return;
	}
	const FString& Ini = GGameUserSettingsIni;
	bSaved = true;
	GConfig->SetBool(Section, TEXT("Saved"), true, Ini);
#define DI_SAVE(Kind, Field) Put##Kind(TEXT(#Field), Field, Ini);
	DI_SETTINGS_FIELDS(DI_SAVE)
#undef DI_SAVE
	GConfig->SetInt(Section, TEXT("ResX"), Resolution.X, Ini);
	GConfig->SetInt(Section, TEXT("ResY"), Resolution.Y, Ini);
	GConfig->SetInt(Section, TEXT("Version"), FormatVersion, Ini);
	GConfig->SetBool(Section, TEXT("FrameGenDefaulted"), true, Ini);
	GConfig->Flush(false, Ini);
}

float FDISettings::ScreenPercent(int32 Mode)
{
	static const float Pct[5] = {100.0f, 66.7f, 58.0f, 50.0f, 33.3f};
	return Pct[FMath::Clamp(Mode, 0, 4)];
}

bool FDISettings::HdrAvailable()
{
	const UGameUserSettings* G = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	return G && G->SupportsHDRDisplayOutput();
}

bool FDISettings::HasFrameGen()
{
	return IConsoleManager::Get().FindConsoleVariable(TEXT("r.Streamline.DLSSG.Enable")) != nullptr;
}

bool FDISettings::HasReflex()
{
	return IConsoleManager::Get().FindConsoleVariable(TEXT("t.Streamline.Reflex.Enable")) != nullptr;
}

bool FDISettings::HasRayRecon()
{
	return HasDlss() && IConsoleManager::Get().FindConsoleVariable(TEXT("r.NGX.DLSS.DenoiserMode")) != nullptr;
}

bool FDISettings::HasDlss()
{
	// NVIDIA's DLSS plugin registers this when it's in the build and the card can (late, at
	// PostEngineInit): asked every frame by the menus, so looked for again at most every 2 s.
	static bool bFound = false;
	static double NextLook = 0.0;
	if (bFound) return true;
	const double Now = FPlatformTime::Seconds();
	if (Now < NextLook) return false;
	NextLook = Now + 2.0;
	bFound = IConsoleManager::Get().FindConsoleVariable(TEXT("r.NGX.DLSS.Enable")) != nullptr;
	return bFound;
}

FVector FDISettings::LookScale(bool bPad) const
{
	// A test run looks as the game ships (as Apply keeps the project's own), so the player's saved Invert
	// look and speeds on the test PC can't turn the pad check's look steps round.
	static const FDISettings Shipped;
	const FDISettings& S = AppliesThisRun() ? *this : Shipped;
	const float K = bPad ? S.PadLook : S.MouseLook;
	return FVector(K, S.bInvertLook ? -K : K, 1.0f);
}

void FDISettings::Apply(UWorld* InWorld) const
{
	if (!AppliesThisRun())
	{
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] settings: a test run keeps the project's own (add -DISettings to use the player's)"));
		return;
	}
	++Applied;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] settings: applying preset %d%s, %s at %.1f%%, frame generation %s, hold 60 %d, AA %d, fov %.0f, volumes %.2f/%.2f/%.2f/%.2f"),
		Quality, bPerformance ? TEXT(" (Performance)") : TEXT(""), Upscaler == 1 && HasDlss() ? (bRayRecon && HasRayRecon() ? TEXT("DLSS-RR") : TEXT("DLSS")) : TEXT("TSR"), ScreenPercent(UpscaleMode),
		bFrameGen ? (HasFrameGen() ? TEXT("on") : TEXT("asked, not available")) : TEXT("off"), bHold60 ? 1 : 0, AntiAliasing, Fov, Master, Engine, Sfx, Ambience);
	UGameUserSettings* G = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (G && IsMenuTest())
	{
		// The check: the quality groups only (nothing saved, the window left alone).
		G->SetOverallScalabilityLevel(Quality);
		G->SetShadowQuality(Shadows < 0 ? Quality : Shadows);
		G->SetGlobalIlluminationQuality(GlobalIllumination < 0 ? Quality : GlobalIllumination);
		G->SetFoliageQuality(Foliage < 0 ? Quality : Foliage);
		G->ApplyNonResolutionSettings();
		G = nullptr;
	}
	if (G)
	{
		MoveToMonitor(Monitor);
		G->SetOverallScalabilityLevel(Quality);
		G->SetShadowQuality(Shadows < 0 ? Quality : Shadows);
		G->SetTextureQuality(Textures < 0 ? Quality : Textures);
		G->SetGlobalIlluminationQuality(GlobalIllumination < 0 ? Quality : GlobalIllumination);
		G->SetReflectionQuality(Reflections < 0 ? Quality : Reflections);
		G->SetVisualEffectQuality(Effects < 0 ? Quality : Effects);
		{
			// The falling rain and snow's share of drops (ADIWeatherFx), by its own level or the effects'.
			static const float Shares[5] = {0.25f, 0.5f, 0.75f, 1.0f, 1.0f};
			const int32 L = RainSnow >= 0 ? RainSnow : (Effects < 0 ? Quality : Effects);
			ADIWeatherFx::SetQuality(Shares[FMath::Clamp(L, 0, 4)]);
		}
		G->SetFoliageQuality(Foliage < 0 ? Quality : Foliage);
		G->SetPostProcessingQuality(PostProcess < 0 ? Quality : PostProcess);
		G->SetShadingQuality(Shading < 0 ? Quality : Shading);
		const EWindowMode::Type Mode = WindowMode == 0 ? EWindowMode::Fullscreen : WindowMode == 1 ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed;
		const FIntPoint Res = (Resolution.X > 0 && Resolution.Y > 0) ? Resolution : G->GetDesktopResolution();
		// Only remake the window (and its swap chain) when its mode or size really changes: Torque Shed had
		// one- to two-second hitches each time the settings were applied before it kept it.
		const bool bWindowChanges = G->GetFullscreenMode() != Mode || G->GetScreenResolution() != Res || G->IsVSyncEnabled() != bVSync;
		G->SetFullscreenMode(Mode);
		G->SetScreenResolution(Res);
		G->SetFrameRateLimit((float)FrameCap);
		G->SetVSyncEnabled(bVSync);
		G->SetDynamicResolutionEnabled(bHold60);
		if (bWindowChanges) G->ApplySettings(false);
		else
		{
			G->ApplyNonResolutionSettings();
			G->SaveSettings();
		}
		Scalability::SetQualityLevels(Scalability::GetQualityLevels(), true);
		if (bPerformance)
		{
			// High without Lumen where it costs most (GI and reflections at Medium turn Lumen off).
			Scalability::FQualityLevels Q = Scalability::GetQualityLevels();
			if (GlobalIllumination < 0) Q.GlobalIlluminationQuality = 1;
			if (Reflections < 0) Q.ReflectionQuality = 1;
			if (Foliage < 0) Q.FoliageQuality = 1;
			Scalability::SetQualityLevels(Q, true);
		}
		if (G->SupportsHDRDisplayOutput() && G->IsHDREnabled() != bHdr) G->EnableHDRDisplayOutput(bHdr);
	}
	const bool bDlss = Upscaler == 1 && HasDlss();
#if WITH_EDITOR
	// Only the standalone uncooked game. World Partition can otherwise stop a frame
	// to finish a distant mesh. Keep the synchronous collision guard around every pawn.
	if (FParse::Param(FCommandLine::Get(), TEXT("game")) && !GIsEditor && !IsRunningCommandlet())
	{
		SetCVar(TEXT("Editor.AsyncStaticMeshPlayInEditorDistance"), 32.f);
		SetCVar(TEXT("Editor.AsyncStaticMeshPlayInEditorMode"), 2);
	}
#endif
	// 4K Epic, fixed DLSS Quality. Keep this independent of the map, camera and vehicle.
	// Restore startup values on preset changes, especially the finer mesh at lower resolutions.
	const FIntPoint Output = G ? G->GetScreenResolution() : FIntPoint::ZeroValue;
	const bool bEpic4KQuality = bDlss && UpscaleMode == 1 && Quality == 3 && !bPerformance && !bHold60
		&& Output.X >= 3840 && Output.Y >= 2160;
	// Epic's 1000 MiB budget fell ~615 MiB short on the Estate ride. Only expand
	// the stock preset with ample dedicated memory. Use scalability priority so
	// the forced quality refresh above restores the budget on preset changes.
	if (bEpic4KQuality && G->GetTextureQuality() == 3 && GRHIGlobals.GpuInfo.DedicatedVideoMemory >= 20ull * 1024 * 1024 * 1024)
	{
		IConsoleVariable* Pool = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Streaming.PoolSize"));
		if (Pool && Pool->GetInt() == 1000 && (Pool->GetFlags() & ECVF_SetByMask) == ECVF_SetByScalability)
			Pool->Set(2048, ECVF_SetByScalability);
	}
	// Nanite displacement stays active. Four internal pixels per edge reduces the cost of tyre tracks.
	SetCVarDefault(TEXT("r.Nanite.DicingRate"), bEpic4KQuality, TEXT("4"));
	// Updating the moving water map through CustomRenderPasses stalls the
	// render thread at zone crossings. Use the main view's water info path
	// with the same area and resolution. Restore the startup method elsewhere.
	SetCVarDefault(TEXT("r.Water.WaterInfo.RenderMethod"), bEpic4KQuality, TEXT("1"));
	// Overlap independent work without reducing light, shadow or reflection samples.
	for (const TCHAR* CVarName : {
		TEXT("r.Nanite.AsyncRasterization.ShadowDepths"),
		TEXT("r.Nanite.AsyncRasterization.LumenMeshCards"),
		TEXT("r.VolumetricRenderTarget.PreferAsyncCompute"),
		TEXT("r.RayTracing.AsyncBuild"),
		TEXT("r.SceneDepthHZBAsyncCompute"),
		TEXT("r.Forward.LightGridAsyncCompute"),
		TEXT("r.Lumen.Reflections.AsyncCompute") })
		SetCVarDefault(CVarName, bEpic4KQuality, TEXT("1"));
	{
		const Scalability::FQualityLevels Q = Scalability::GetQualityLevels();
		// (Q2) Hit-lit reflections from Epic up (the preset most play at), the surface cache below; MegaLights
		// (every lamp's ray-traced shadow) from High up, off at Low and Medium.
		SetCVar(TEXT("r.Lumen.HardwareRayTracing.LightingMode"), Q.ReflectionQuality >= 3 ? 2 : 0, ECVF_SetByCode);
		SetCVar(TEXT("r.MegaLights.Allowed"), Q.ShadowQuality >= 2 ? 1 : 0, ECVF_SetByCode);
		SetCVar(TEXT("r.DynamicGlobalIlluminationMethod"), bPerformance && GlobalIllumination < 0 ? 0 : 1, ECVF_SetByCode);
		SetCVar(TEXT("r.ReflectionMethod"), bPerformance && Reflections < 0 ? 2 : 1, ECVF_SetByCode);
		// (lighting plan L2) Lumen by tier on top of Unreal's scalability: Data/Lights/quality.json; ADISky puts the
		// volume's half on each frame.
		DILumenQuality::Reload();
		if (!bPerformance || GlobalIllumination >= 0) DILumenQuality::ApplyCVars(Q.GlobalIlluminationQuality);
	}
	if (HasFrameGen())
	{
		SetCVar(TEXT("r.Streamline.DLSSG.Enable"), bFrameGen ? 1 : 0, ECVF_SetByCode);
		// (18 Dec, Si-Beast) Asked for while the window was still becoming full screen (Streamline's "fullscreen iFlip is
		// 0"), frame generation stayed off for the whole run; asked again once the window had settled, it ran. So it's
		// asked again, off and on, 3 s after the settings are applied.
		if (bFrameGen)
		{
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) {
				if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Streamline.DLSSG.Enable")))
				{
					if (V->GetInt() == 1)
					{
						V->Set(0, ECVF_SetByCode);
						FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) {
							if (IConsoleVariable* W = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Streamline.DLSSG.Enable"))) W->Set(1, ECVF_SetByCode);
							UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] settings: frame generation asked for again once the window settled"));
							return false;
						}), 0.25f);
					}
				}
				return false;
			}), 3.0f);
		}
	}
	if (HasReflex()) SetCVar(TEXT("t.Streamline.Reflex.Enable"), (bReflex || bFrameGen) ? 1 : 0, ECVF_SetByCode);
	static const int32 AaMethods[4] = {4, 2, 1, 0};
	SetCVar(TEXT("r.AntiAliasingMethod"), bDlss ? 4 : AaMethods[FMath::Clamp(AntiAliasing, 0, 3)], ECVF_SetByCode);
	SetCVar(TEXT("r.ScreenPercentage"), ScreenPercent(UpscaleMode));
	// Holding 60: Unreal's dynamic resolution, between half the screen and the chosen render resolution,
	// aiming at a frame in 16.6 ms (it needs a temporal upscaler: TSR or DLSS).
	SetCVar(TEXT("r.DynamicRes.OperationMode"), bHold60 ? 2 : 0, ECVF_SetByCode);
	// (with frame generation each rendered frame is shown twice: 16 ms renders about 60 a second, about 120 on the
	// person's 120 Hz screen. Measured 18 Dec at 4K: DLSS Quality at Epic takes ~26 ms, so resolution floats between
	// Performance and Quality to keep 60 rendered; 20 ms let it sit at ~30 rendered.)
	const bool bGenerating = bFrameGen && HasFrameGen();
	SetCVar(TEXT("r.DynamicRes.FrameTimeBudget"), bGenerating ? 16.0f : 14.0f, ECVF_SetByCode);
	SetCVar(TEXT("r.DynamicRes.MinScreenPercentage"), 50.0f, ECVF_SetByCode);
	SetCVar(TEXT("r.DynamicRes.MaxScreenPercentage"), ScreenPercent(UpscaleMode), ECVF_SetByCode);
	if (HasDlss()) SetCVar(TEXT("r.NGX.DLSS.Enable"), bDlss ? 1 : 0);
	if (HasRayRecon())
	{
		// DLSS ray reconstruction (DLSS-RR) takes over from Unreal's denoisers for Lumen's ray-traced lighting
		// and reflections: only with DLSS on and Lumen in use.
		// (GI or reflections below High turn Lumen off: Unreal's scalability, the Performance preset too.)
		const Scalability::FQualityLevels Q = Scalability::GetQualityLevels();
		const bool bLumen = Q.GlobalIlluminationQuality >= 2 || Q.ReflectionQuality >= 2;
		const bool bRR = bDlss && bRayRecon && bLumen;
		SetCVar(TEXT("r.NGX.DLSS.DenoiserMode"), bRR ? 1 : 0, ECVF_SetByCode);
		// What the plugin's own EnableDLSSRR sets (DLSSLibrary): Unreal's shadow and reflection denoising steps
		// off so DLSS-RR sees the raw rays, put back as the game started when it's off.
		SetCVarDefault(TEXT("r.Shadow.Denoiser"), bRR, TEXT("0"));
		SetCVarDefault(TEXT("r.Lumen.Reflections.ScreenSpaceReconstruction"), bRR, TEXT("0"));
		SetCVarDefault(TEXT("r.Lumen.Reflections.Temporal"), bRR, TEXT("0"));
		SetCVarDefault(TEXT("r.Lumen.Reflections.BilateralFilter"), bRR, TEXT("0"));
		SetCVarDefault(TEXT("r.Lumen.Reflections.ExportHitT"), bRR, TEXT("1"));
		if (bRR) SetCVar(TEXT("r.TemporalAA.Upscaler"), 1, ECVF_SetByCode);
	}
	SetCVar(TEXT("r.MotionBlurQuality"), bMotionBlur ? 4 : 0);
	if (GEngine) GEngine->DisplayGamma = 2.2f * FMath::Clamp(Brightness, 0.5f, 1.5f);
	SetCVarDefault(TEXT("r.Tonemapper.Sharpen"), Sharpness > 0.001f, FString::SanitizeFloat(FMath::Clamp(Sharpness, 0.0f, 1.0f)));
	{
		// Draw distance: the preset's, times the player's 50% .. 200%. It scales Unreal's own cull distances
		// (props, buildings, the trucks' small parts), how far the ground plants reach (Map/DIFoliageCover,
		// live) and how far the trees keep their full models before the far ones (Map/DIFoliage).
		static const float ByLevel[5] = {0.4f, 0.6f, 0.8f, 1.0f, 1.0f};
		const float Dist = ByLevel[FMath::Clamp(Quality, 0, 4)] * FMath::Clamp(DrawDistance, 0.5f, 2.0f);
		SetCVar(TEXT("r.ViewDistanceScale"), Dist, ECVF_SetByScalability);
		SetCVar(TEXT("di.FoliageCull"), FMath::Max(Dist, 0.4f));
		SetCVar(TEXT("di.TreeNearScale"), FMath::Max(Dist, 0.4f));
	}
	// Photo-scanned trees and ground plants, or the game's own (Map/DIFoliage, Map/DIFoliageCover: live).
	SetCVar(TEXT("di.ScannedPlants"), bScannedPlants ? 1 : 0);
	if (Fog >= 0)
	{
		SetCVar(TEXT("r.VolumetricFog"), Fog > 0 ? 1 : 0, ECVF_SetByScalability);
		// (Q2: high is 4 px cells, 128 slices deep: lamp beams with crisp edges and shadows in them)
		if (Fog > 0) SetCVar(TEXT("r.VolumetricFog.GridPixelSize"), Fog == 1 ? 16 : 4, ECVF_SetByScalability);
		if (Fog > 0) SetCVar(TEXT("r.VolumetricFog.GridSizeZ"), Fog == 1 ? 64 : 128, ECVF_SetByScalability);
	}
	// (ADISky's cloud guard reads r.VolumetricCloud: off here is the player's choice, logged as such.)
	SetCVarDefault(TEXT("r.VolumetricCloud"), Clouds == 0, TEXT("0"));
	{
		static const TCHAR* Steps[5] = {TEXT("128"), TEXT("256"), TEXT("512"), TEXT("768"), TEXT("1024")};
		SetCVarDefault(TEXT("r.VolumetricCloud.ViewRaySampleMaxCount"), Clouds > 0, Steps[FMath::Clamp(Clouds, 0, 4)]);
	}
	if (Anisotropy >= 0) SetCVar(TEXT("r.MaxAnisotropy"), 1 << FMath::Clamp(Anisotropy, 0, 4), ECVF_SetByScalability);
	SetCVarDefault(TEXT("r.LensFlareQuality"), !bLensFlares, TEXT("0"));
	SetCVarDefault(TEXT("r.SceneColorFringeQuality"), !bChromaticAberration, TEXT("0"));
	SetCVarDefault(TEXT("r.DepthOfFieldQuality"), !bDepthOfField, TEXT("0"));
	SetCVarDefault(TEXT("r.AmbientOcclusionLevels"), !bAmbientOcclusion, TEXT("0"));
	SetCVarDefault(TEXT("r.Lumen.ScreenProbeGather.ShortRangeAO"), !bAmbientOcclusion, TEXT("0"));
	SetCVarDefault(TEXT("r.BloomQuality"), Bloom < 0.005f, TEXT("0"));
	if (!InWorld) return;
	{
		// Bloom, film grain and the vignette: each volume's own strength (or Unreal's default), times the setting.
		struct FOwn { float BloomOwn, GrainOwn, VignetteOwn; };
		static TMap<TWeakObjectPtr<APostProcessVolume>, FOwn> Level;
		for (TActorIterator<APostProcessVolume> It(InWorld); It; ++It)
		{
			APostProcessVolume* Ppv = *It;
			FPostProcessSettings& P = Ppv->Settings;
			const FOwn* Found = Level.Find(Ppv);
			const FOwn Own = Found ? *Found
								   : Level.Add(Ppv, FOwn{P.bOverride_BloomIntensity ? P.BloomIntensity : 0.675f, P.bOverride_FilmGrainIntensity ? P.FilmGrainIntensity : 0.0f,
										 P.bOverride_VignetteIntensity ? P.VignetteIntensity : 0.4f});
			auto Times = [](float Base, float K, float Most) {
				return K <= 1.0f ? Base * K : FMath::Lerp(Base, FMath::Max(Base * 2.0f, Most), FMath::Min(K - 1.0f, 1.0f));
			};
			// Glare on every bright light (Lights/DIGlare, Data/Lights/glare.json): our kernel's bloom in place of
			// Unreal's plain one, at its own strength, times the setting; and the lens flare's ghost rings.
			const float GlareOwn = DIGlare::Apply(P, bLightGlare && Bloom >= 0.005f, bLensFlares);
			P.bOverride_BloomIntensity = true;
			// (0.16.0) Below the usual, squared: the eye reads glare by its log, so half the spread looked nearly the
			// same ("I turned bloom down and it's still bloomy"); 0.5 now spreads a quarter, 0.3 a tenth.
			const float BloomK = FMath::Clamp(Bloom, 0.0f, 2.0f);
			P.BloomIntensity = (GlareOwn >= 0.0f ? GlareOwn : Own.BloomOwn) * (BloomK <= 1.0f ? BloomK * BloomK : BloomK);
			if (FParse::Param(FCommandLine::Get(), TEXT("DISettings")))
			{
				UE_LOG(LogDeadIron, Display, TEXT("Graphics volume %s bloom %.4f x %.3f = %.4f, brightness %.2f, sharpness %.2f, distance %.2f, blur %d, bob %.2f, shake %.2f"),
					*Ppv->GetName(), GlareOwn >= 0.0f ? GlareOwn : Own.BloomOwn, BloomK <= 1.0f ? BloomK * BloomK : BloomK,
					P.BloomIntensity, Brightness, Sharpness, DrawDistance, bMotionBlur, HeadMotion, CameraShake);
			}
			P.bOverride_FilmGrainIntensity = true;
			P.FilmGrainIntensity = FMath::Clamp(Times(Own.GrainOwn, FilmGrain, 0.5f), 0.0f, 1.0f);
			P.bOverride_VignetteIntensity = true;
			P.VignetteIntensity = FMath::Clamp(Times(Own.VignetteOwn, Vignette, 0.8f), 0.0f, 1.0f);
		}
	}
	FAudioDeviceHandle Audio = InWorld->GetAudioDevice();
	if (Audio.IsValid()) Audio->SetTransientPrimaryVolume(FMath::Clamp(Master, 0.0f, 1.0f));
	KeepSoundVolumes(InWorld);
	// Character shadows: everyone on foot.
	for (TActorIterator<ACharacter> It(InWorld); It; ++It)
	{
		TArray<UPrimitiveComponent*> Parts;
		It->GetComponents<UPrimitiveComponent>(Parts);
		for (UPrimitiveComponent* Part : Parts)
			if (Part && !Part->IsA<UShapeComponent>()) Part->SetCastShadow(bCharacterShadows);
	}
}

float FDISettings::VolumeFor(int32 Group) const
{
	switch (Group)
	{
	case SoundEngine: return Engine;
	case SoundWorld: return Ambience;
	default: return Sfx;
	}
}

// A sound class made in code must be handed to the audio devices, which otherwise know only the ones
// loaded from assets: an unregistered class logs "Unable to find sound class properties" for every
// sound that uses it, every update (about 24,000 lines in one test run), and is looked up for nothing.
static void RegisterWithAudio(USoundClass* Class)
{
	if (!Class || !GEngine) return;
	if (FAudioDeviceManager* Devices = GEngine->GetAudioDeviceManager()) Devices->RegisterSoundClass(Class);
}

USoundClass* FDISettings::OwnVolumeClass()
{
	static USoundClass* Own = nullptr;
	if (!IsValid(Own))
	{
		Own = NewObject<USoundClass>(GetTransientPackage(), TEXT("DIOwnVolume"));
		Own->AddToRoot();
		Own->Properties.Volume = 1.0f;
		RegisterWithAudio(Own);
	}
	return Own;
}

void FDISettings::KeepSoundVolumes(UWorld* InWorld)
{
	if (!InWorld || !AppliesThisRun()) return;
	// Three sound classes made in code (no assets to build), each at its setting's volume. The audio
	// device reads a class's volume every update, so a change is heard at once, playing sounds too.
	// (Rooted raw pointers, not static TStrongObjectPtrs, which would be let go after Unreal's objects at exit.)
	static USoundClass* Classes[SoundGroups] = {nullptr, nullptr, nullptr};
	static const TCHAR* Names[SoundGroups] = {TEXT("DIEngines"), TEXT("DIEffects"), TEXT("DIWorld")};
	for (int32 G = 0; G < SoundGroups; ++G)
	{
		if (!IsValid(Classes[G]))
		{
			Classes[G] = NewObject<USoundClass>(GetTransientPackage(), Names[G]);
			Classes[G]->AddToRoot();
			RegisterWithAudio(Classes[G]);
		}
		Classes[G]->Properties.Volume = Get().VolumeFor(G);
	}
	// Which group a sound is: by where it comes from (its asset's folder, or what made it in code).
	auto GroupOf = [](const USoundBase* S) {
		const FString Path = S->GetPathName();
		if (Path.StartsWith(TEXT("/Game/Vehicles/")) || Path.StartsWith(TEXT("/Game/Fix/Sounds/MS_Engine")) ||
			Path.StartsWith(TEXT("/Game/Fix/Sounds/low")) || Path.StartsWith(TEXT("/Game/Fix/Sounds/mid")) || Path.StartsWith(TEXT("/Game/Fix/Sounds/high")) ||
			Path.StartsWith(TEXT("/Game/Fix/Sounds/load")) || Path.StartsWith(TEXT("/Game/Fix/Sounds/starter")) || Path.Contains(TEXT("DIEngineAudio")))
			return (int32)SoundEngine;
		if (Path.StartsWith(TEXT("/Game/Weather/")) || Path.Contains(TEXT("DISky")) || Path.Contains(TEXT("DIWeather")) || Path.Contains(TEXT("DIWaterAmbience")))
			return (int32)SoundWorld;
		return (int32)SoundEffects;
	};
	for (TObjectIterator<USoundBase> It; It; ++It)
	{
		USoundBase* S = *It;
		if (!S || S->HasAnyFlags(RF_ClassDefaultObject)) continue;
		USoundClass* Want = Classes[GroupOf(S)];
		if (S->SoundClassObject != Want && (S->SoundClassObject == nullptr || S->SoundClassObject == Classes[0] ||
			S->SoundClassObject == Classes[1] || S->SoundClassObject == Classes[2] || S->SoundClassObject->GetFName() == TEXT("Master")))
			S->SoundClassObject = Want;
	}
}

void FDISettings::ApplyGameplay(ADIWeather* Wx, uint8 Changes) const
{
	if (!Wx || !Wx->HasAuthority()) return;
	using namespace DeadIronFront;
	if (Changes & DateTime)
	{
		const DeadIronSim::FEstateCalendar& C = DeadIronSim::EstateCalendar();
		const int32 Y = StartYear > 0 ? StartYear : C.StartYear;
		const int32 D = StartYear > 0 && StartDay > 0 ? StartDay : C.StartDay;
		Wx->SetDateTime(Y, D, StartHour >= 0.0f ? StartHour : C.StartHour);
	}
	if (Changes & Clock) Wx->SetTimeScale(bDayNight ? (float)TimeScaleFor(DayLength) : 0.0f);
	if (Changes & WeatherKind)
	{
		const FWeatherPreset& P = WeatherPresets()[WeatherPresetIndex(TCHAR_TO_UTF8(*Weather))];
		Wx->SetDifficulty(P.Difficulty);
		Wx->SetChill(P.Chill);
		Wx->SetSource(P.Source);   // ([L5] real records, live, or made up)
		if (P.bHeld) Wx->SetWeatherNow(P.Kind, HeldHours, P.bStorm);
		// Seed a new snowy game only. Cycling the live menu lets precipitation accumulate normally.
		if (Changes == All && P.bHeld && P.Chill <= -10.0)
			Wx->LaySnowAtLeast(P.Kind == DeadIronSim::EWeatherKind::Heavy ? 0.15 : 0.06);
		if (!P.bHeld && P.Source == DeadIronFront::WeatherMadeUp)
		{
			// Back to Dead Iron's dealing: the spell now ends within the hour and the rest are dealt.
			const DeadIronSim::FWeatherNow Now = Wx->GetNow();
			Wx->SetWeatherNow(Now.Kind, 0.5, false);
		}
	}
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] settings: gameplay onto the weather (%d): start %d/%d %.2f, day %d min %s, weather %s; now %s"), Changes,
		StartYear, StartDay, StartHour, DayLength, bDayNight ? TEXT("running") : TEXT("stopped"), *Weather, *Wx->Describe());
}

void FDISettings::MoveToMonitor(int32 Index)
{
	if (Index < 0 || !GEngine || !GEngine->GameViewport) return;
	FDisplayMetrics Metrics;
	FDisplayMetrics::RebuildDisplayMetrics(Metrics);
	if (!Metrics.MonitorInfo.IsValidIndex(Index)) return;
	TSharedPtr<SWindow> Window = GEngine->GameViewport->GetWindow();
	if (!Window.IsValid()) return;
	const FPlatformRect& Work = Metrics.MonitorInfo[Index].WorkArea;
	const FVector2D Pos = Window->GetPositionInScreen();
	if (Pos.X >= Work.Left && Pos.X < Work.Right && Pos.Y >= Work.Top && Pos.Y < Work.Bottom) return;
	if (Window->GetWindowMode() != EWindowMode::Windowed) Window->SetWindowMode(EWindowMode::Windowed);
	Window->MoveWindowTo(FVector2D(Work.Left + 40, Work.Top + 40));
}

namespace DISettingsDetail
{
const TArray<FString>& Screens()
{
	static TArray<FString> Names;
	static double At = -100.0;
	const double Now = FPlatformTime::Seconds();
	if (Now - At > 3.0)
	{
		At = Now;
		Names.Reset();
		FDisplayMetrics Metrics;
		FDisplayMetrics::RebuildDisplayMetrics(Metrics);
		for (int32 I = 0; I < Metrics.MonitorInfo.Num(); ++I)
		{
			const FMonitorInfo& M = Metrics.MonitorInfo[I];
			Names.Add(FString::Printf(TEXT("Screen %d: %d x %d%s"), I + 1, M.NativeWidth, M.NativeHeight, M.bIsPrimary ? TEXT(" (main)") : TEXT("")));
		}
	}
	return Names;
}
} // namespace DISettingsDetail

FString FDISettings::MonitorName(int32 Index)
{
	if (Index < 0) return TEXT("Where it opens");
	return Screens().IsValidIndex(Index) ? Screens()[Index] : FString::Printf(TEXT("Screen %d"), Index + 1);
}

int32 FDISettings::MonitorCount()
{
	return Screens().Num();
}

const TArray<FString>& FDISettings::ColourNames()
{
	// ADIPlayerState::PaletteColour's, in its order.
	static const TArray<FString> N = {TEXT("Hi-vis orange"), TEXT("Olive"), TEXT("Royal blue"), TEXT("Yellow"), TEXT("Red"), TEXT("Teal"),
		TEXT("White"), TEXT("Purple")};
	return N;
}
