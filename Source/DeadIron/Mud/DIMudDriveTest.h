// The flung mud's drive check (Docs/Mud.md), on the estate (Tools/mud_drive_test.ps1):
//
//   -DIMudDriveTest   [-DIMudDriveRealGround: no bog, the estate's own ground as the weather left it]
//
// A Ranger is stood near the player and started; the ground for 40 m round her is made a bog (softness
// 0.85, bare earth: the level's own ground wrapped, its heights kept) and she drives off in four-wheel drive,
// 6 s crawling in low first (her tyres load up), 6 s in low third, 6 s in high second with her foot down
// (the loaded tyres spin up in the bog and sling it off). A camera rides beside her near-side rear wheel,
// out from her side and a little behind it, so her tyre's clods, globs and spray are on screen, with three
// pictures, one a stage, taken when the most mud is in the air (Saved/Screenshots/.../mud_drive_wheel_1..3.png);
// then she stops, the ground is given back, and a picture of her side (mud_drive_body.png) shows what has built
// up on her. Her coat is read back from the GPU (the Niagara system keeps it) for how much is on her and
// where: her sill, her arches, her ends. And what the eye sees: three views of her alone (her near rear wheel
// side on, her near side, her cab from her driver's seat), each taken clean before she drives and again after,
// in her surfaces' own colour (the scene's base colour, so the light doesn't count), each pixel of her placed
// by its depth into her tyre, her rim, her arch, her sill or her cab: the share of each turned to mud against
// a least share (none in her cab), mud_look_<view>.png. "DI TEST PASS|FAILED muddrive:<step>" for start,
// niagara, fling (clods, globs and spray flew), coat (mud stuck to her, where), wall (a wall put up along her far side
// at 13 s kept her mud: FDIMudStuck's decals), look and moved; the run quits
// when done.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Vehicle/Ground.h"
#include "Vehicle/DITruck.h"
#include "DIMudDriveTest.generated.h"

class ACameraActor;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

UCLASS(NotPlaceable, Transient)
class ADIMudDriveTest : public AActor
{
	GENERATED_BODY()

public:
	ADIMudDriveTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	static constexpr double BogSoft = 0.85, BogRadius = 40.0;
	FName Kind = TEXT("ranger"); // the truck driven (-DIMudDriveKind=)
	double DriveFor = 18.0;      // s in the bog (-DIMudDriveFor=; past 18 s she drives round in a circle)
	int32 CoverMarks = 0;
	int32 EndShots = 0;
	bool bFast = false;          // -DIMudDriveFast: high gears, foot down, straight on (her mud at speed)          // her body and close shots once she has stopped
	int32 SeqShot = -1, SeqFrame = 0; // the slow-motion frame sequence of a glob off the tread (mud_drive_seq_NN)        // of the cover timeline (0, 30, 60, 120 s) logged

private:
	double Age = 0.0, StepAt = 0.0;
	int32 Step = 0, Tried = 0, Shots = 0;
	TWeakObjectPtr<ADITruck> Truck;
	FDITruckControls Controls;
	FVector StartAt = FVector::ZeroVector;
	int32 MostBits = 0, MostGlobs = 0;
	double FlingLogAt = -1.0;          // when each wheel's fling was last logged
	TArray<int32> FlingBitsAt;         // and how many bits each had let go by then
	int64 GlobsAtStart = 0;
	FVector DaubAt = FVector::ZeroVector, DaubN = FVector::ZeroVector; // her design frame
	double FrameTime = 0.0;
	int32 Frames = 0;
	// The bog: the ground she had, softer within BogRadius of where she started (sim's x, z).
	struct FBog final : DeadIronSim::ITerrain
	{
		const DeadIronSim::ITerrain* Inner = nullptr;
		double X = 0, Z = 0;
		bool In(double Px, double Pz) const { return (Px - X) * (Px - X) + (Pz - Z) * (Pz - Z) < BogRadius * BogRadius; }
		double Height(double Px, double Pz) const override { return Inner->Height(Px, Pz); }
		DeadIronSim::V3 Normal(double Px, double Pz) const override { return Inner->Normal(Px, Pz); }
		double Softness(double Px, double Pz) const override { return In(Px, Pz) ? FMath::Max(BogSoft, Inner->Softness(Px, Pz)) : Inner->Softness(Px, Pz); }
		int Surface(double Px, double Pz) const override { return In(Px, Pz) ? int(DeadIronSim::SurfaceEarth) : Inner->Surface(Px, Pz); }
		bool SnowAt(double Px, double Pz, DeadIronSim::SnowPatch& Out) const override { return Inner->SnowAt(Px, Pz, Out); }
		void ObstaclesNear(double Px, double Pz, double R, std::vector<DeadIronSim::Obstacle>& Out) const override { Inner->ObstaclesNear(Px, Pz, R, Out); }
	};
	FBog Bog;
	bool bBog = false, bShotThisStage = false, bStartShot = false;
	int32 Staged = -1;
	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Cam;
	UPROPERTY(Transient)
	TObjectPtr<class UStaticMeshComponent> Wall; // along her far side from 13 s: her mud must stick to it
	// The look check: one view of her, taken clean and again muddy.
	struct FLookShot
	{
		TArray<FLinearColor> Colour, Depth;
		FVector Eye = FVector::ZeroVector, Fwd = FVector::ForwardVector, Right = FVector::RightVector, Up = FVector::UpVector;
		FTransform Her; // where she was when it was taken
	};
	static constexpr int32 LookViews = 3, LookW = 640, LookH = 360;
	static constexpr float LookFov = 60.f;
	FLookShot Clean[LookViews];
	TSet<FName> HiddenClean; // her parts hidden when the clean shots were taken
	bool bLookClean = false;
	bool bCrowded = false; // the yard filled with more trucks than coat tiles before she comes
	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> LookCap;
	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> LookColour;
	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> LookDepth;
	bool LookView(int32 View, FVector& Eye, FVector& At) const;
	bool Shoot(int32 View, FLookShot& Out, bool bSave);
	// Compares her muddy views with her clean ones; false (and Fail) if any area falls short.
	bool LookCheck();
	void Pass(const FString& What);
	void Fail(const FString& What, const FString& Why);
	void Next() { ++Step; StepAt = Age; }
	void Quit();
	void SetBog(bool bOn);
	void Aim(const FVector& Eye, const FVector& At);
	// Her nose's way along the ground, and the way out of her side towards the camera.
	FVector Ahead() const;
};
