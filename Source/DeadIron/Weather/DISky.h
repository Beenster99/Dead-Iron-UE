// The sky over the estate (Docs/Weather.md), one per machine, spawned by ADIWeather: torque-shed-ue's
// ATorqueSky (Source/TorqueShedProto/Weather/TorqueSky.h at commit 456b80e), moved to Dead Iron UE.
//
// ADIWeather keeps the weather and the clock; this actor turns them into the sky. It works out one sky
// state (Sim/Weather/Torque/SkyModel.h) and sets the level's sun, sky light, atmosphere, height fog,
// clouds and camera from it, every tuning figure from Data/Sky/sky_looks.json (no recompile to retune).
// All the light is dynamic: Lumen for the bounce and the sky, virtual shadow maps for the sun's and the
// moon's shadows, the volumetric clouds casting their own shadows on the land.
//
// What it changes from torque-shed-ue's:
//  - the level needs only the usual pieces (sun, sky light, atmosphere, height fog, volumetric cloud, an
//    unbound post-process volume). Whatever the level's builder set, this puts them to the look the sky
//    model was tuned with (torque-shed-ue's levels': a sun of 4,700 lux, a sixteenth of the real one, and a
//    camera exposed four stops brighter) and makes any piece the level lacks. The star dome, the cirrus
//    sheet, the rainbow, the rain shafts and the lightning forks are its own components;
//  - with no live weather there is no weather map from the real weather round about: under showers and
//    storms it lays a ring of made-up showers round the estate (TorqueSky::ShowersAround, from the spell)
//    so you can see them coming, their rain shafts and their lightning;
//  - the ground's height and place come from the estate's frame (UE Z 0 is Ordnance Datum; X east, Y south).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Weather/Torque/NightSky.h"
#include "Weather/Torque/SkyModel.h"
#include "Weather/Torque/StormSky.h"
#include "Weather/LightBudget.h"
#include "DISky.generated.h"

class ADIWeather;
class UAudioComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMaterialParameterCollection;
class UCurveFloat;
class UPointLightComponent;
class USoundWaveProcedural;
class UStaticMeshComponent;

UCLASS(NotPlaceable, Transient)
class ADISky : public AActor
{
	GENERATED_BODY()

public:
	ADISky();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	// The sky for this weather, with the sun SunElevation degrees up, the viewer's haze (WeatherModel's
	// HazeAt), the ground under the viewer and the viewer's eye (metres above Ordnance Datum), and how
	// open to the sky the camera is (0 under a roof .. 1).
	void Apply(const TorqueWeather::State& Weather, double SunElevation, double Haze, double GroundAsl, float Open, double ViewAsl);
	// The night: the time the sky stands for (seconds since 1970, UTC) and the place. Then whether the moon
	// gives the light now (the sun's gone and the moon is up), and where it stands.
	void SetSkyClock(double UnixSeconds, double LatDeg, double LonDeg);
	bool MoonLightsNow(double SunElevation, double& MoonElevation, double& MoonBearing) const;
	// Where the night's light comes from once the sun's is gone: the moon when it's up, else the night floor's
	// high soft light (physical.night_floor_*). False while the sun still lights the land.
	bool NightLightNow(double SunElevation, double& Elevation, double& Bearing) const;
	const TorqueNight::Moon& GetMoon() const { return MoonNow; }
	// The day's light (0 night .. 1 day) and where the light points (degrees above the horizon) for the
	// sun at this height.
	float DayLightAt(double SunElevation) const;
	double LightElevationAt(double SunElevation) const;
	int32 StrikeCount() const { return FlashCount; }
	bool IsFlashVisible() const;
	const TorqueSky::Sky& Now() const { return Last; }
	// [L4+ one picture] The moment's light worked out once from the cloud as drawn (Sim/Weather/LightBudget):
	// the sun's beam, the sky's diffuse, the base's and the haze's luminance and colour, the shade ratio, the
	// night floor. The lighting side sets its lights, white balance and exposure from it.
	const DILight::FLightBudget& GetLightBudget() const { return Budget; }
	const TorqueSky::Looks& GetLooks() const { return Looks; }
	// The weather map the clouds wear now (BGRA: rain, mid, low, CAPE / 2000), for the sky rain check's pictures.
	const std::vector<unsigned char>& ShownWeatherMap() const { return MapShown; }
	// The drawn layer as last applied (the sky rain check logs it): base and top above sea level, the low
	// layer's top share, the towers' base, per-CAPE and most shares.
	double DrawnBaseAsl = 0.0, DrawnTopAsl = 0.0, DrawnLowTop = 0.0, DrawnCellBase = 0.0, DrawnCellPerA = 0.0, DrawnCellMax = 0.0;
	// For the log.
	FString Describe() const;
	// The day's light (0 night .. 1 day) and how open to the sky the camera is (0 under a roof .. 1), as last
	// applied (Weather/DIDarkWatch: it only looks for dark patches out under a daytime sky).
	float DayLightShown() const { return DayLightNow; }
	float OpenShown() const { return OpenNow; }
	// The ground mist of heavy rain or a blizzard (ADIWeatherFx::Mist, 0..1), a thin second layer of fog
	// hugging the ground at GroundZ (cm), put on by the next Apply.
	void SetGroundMist(float InMist, double InGroundZ) { GroundMist = FMath::Clamp(InMist, 0.0f, 1.0f); GroundMistZ = InGroundZ; }

