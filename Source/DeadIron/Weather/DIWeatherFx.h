// The rain and snow you see round you (Docs/Weather.md "Rain and snow"), one per machine, spawned by
// ADIWeather. Never sent: every machine draws the same weather from the same replicated state.
//
//  - The falling rain and snow: Niagara GPU systems (/Game/Weather/NS_DIRain and NS_DISnow, built by
//    Tools/ue_build_weather.py from Tools/weather/niagara_weather.hlsl), a near layer of streaks or
//    tumbling flakes round the camera and a far layer out to 60 m; drizzle, steady rain, a downpour, sleet
//    and snow each their own (Sim/Weather/Precip.h PrecipLook). Each drop and flake is lit per pixel
//    (headlamps, the shed's floodlights, work lights, lightning glint in them). Gusts drive curtains of
//    rain across the yard; flakes swirl in the eddies and settle where they land. If the systems aren't
//    there, the older quads moved on the graphics card stand in (M_DIRainField, Tools/weather/rain_field.hlsl).
//  - Splashes where drops land (NS_DIRainSplash: droplets thrown up and rings spreading) and banks of mist
//    drifting low over the ground in heavy rain and blizzards (NS_DIMist), lit by what's round them.
//  - The cover picture (FCoverGrid): the height rain stops at in each 50 cm cell over 64 m round the
//    camera, from line traces straight down (a few hundred a frame, off the game thread), sent to the
//    material as a texture: rain stops at the roof's edge, stays out of the shed, the cabs and from under
//    the trucks, and you can stand in the shed and watch it fall outside the door.
//  - The lying snow (M_DISnowCover, Tools/weather/snow_cover.hlsl): a post-process over the lit scene,
//    whitening what faces the sky by MPC_Weather's depths, drifted, kept out from under cover by the same
//    cover picture, packed and grey in the wheels' tracks (the ground's rut picture), slush in a thaw.
//  - Drips and runs of water off roof edges, gutters, truck sills and mirrors (and their splashes), and
//    spray lifting off in heavy rain: short-lived droplets on an instanced mesh wearing
//    /Game/Weather/M_DIRainSprite (and the splashes too, if NS_DIRainSplash isn't there).
//
// How many drops: -DIRainDrops=<n> (the near layer, 16000 by default), times the quality setting.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Weather/Precip.h"
#include "WorldCollision.h"
#include "DIWeatherFx.generated.h"

class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class UTexture2D;
class UPostProcessComponent;
class UMaterialParameterCollection;
class UNiagaraComponent;
class UNiagaraSystem;

UCLASS(NotPlaceable, Transient)
class ADIWeatherFx : public AActor
{
	GENERATED_BODY()

public:
	ADIWeatherFx();
	// For the tests: whether the snow's marks reach the materials (the render targets are there), and how many
	// uploads of them have gone.
	bool MarksShown() const { return TrackRT != nullptr; }
	int32 MarksUploads() const { return MarksSent; }
	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;

	// For the log and the tests: drops drawn now (both layers), splashes and drips in the air.
	int32 DropsShown() const { return Shown; }
	int32 BitsShown() const { return Bits.Num(); }
	// 0 under a roof .. 1 out under the sky (eased).
	float OpenToSky() const { return Open; }
	// 0..1 the ground mist and spray in heavy rain or a blizzard (ADISky thickens the fog near the ground).
	float Mist() const { return (float)Look.Mist; }
	// The look now (how much falls, rain or snow), for the tests and the HUD.
	const DeadIronSim::FPrecipLook& GetLook() const { return Look; }
	// The cover picture, for anything else that wants to know what is under cover (the lying snow's look).
	const DeadIronSim::FCoverGrid& Cover() const { return Grid; }
	UTexture2D* CoverTexture() const { return CoverTex; }
	// Whether rain or snow could fall on this point now (in the cover picture's window and not under cover).
	bool OpenAt(const FVector& At) const;
	// Whether the lying snow's look is on (snow lies).
	bool SnowShown() const { return bSnowShown; }
	// Whether the rain and snow are the Niagara systems (else the fallback quads), and the ground mist too.
	bool UsesNiagara() const { return bNiagara; }
	bool MistIsParticles() const { return MistNs != nullptr; }
	bool SplashesAreParticles() const { return SplashNs != nullptr; }

	// The quality setting (Settings > Graphics > Rain and snow): the share of drops drawn, 0.25 .. 1.
	static void SetQuality(float Share);
	static float GetQuality();

private:
	// --- The falling rain and snow ---
	struct FLayer
	{
		UProceduralMeshComponent* Mesh = nullptr;
		UMaterialInstanceDynamic* Mid = nullptr;
		int32 Count = 0;
		double Half = 1300.0, Below = 400.0, Above = 1000.0, Nearest = 120.0;
		FVector4 Fade = FVector4(100.0, 250.0, 1000.0, 1300.0);
		bool bShown = false;
	};
	FLayer NearLayer, FarLayer;
	UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Keep;   // the layers' meshes and materials, kept from the GC
	DeadIronSim::FPrecipLook Look;
	FVector3d Drift = FVector3d::ZeroVector;   // cm the wind has carried the drops and they have fallen, all told
	double CurtainPhase = 0.0;
	int32 Shown = 0;
	bool MakeLayer(FLayer& L, const TCHAR* Name, int32 Count, double Half, double Below, double Above, UMaterialInterface* Mat);
	void DrawLayer(FLayer& L, bool bFar, const FVector& Wind, double Gust, double WindDirX, double WindDirY, double Seconds);

