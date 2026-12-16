// The workshop effects' hands-off check (Docs/WorkshopFx.md "Tests"; Tools/workfx_test.ps1):
//   -DIWorkFxCheck   on any map (the packaged estate too):
//     workfx:contract:<NS>  every authored system loads from /Game/Authored/Niagara/Workshop and exposes each user
//                           parameter of its contract (Fx/DIAuthoredFx) with the right type;
//     then a Ranger stood in front of the player and each system shown against her side for six seconds,
//     fed as the game feeds it, filmed from beside it (Saved/Screenshots/workfx_<name>.png, the picture
//     judged on screen against its reference before a merge), and its cost measured:
//     workfx:<name>         shown with no error, at 58 fps or better, costing under its budget against the
//                           same view with nothing shown (blast 1.5 ms, the rest 1.0 ms).
//     workfx:oilwet         the oil can sprayed on a rusty Ranger wing laid on the ground (Leak/DIOilSpots, as
//                           Kit/DIOilSquirt does) wets it as real oil does: measured off the screen (sRGB undone,
//                           fixed exposure) under a lamp placed where the eye sees its reflection, the spot (aimed at the rustiest
//                           patch in view) has a median at most OilDarkWant of the dry rust's, and the glint the lamp adds at least
//                           OilGlossWant times what it adds on dry rust (the person, 16 Dec 2026: "oil is hard to see
//                           against rust"). Saved/Screenshots/workfx_oilwet_dry.png and _wet.png.
// Each logs "DI TEST PASS <step>" or "DI TEST FAILED <step>: why"; "DI TEST PASS workfx" at the end. Then it quits.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIWorkFxCheck.generated.h"

class ACameraActor;
class ADILoosePart;
class ADITruck;
class UNiagaraComponent;
class UPointLightComponent;

UCLASS(NotPlaceable, Transient)
class ADIWorkFxCheck : public AActor
{
	GENERATED_BODY()

public:
	ADIWorkFxCheck();
	virtual void Tick(float DeltaSeconds) override;
	static bool IsAsked();

	static constexpr double Settle = 1.5, Each = 6.0, Timeout = 270.0, MinFps = 58.0;
	static constexpr double OilDarkWant = 0.6, OilGlossWant = 1.5;

private:
	struct FCase
	{
		FString Name;          // blast, paint, oil, weld, drip, spray
		const TCHAR* System;   // NS_DI...
		double BudgetMs = 1.0;
		double CameraCm = 250.0;
	};
	TArray<FCase> Cases;
	int32 Case = -2;           // -2: finding her; -1: the cost of nothing shown
	double Age = 0, CaseAt = 0, Clock = 0, Owed = 0;
	bool bShot = false, bAllOk = true, bDone = false;
	TArray<float> Times;
	double BaseMs = 0;         // this view, with nothing shown
	double PictureMs = 0;      // the longest frame while the picture was taken
	bool bBare = false;        // timing this view before its effect is shown
	FVector Subject = FVector::ZeroVector, Out = FVector::RightVector, Floor = FVector::ZeroVector;
	TWeakObjectPtr<ADITruck> Truck;
	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Camera;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> Fx;
	// The oil-wet case: the rusty wing, where the jet meets its top, the lamp and the measuring capture.
	TWeakObjectPtr<ADILoosePart> Wing;
	TWeakObjectPtr<UPrimitiveComponent> WingFace;
	FVector WetAt = FVector::ZeroVector, WetNormal = FVector::UpVector, WetEye = FVector::ZeroVector;
	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> Glint;
	double DryMean = -1, DryPeak = -1, WetMean = -1, WetPeak = -1;
	bool bWingFailed = false;
	bool bNoJet = false, bNoSpots = false, bNoLamp = false;

	void Pass(const FString& Step);
	void Fail(const FString& Step, const FString& Why);
	void Quit();
	bool FindTruck();
	void Start(int32 Index);
	void Feed(const FCase& C, float Dt);
	void Judge(const FCase& C);
	bool LayWing();
	// The screen asked for as a screenshot hands its pixels here (as the water test's: no synchronous
	// read-back, which stalled the game twice on 16 Dec); then the middle's mean and 98th-centile
	// luminance (linear).
	void Ask(int32 Which);
	bool Pictures(bool bDry, double In);
	void Captured(int32 Width, int32 Height, const TArray<FColor>& Colors);
	bool Measure(const TArray<FColor>& Raw, FIntPoint Size, double& Mean, double& Peak, const TCHAR* Shot);
	FDelegateHandle CaptureHook;
	int32 Asked = 0;          // 0 none; asked: 1 dry, 2 dry lit, 3 oiled, 4 oiled lit
	TArray<FColor> Got;
	FIntPoint GotSize = FIntPoint::ZeroValue;
	bool bGot = false;
	TArray<double> Unlit;     // the last lamp-off picture's disc
	FIntPoint SpotPx = FIntPoint::ZeroValue;   // where on the screen the oil goes and is measured
	static double Mean(const TArray<float>& T);
};

// Spawns the check when the command line asks for it.
UCLASS()
class UDIWorkFxCheckSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
};