	// A place in the level (cm) on the Earth, and back: the estate's frame (the field's middle at the
	// origin, X east, Y south, Z metres above Ordnance Datum x 100).
	static void GeoAt(const FVector& At, double& Lat, double& Lon, double& Asl);

private:
	TorqueSky::Looks Looks;
	TorqueSky::Sky Last;
	bool bApplied = false;
	float LumenDayLight = -1.f;   // (TickLumenFresh) the day's light Lumen's cache was last settled at
	int32 LumenResetIn = 0;
	void TickLumenFresh();
	ADIWeather* Weather() const;

	// The level's pieces (adopted, or made here), and the look the sky model was tuned with.
	void Find();
	void Normalise();
	bool bFound = false;
	TWeakObjectPtr<class UDirectionalLightComponent> SunPtr;
	TWeakObjectPtr<class USkyLightComponent> SkyPtr;
	TWeakObjectPtr<class UExponentialHeightFogComponent> FogPtr;
	TWeakObjectPtr<class USkyAtmosphereComponent> AtmoPtr;
	TWeakObjectPtr<class UVolumetricCloudComponent> CloudPtr;
	TWeakObjectPtr<class APostProcessVolume> PpvPtr;
	UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> SkyMpc;
	UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> WeatherMpc;
	float GroundMist = 0.0f, MistShown = -1.0f;
	double GroundMistZ = 0.0, MistShownZ = 0.0;
	float SunLux = 4700.f, SunAngle = 0.53f, SkyIntensity = 1.f, FogDensity = 0.0018f, Mie = 0.004f, Rayleigh = 0.045f;
	FLinearColor FogInscatter = FLinearColor(0.45f, 0.46f, 0.47f), FogSunInscatter = FLinearColor(0.25f, 0.22f, 0.18f);
	float ExposureBias = 0.0f;   // (L1) sky_looks.json physical exposure_bias (+ -DIExposure)
	// The volumetric fog's look (0.2.0's estate builder saved 0.7: a near-white veil toward the sun).
	float FogForward = 0.2f, FogAlbedo = 0.85f;

