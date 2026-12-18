// The player's settings (Settings: Graphics, Sound, Gameplay, Controller, Profile), as Torque Shed UE's
// FTorqueSettings, kept in Saved/Config/<platform>/GameUserSettings.ini under [DeadIron.Settings], with
// the window and scalability settings in Unreal's own UGameUserSettings beside them. Docs/Menus.md.
//
// One per game, read anywhere with FDISettings::Get(). Automated runs (any -DI test switch) keep the
// project's own settings unless launched with -DISettings, so frame-rate checks compare like with like.
#pragma once

#include "CoreMinimal.h"

class UWorld;
class ADIWeather;

struct FDISettings
{
	// --- Graphics (Torque Shed's Graphics tab) ---
	// The defaults hold 60 fps on the PC (RTX 4090 class) at 1440p and 4K on the estate: Epic, TSR at
	// Quality (67%), with dynamic resolution aiming at 14 ms so the worst frames stay under 16.6 ms (the PC's
	// estate run, 2026-11-28: 72.8 fps average but a 20.5 ms worst frame on a 16 ms budget).
	int32 Quality = 3;          // Unreal's scalability: 0 low, 1 medium, 2 high, 3 epic, 4 cinematic
	bool bPerformance = false;  // Torque Shed's Performance preset: High without Lumen (Quality 2 with it)
	int32 WindowMode = 1;       // 0 fullscreen, 1 borderless window (the default: exclusive fullscreen can fail to
	                            // take the screen, DXGI 0x887a0002), 2 window
	FIntPoint Resolution = FIntPoint(0, 0);   // 0 x 0: the desktop's
	int32 Monitor = -1;         // the screen the game is on, -1 wherever it opens
	int32 Upscaler = 1;         // 0 TSR (Unreal's), 1 DLSS: the default, TSR wherever NVIDIA's plugin or an RTX card
	                            // is missing (HasDlss)
	int32 UpscaleMode = 1;      // 0 native, 1 quality, 2 balanced, 3 performance, 4 ultra performance
	bool bHold60 = true;        // dynamic resolution: drop the render resolution to stay at 60 fps
	int32 FrameCap = 0;         // frames per second, 0 for no cap
	bool bVSync = false;
	bool bFrameGen = true, bReflex = false;   // NVIDIA's, only with its plugin in the build and an RTX 40/50 card (HasFrameGen);
	                                          // frame generation on by default (lighting plan L2), Reflex with it
	                                          // (60 fps holds without frame generation)
	bool bRayRecon = true;      // DLSS ray reconstruction: denoises Lumen's ray-traced lighting and reflections (Q2)
	float Brightness = 1.0f;    // 0.5 .. 1.5 (the display gamma, 2.2 at 1)
	float Sharpness = 0.0f;     // 0 .. 1 (the tonemapper's sharpen)
	int32 AntiAliasing = 0;     // 0 TSR, 1 TAA, 2 FXAA, 3 off (DLSS does its own when it's on)
	// Unreal's scalability groups, each -1 for the quality preset's or 0 low .. 4 cinematic.
	int32 Shadows = -1, Textures = -1, GlobalIllumination = -1, Reflections = -1, Effects = -1, Foliage = -1;
	int32 PostProcess = -1, Shading = -1;
	int32 Anisotropy = -1;      // -1 the preset's, 0 bilinear .. 4 16x
	float DrawDistance = 1.0f;  // 0.5 .. 2.0, times the preset's: props, ground plants, the trees' full models
	int32 Fog = -1;             // volumetric fog: -1 the preset's, 0 off, 1 low, 2 high
	int32 Clouds = -1;          // volumetric clouds: -1 the preset's, 0 off, 1 low .. 4 ultra
	int32 RainSnow = -1;        // falling rain and snow (Docs/Weather.md): -1 the effects level's, 0 low (a quarter of the drops) .. 3 epic (all)
	bool bAmbientOcclusion = true;
	bool bCharacterShadows = true;
	bool bScannedPlants = true; // photo-scanned trees and ground plants (Megaplants) where the map has them; off: the game's own models (di.ScannedPlants)
	float Bloom = 1.0f, FilmGrain = 1.0f, Vignette = 1.0f;   // 0 off .. 2, times the level's own
	bool bMotionBlur = true, bDepthOfField = true, bLensFlares = true, bChromaticAberration = true;
	bool bLightGlare = true;   // star spikes and a horizontal streak round every bright light (Lights/DIGlare)
	bool bHdr = false;
	bool bFpsCounter = true;    // the frame rate at the top left (Dead Iron UE has always shown it)
	float Fov = 90.0f;          // field of view on foot, degrees; the cab's moves by as much
	// The camera's feel (Docs/Camera.md), 0 off .. 1 full: the head's motion (the walk's bob, the head
	// thrown about in the cab, the view widening at speed) and the engine's and the road's shake.
	float HeadMotion = 1.0f;
	float CameraShake = 1.0f;

	// --- Sound, 0 .. 1 ---
	// Everything; the trucks' engines; the tools, the workshop, the winch; the weather and the world round.
	float Master = 1.0f, Engine = 1.0f, Sfx = 1.0f, Ambience = 1.0f;
	// The workshop radio (the person, 2026-12-03: "add radio sound slider to settings"): it sets its own speaker's.
	float Radio = 1.0f;
	// (15 Dec 2026, the person: "add them to the game too and provide a switch in settings to flick between synthesized
	// and real") What every truck's engine is made from (Fix/DIEngineAudio, Sim/TruckSound/EngineVoice): 0 the person's own
	// recordings (the default), 1 Engine Simulator's renders. One for all trucks; changed live.
	int32 EngineSounds = 0;

