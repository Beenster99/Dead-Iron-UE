// The lighting's reference pictures (the lighting plan's stage L0, Docs/Lighting.md "Reference moments"), taken
// hands off on the PC by Tools/lights/light_ref.ps1:
//
//   -DILightRef=all        every moment in Data/Lights/moments.json whose "map" is the level that is open
//   -DILightRef=a,b        only these
//   -DILightRefNoPath      the game's pictures and frame rates only (no path-traced truth: minutes quicker)
//   -DILightRefSpp=512     the path tracer's samples per pixel (default 512)
//
// For each moment it sets the date, the hour and the weather (the clock held still), stands a truck if asked
// (its lamps on or off), stands a camera, waits for the light to settle, and then:
//   fps     the frame rate over 4 s, average and 1% low                   -> logged
//   game    the picture as the game draws it                              -> Saved/LightRef/<id>_game.png
//   path    the same view path traced (the game paused, Unreal's path
//           tracer accumulating -DILightRefSpp samples)                   -> Saved/LightRef/<id>_path.png
// A moment with "walk" is the eye-adjustment check instead: the camera walks from "from" to "walk.to" and
// back, a picture every walk.every seconds (Saved/LightRef/<id>_walk_<nnn>.png), so the report can draw the
// picture's brightness against time (Tools/lights/light_ref_report.py: the step, the overshoot, the settle).
// Each moment logs "DI TEST PASS lightref:<id> ..." (with its fps) or "DI TEST FAILED lightref:<id>: why".
// A summary of every moment goes to Saved/LightRef/moments.json for the report. Then it quits.
//
// UDILightRefSubsystem starts it when the command line asks (in a game, not the editor).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "DILightRef.generated.h"

class ACameraActor;
class ADITruck;

UCLASS(NotPlaceable, Transient)
class ADILightRef : public AActor
{
	GENERATED_BODY()

public:
	ADILightRef();
	virtual void Tick(float DeltaSeconds) override;

	// How "from" and "look" are read: "world" [x m east, z m south, metres above the ground there],
	// "shed" [cm in the estate shed's frame: barn middle (0, 1300), open front to -y, floor z 0],
	// "truck" [cm in the moment's truck's frame: its nose -y, its left -x], "abs" [Unreal cm].
	enum class EFrame : uint8 { World, Shed, Truck, Abs };
	struct FMoment
	{
		FString Id, Map, Title, Proves, Weather, PreWeather;
		EFrame Frame = EFrame::World;
		FVector From = FVector::ZeroVector, Look = FVector(0, 100, 0);
		float Fov = 70.f, Clock = 13.f, Wait = 12.f, PreHours = 0.f;
		int32 Day = 0;   // day of the year (0: as the save has it)
		// A truck stood for it: kind, where (its own frame: world or shed), yaw (its nose's heading in degrees: in the
		// world 0 = east, 180 = west; in the shed 0 = nose to its open front), lamps on, cab light on.
		FString TruckKind;
		EFrame TruckFrame = EFrame::Shed;
		FVector TruckAt = FVector::ZeroVector;
		float TruckYaw = 0.f;
		bool bLamps = false, bCabLight = false, bPath = true;
		bool bWorkLights = false;   // the shed's work lights (stood plugged in for these pictures) on
		// The walk: to, seconds each way, held at each end, a picture every so many seconds.
		bool bWalk = false;
		FVector WalkTo = FVector::ZeroVector, WalkLookTo = FVector::ZeroVector;
		float WalkSeconds = 6.f, WalkHold = 6.f, WalkEvery = 0.2f;
	};
	static TArray<FMoment> LoadMoments(TArray<FString>& OutErrors);
	static FString OutDir();

	TArray<FMoment> Moments;
	bool bPathTrace = true;
	bool bProfileGpu = false;      // -DILightRefProfile: Unreal's GPU profile of each moment into the log
	bool bAlbedo = false;          // -DILightRefAlbedo: also each view's base colour (the G-buffer's albedo), <id>_albedo.png
	int32 Spp = 512;

private:
	UPROPERTY() TObjectPtr<ACameraActor> Camera;
	UPROPERTY() TObjectPtr<ADITruck> Truck;
	int32 Next = -1;
	double Age = 0.0, PhaseAt = 0.0;
	enum class EPhase : uint8 { Settle, Begin, Pre, Wait, Fps, Game, GameWrite, Albedo, AlbedoWrite, Path, PathWrite, Walk, Done } Phase = EPhase::Settle;
	FString Pending;
	TArray<float> Frames;          // frame times (s) while measuring
	double GpuMs = 0.0, GameMs = 0.0, RenderMs = 0.0;   // summed while measuring (the GPU's, the game and render threads')
	int32 PathFrames = 0;          // frames drawn since the path tracer started
	int32 AlbedoFrames = 0;        // frames drawn since the base-colour view went on
	int32 DlssWas = -1;            // r.NGX.DLSS.Enable before the base-colour shot (DLSS off for it), -1 none
	void RestoreDlss();
	int32 WalkShot = 0;
	double NextWalkShot = 0.0;
	int32 Passed = 0, Failed = 0;
	TArray<TSharedPtr<class FJsonValue>> Summary;
	TSharedPtr<class FJsonObject> Current;

	bool Exec(const FString& Cmd);
	FVector ToWorld(EFrame F, const FVector& P) const;
	bool ShedFrame(FVector& Origin, float& Yaw) const;
	void StandTruck(const FMoment& M);
	void PlaceCamera(const FVector& At, const FVector& LookAt, float Fov);
	// The path-traced picture's scene made the game's (plants in, light cards out, height fog on), and back.
	void PathParity(bool bOn);
	TArray<TPair<TWeakObjectPtr<class UPrimitiveComponent>, bool>> Toggled;
	int32 FogWas = -1;
	TMap<FString, FString> CVarWas;
	void Fail(const FString& Why);
	void Finish(bool bOk);
	void Quit();
};

UCLASS()
class UDILightRefSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override { return WorldType == EWorldType::Game; }
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	static bool Wanted();
};