	// --- The Niagara systems (null when not built: the layers above stand in) ---
	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> RainNs = nullptr;
	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> SnowNs = nullptr;
	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> SplashNs = nullptr;
	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> MistNs = nullptr;
	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> RunoffNs = nullptr;
	bool bNiagara = false;
	double RainQuiet = 0.0, SnowQuiet = 0.0, SplashQuiet = 0.0, MistQuiet = 0.0, RunoffQuiet = 0.0;   // seconds each has had nothing to do
	UNiagaraComponent* MakeNiagara(const TCHAR* Name);
	void CommonNiagara(UNiagaraComponent* C);
	void Wake(UNiagaraComponent* C, bool bNeeded, double& Quiet, float Dt);
	void TickNiagara(float Dt, const FVector& Wind, double Gust, double WindDirX, double WindDirY, double SnowCmH);

	// --- The lying snow in the materials (DIWeatherSnow.cpp, Docs/Weather.md "Lying snow") ---
	// The tracks and prints (Sim/Weather/SnowField.h) and the cover picture with its drifts, sent to the two
	// render targets the ground's, roofs' and trucks' materials read (MF_DISnowSurface); boots pressing.
	UPROPERTY(Transient) TObjectPtr<class UTextureRenderTarget2D> TrackRT = nullptr;
	UPROPERTY(Transient) TObjectPtr<class UTextureRenderTarget2D> CoverRT = nullptr;
	struct FFeet
	{
		FVector Last = FVector::ZeroVector;
		double Walked = 0.0;
		bool bLeft = false;
	};
	TMap<TWeakObjectPtr<class APawn>, FFeet> Feet;
	double DriftIn = 0.0;
	int32 MarksSent = 0;
	void MakeSnowSurfaces();
	void TickSnowSurfaces(float Dt, const class ADIWeather* Weather);
	void TickFeet(const class ADIWeather* Weather, bool bSnow, bool bMud);
	void WorkDrifts(const class ADIWeather* Weather);
	void SendMarks();

	// --- The cover picture ---
	DeadIronSim::FCoverGrid Grid;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> CoverTex = nullptr;
	int32 TracesOut = 0;
	double SendIn = 0.0;
	void TickCover(float Dt);
	void SendCover();
	void OnCoverTrace(const FTraceHandle& Handle, FTraceDatum& Datum, int32 Cx, int32 Cy, float EyeZ);

	// --- Splashes, drips and spray: short-lived droplets, simulated here, drawn back to front ---
	struct FBit
	{
		FVector Pos = FVector::ZeroVector, Vel = FVector::ZeroVector;
		float Age = 0.0f, Life = 0.5f, Size0 = 5.0f, Size1 = 10.0f, Alpha = 0.2f, Seed = 0.0f, Gravity = 980.0f, Soft = 0.1f;
		float StopZ = -1.0e7f;   // a drip ends (with a splash) when it reaches this height
		bool bStreak = false;    // drawn as a streak along its way (a drip), else a round droplet or puff
	};
	TArray<FBit> Bits;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Puffs = nullptr;
	int32 PuffPool = 0, PuffsDrawn = 0;
	double SplashDebt = 0.0, DripDebt = 0.0;
	// The roofs and sills dripping round the camera (from the cover picture, looked for twice a second),
	// and how wet they still are once the rain stops (they drip on for a few minutes).
	TArray<DeadIronSim::FCoverGrid::FEdge> Eaves;
	double EavesIn = 0.0;
	float RoofWet = 0.0f;
	void TickSplashes(float Dt);
	void TickDrips(float Dt);
	void Splash(const FVector& At, float Strength);
	void SimulateBits(float Dt);
	void DrawBits();

	// Where the camera is and how it's moving; and how open to the sky it is.
	FVector Eye = FVector::ZeroVector, EyeVel = FVector::ZeroVector, LastEye = FVector::ZeroVector;
	bool bHaveEye = false;
	float PxAngle = 0.0006f;   // one drawn pixel's width at 1 cm
	// The nearest truck (the drops pinging off her): her body's middle and half size, her own frame.
	TWeakObjectPtr<class ADITruck> NearTruck;
	FVector NearMid = FVector::ZeroVector, NearHalf = FVector::ZeroVector;
	double TruckIn = 0.0;
	void FindTruck(float Dt);
	float Open = 1.0f, OpenTarget = 1.0f;
	double ShelterCheckIn = 0.0;

	// --- The lying snow's look (M_DISnowCover, a post-process over everything, on while snow lies) ---
	UPROPERTY(Transient) TObjectPtr<UPostProcessComponent> SnowPost = nullptr;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SnowMid = nullptr;
	UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> GroundMpc = nullptr;
	bool bSnowShown = false;
	void TickSnowCover(const class ADIWeather* Weather);

	void Make();
	bool bMade = false;
};