	// (Q2, Docs/Lighting.md "Physical units") The light is real: Data/Sky/sky_looks.json "physical" sets the sun
	// (lux above the air: the atmosphere takes its share), the full moon's lux on the ground, the camera's range
	// at night (EV100, out under the sky and under a roof) and Unreal's exposure compensation curve (bias by the
	// scene's EV100: a night that stays a night to the eye). Everything else in sky_looks.json was tuned under a
	// 4,700 lux sun (TunedLux): the day's exposure figures move up by PhysStops to match, and the sky dome's
	// own glows (stars, the moon's disc, the lightning) by LumScale.
	static constexpr float TunedLux = 4700.f;
	float PhysStops = 0.f;            // log2(SunLux / TunedLux)
	DILight::FLightBudget Budget;
	FLinearColor FogAmbientShown = FLinearColor(-1.f, -1.f, -1.f, 1.f);
	float MoonFullLux = 0.25f;        // a full moon high up, on the ground
	// (lighting plan L1, Docs/Lighting.md "One exposure model") The eye: the EV100 range it meters over, how fast it
	// adjusts toward bright and dark (stops a second) and the last stops it eases into, local exposure (the same
	// everywhere), and the meter's weight on the middle of the view. All sky_looks.json physical.
	float EvRange[2] = {-5.f, 17.f};
	float AdaptToBright = 3.0f, AdaptToDark = 1.2f, AdaptEaseStops = 1.5f;
	float LocalHighlight = 0.6f, LocalShadow = 0.65f, LocalDetail = 1.0f, LocalBlurBlend = 0.6f, LocalKernelPercent = 50.f;
	float MeterCentre = 0.6f;
	UPROPERTY(Transient) TObjectPtr<class UTexture2D> MeterMaskTex = nullptr;
	class UTexture2D* MeterMask();
	void ApplyExposure(struct FPostProcessSettings& PS, float DayLight);
	float NightSkyScale = 1.f;        // the night sky dome's glows, times their old (tuned) nits
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> StarMid = nullptr;   // the star dome's, wearing the weather map
	float CloudFillShare = 1.f;       // the cloud's diffuse fill, share of the budget's base luminance (cloud.cloud_fill_share)
	FLinearColor CloudFillShown = FLinearColor(-1.f, -1.f, -1.f, 1.f);
	double CloudFillAt = -1.0;
	float CloudTracingMaxKm = 180.f;  // how far out the cloud is drawn (cloud.cloud_tracing_max_km)
	float FogEmissiveShare = 1.f, FogSunThroughShare = 1.f;   // (cloud.fog_emissive_share, cloud.fog_sun_through)
	float FogSunShare = 1.f, FogSunShown = -1.f;
	FLinearColor FogEmissiveShown = FLinearColor(-1.f, -1.f, -1.f, 1.f);
	float SkyLightUnderFill = 0.28f;   // (cloud.sky_light_under_fill: the sky light under a closed, filled deck)
	float AerialUnderDeck = 1.f, AerialShown = -1.f;   // (cloud.aerial_under_deck: the atmosphere's aerial perspective under a closed deck)
	float AppliedTracingMaxKm = -1.f;
	float CloudShadowExtentKm = 40.f, CloudShadowResScale = 4.f, AppliedShadowExtentKm = -1.f, AppliedShadowRes = -1.f;   // (cloud.cloud_shadow_extent_km / _res_scale)
	bool bShadowCoarse = false;
	float DeckCutNow = 1.f, SkyBackShown = -1.f;   // (the beam's deck cut this frame, given back to the sky atmosphere)
	float NightSkyLight = 1.f;        // the sky light's share at night (physical.night_sky_light, di.SkyNight)
	float NightFloorLux = 0.01f;      // the least light on the ground at night, any moon (physical.night_floor_lux, di.NightFloor)
	float NightFloorDeg = 60.f;       // the floor light's height (deg): high and wide, as a sky's glow
	float DeckBeamCut = 0.98f;    // (physical.deck_beam_cut) the share of the beam a closed deck takes off the ground
	float AppliedDeckCut = 1.f;
	float DeckSpecCut = 1.f;      // (physical.deck_spec_cut) the share of the sun's mirror image a closed deck takes away
	float AppliedDeckSpec = 1.f;
	float DeckCloudRelight = 0.f; // (physical.deck_cloud_relight) 1 = the cloud stays lit by the full sun under the cut (before M_DICloud's fill)
	float LocalShadowNight = 0.35f;  // (physical.local_shadow_night) local exposure's shadow contrast in the dark (budget under 0.01 lux)
	float WhiteTintSign = 1.f;    // (physical.white_tint_sign) Duv -> Unreal's WhiteTint direction; 0 turns the tint off
	float WhiteTintMax = 0.1f;    // (physical.white_tint_max) the most white tint the eye's correction takes
	double NextSkyTrace = 0.0, LastSkyHours = 0.0;
	int32 LastSkySource = -1;
	float SunElevationNow = 45.f; // the sun's elevation at the last Apply (deg)
	float WhiteAdapt = 0.75f;     // (physical.white_adapt) how far by day the eye takes the light budget's colour for white
	float NightWhiteK = 4300.f;   // the eye's white at night (sky_looks.json physical night_white_k): lamps' warm light reads near white
	float DayMeterHigh = 80.f, DayHighlight = 0.6f, DayShadow = 0.65f;
	float MeterLowPercent = 10.f, MeterHighPercent = 80.f;   // the histogram share the exposure meters (sky_looks.json physical)
	TArray<FVector2f> ExposureCurveKeys;
	UPROPERTY(Transient) TObjectPtr<UCurveFloat> ExposureCurve = nullptr;
	void LoadPhysical(const FString& LooksPath);
	// The sky dome's own glows (tuned under TunedLux and the old camera): the day's scale (2^PhysStops) by day,
	// NightSkyScale by night.
	float LumScale() const;
	float DayLightNow = 1.f;
	FColor SunColour = FColor(255, 247, 235);
	float AppliedShadowStrength = -1.0f, AppliedBottomKm = -1.0f, AppliedHeightKm = -1.0f;
	float AppliedViewSamples = -1.0f, AppliedShadowSamples = -1.0f;
	FString CloudsWhyLogged;
	double CloudsCheckedAt = -100.0;
	void TickCloudsCheck();
	bool KeepCloudMaterial();
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> OurCloudMat = nullptr;
	int32 CloudLostCount = 0;
	bool bEngineCloud = false;
	bool CloudsDrawn() const;
	FString CloudsWhyNot() const;
	double PlanetAsl() const;

	// The camera, where it is on Earth.
	bool CameraGeo(FVector& Cam, double& Lat, double& Lon) const;
	double GroundAslNow = 0.0, ViewAslNow = 2.0;
	TorqueWeather::State WeatherNow;
	float OpenNow = 1.0f;