	// --- Gameplay: time and weather (the host's in co-op) ---
	// The date and hour a new game starts at: 0 for Dead Iron's own (7 September 2026, 10:00).
	int32 StartYear = 0, StartDay = 0;
	float StartHour = -1.0f;
	bool bDayNight = true;      // the clock runs (off: the sun stays where it is)
	int32 DayLength = 1440;     // real minutes for a whole day (default a real 24 hours; Dead Iron's: 30)
	FString Weather = TEXT("real");   // a DeadIronFront::WeatherPresets() key ([L5] the place's real weather by default)
	// How forgiving the money is (Data/Contracts/economy.json level id: flush, fair, hard): a new game's,
	// kept by that game (Sim/Contracts/Economy.h).
	FString Economy = TEXT("fair");
	// The prompts above the hot bar (which key or button does what); the owner, 0.4.0: "Tooltips should
	// be a toggle to switch on and off in the gameplay settings menu". Each player's own.
	bool bShowPrompts = true;
	// (Engine plan E6, 14 Dec 2026, Docs/Clutch.md) Who works the clutch: 0 the game (an automatic clutch: change gear
	// with the lever alone, the realistic pause made for you; the default), 1 a clutch button (hold it to change gear;
	// let go, the drive is taken up gently for you), 2 a full pedal (your foot is the clutch: find the bite, stall her,
	// slip her, bump-start her; a rushed change on the heavy trucks grinds). Each player's own.
	int32 ClutchMode = 0;
	// (Motorbikes plan M0, 18 Dec 2026, Docs/Bikes.md) Riding realism: Torque Shed's Assist dial, 0 the full sim (you
	// balance it, a clumsy throttle spins the back wheel up, a grabbed front brake tucks the front) .. 1 easy (the
	// rider keeps it steady for you). Each player's own; the host's rides every bike in a co-op game.
	float BikeAssist = 0.7f;

	// --- Controller ---
	float MouseLook = 1.0f;     // times the default
	float PadLook = 1.0f;
	bool bInvertLook = false;
	float SteerDeadZone = 0.15f;   // (Dead Iron's) the left stick's dead zone when driving (0.02 .. 0.4)
	float SteerResponse = 1.0f;    // how far the stick turns the wheel, times the default (0.5 .. 2)
	int32 DrivingView = 0;         // in a truck's seat: 0 in the cab (her driver's eyes, Dead Iron's start), 1 from behind; V switches it

	// --- Profile ---
	FString Name;               // empty: the Windows account name
	int32 Colour = -1;          // ADIPlayerState::PaletteColour index, -1 for the host's next free one

	bool bSaved = false;        // the player has saved settings at least once

	static FDISettings& Get();
	void Save();
	// Whether Apply puts these on the game this run (players: yes; test runs: only with -DISettings or
	// in the menus' own check).
	static bool AppliesThisRun();
	// The menus' hands-off check (-DITitleTest=): settings, keys and choices change for the run only,
	// never written over the player's, and the window is left as it is.
	static bool IsMenuTest();
	// Puts the graphics and sound settings on the game (call after changing them).
	void Apply(UWorld* InWorld) const;
	// The host's time and weather onto the level's weather (Changes: what to change; a new game sets all).
	enum EGameplay : uint8 { DateTime = 1, Clock = 2, WeatherKind = 4, All = 7 };
	void ApplyGameplay(ADIWeather* Wx, uint8 Changes = All) const;
	// The sound volume each sound plays at, by what it is (UDISoundVolumes keeps them on the sounds).
	float VolumeFor(int32 Group) const;
	enum ESoundGroup : int32 { SoundEngine = 0, SoundEffects = 1, SoundWorld = 2, SoundGroups = 3 };
	// Every sound loaded gets the sound class of its group (engines, effects, the world), each class's
	// volume the setting's. Called by the local player controller twice a second: new sounds join as
	// they load, and nobody else's code has to know.
	static void KeepSoundVolumes(UWorld* InWorld);
	// A sound class at full volume that KeepSoundVolumes leaves alone, for a sound that takes its setting's
	// volume itself (the weather's and the world's voices set their own component's volume from VolumeFor(SoundWorld)
	// every frame: 0.11.0's World slider did nothing to the rain and wind while Sound effects did).
	static class USoundClass* OwnVolumeClass();

	// The camera's field of view for one the game set at Base degrees (the walker's 90 is the setting).
	float FovFor(float Base) const { return FMath::Clamp(Base + (Fov - 90.0f), 50.0f, 130.0f); }
	// Mouse and pad look as Enhanced Input scalars (inverted pitch negative).
	FVector LookScale(bool bPad) const;

	static float ScreenPercent(int32 Mode);
	static bool HasDlss();
	static bool HasRayRecon();   // NVIDIA's plugin with ray reconstruction (r.NGX.DLSS.DenoiserMode)
	static bool HasFrameGen();
	static bool HasReflex();
	static bool HdrAvailable();
	static int32 MonitorCount();
	static FString MonitorName(int32 Index);
	static void MoveToMonitor(int32 Index);
	static const TArray<FString>& ColourNames();
	static int32 Applied;

private:
	void Load();
	bool bLoaded = false;
};