	// The pieces drawn round the camera (each its own component, hidden until used).
	UStaticMeshComponent* MakeProp(const TCHAR* Name, const TCHAR* Mesh, const TCHAR* Material, const FVector& Scale, int32 SortPriority);
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> StarDome = nullptr;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> HighSheet = nullptr;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Rainbow = nullptr;
	void TickStarDome();
	float StarsSeen = 1.0f;   // 0 under a closed deck .. 1
	void TickHighSheet();
	float RainbowApplied = -1.0f;
	void TickRainbow();

	// Valley mist and fog with a top: a pool of the engine's Local Fog Volumes laid in the hollows.
	TArray<TWeakObjectPtr<AActor>> MistPool;
	FVector MistPlacedAt = FVector(1e12);
	double MistPlacedTime = -1000.0, MistBaseRadius = 0.0;
	float MistApplied = -1.0f;
	void TickMist();

	// Showers round about (a made-up ring under a showery or stormy sky): the grid the weather map, the
	// rain shafts and the storm cells read.
	TorqueWeather::Grid Ring;
	double RingMadeFor = -1.0;   // the spell's start it was made for (game hours)
	double RingDriftS = 0.0;     // real seconds since the spell began (it drifts on the wind since: the same on every machine)
	double RainNear = 0.0;       // the wettest of it, mm/h (a shower you can see coming)
	TorqueSky::MapGrids Grids() const;
	void TickRing();

	// The weather map on the clouds (from the ring).
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CloudMid;
	UPROPERTY(Transient) TObjectPtr<class UTexture2D> MapTex;
	bool bMapTried = false;
	double MapPaintedAt = -1000.0;
	FVector MapCentre = FVector(1e12);
	std::vector<unsigned char> MapFrom, MapTo, MapShown;
	double MapHereFrom[2] = {0.0, 0.0}, MapHereTo[2] = {0.0, 0.0};
	double MapBlendAt = -1000.0, MapUploadAt = -1000.0;
	FVector MapCentreShown = FVector(1e12);
	bool bMapCentrePending = false;
	float MapOnApplied = -1.0f;
	void TickWeatherMap();

	// Rain shafts under the far showers.
	struct FShaftSlot
	{
		TObjectPtr<UStaticMeshComponent> Mesh = nullptr;
		TObjectPtr<UMaterialInstanceDynamic> Mid = nullptr;
		FVector At = FVector::ZeroVector, Scale = FVector::OneVector;
		float Now = 0.0f, Want = 0.0f, White = 0.0f;
		float Tau = 80.0f;   // (its own cloud's optical depth: the light under it, from the budget)
		bool bSeen = false;
	};
	TArray<FShaftSlot> Shafts;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> ShaftMeshes;
	double ShaftsFoundAt = -1000.0;
	void TickRainShafts(float DeltaSeconds);
	int32 ShaftsShown() const;

	// The night.
	bool bSkyClock = false;
	double SkyUnix = 0.0, SkyLat = 55.53, SkyLon = -5.55;
	TorqueNight::Moon MoonNow;

	// Lightning and thunder.
	std::vector<TorqueStorm::Cell> StormCellsNow;
	double CellsFoundAt = -1000.0, StrikeClock = -1.0;
	struct FFlash
	{
		TorqueStorm::Strike S;
		FVector Where = FVector::ZeroVector;
		double Dist = 0.0;
	};
	TArray<FFlash> Flashes;
	struct FThunderDue
	{
		double At = 0.0, Dist = 0.0;
		float Loud = 0.0f;
		uint32 Seed = 0;
	};
	TArray<FThunderDue> ThunderDue;
	struct FThunderOn
	{
		TWeakObjectPtr<UAudioComponent> Audio;
		double StopAt = 0.0;
	};
	TArray<FThunderOn> ThunderOn;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundWaveProcedural>> ThunderWaves;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> FlashLight;
	struct FBoltSlot
	{
		TObjectPtr<UStaticMeshComponent> Mesh = nullptr;
		TObjectPtr<UMaterialInstanceDynamic> Mid = nullptr;
		TorqueStorm::Strike S;
		FVector Ground = FVector::ZeroVector, Top = FVector::ZeroVector;
		bool bOn = false;
	};
	TArray<FBoltSlot> Bolts;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> BoltMeshes;
	int32 FlashCount = 0, ThunderCount = 0;
	double StormClock() const;
	void TickLightning(float DeltaSeconds);
	void PlayThunder(const FThunderDue& Due);
	void TickMeteors();

	// The clouds' drift at each layer (low, middle, high), metres east and north: the host's shared.
	double DriftE[3] = {0.0, 0.0, 0.0}, DriftN[3] = {0.0, 0.0, 0.0};
	double SentDriftAt = -100.0;
	void TickDrift(float DeltaSeconds);

	void SetSkyMpc(const TCHAR* Name, float Value) const;
};
