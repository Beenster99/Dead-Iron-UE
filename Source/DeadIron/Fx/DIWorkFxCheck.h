// The workshop effects' hands-off check (Docs/WorkshopFx.md "Tests"; Tools/workfx_test.ps1):
//   -DIWorkFxCheck   on any map (the packaged estate too):
//     workfx:contract:<NS>  every authored system loads from /Game/Authored/Niagara/Workshop and exposes each user
//                           parameter of its contract (Fx/DIAuthoredFx) with the right type;
//     then a Ranger stood in front of the player and each system shown against her side for six seconds,
//     fed as the game feeds it, filmed from beside it (Saved/Screenshots/workfx_<name>.png, the picture
//     judged on screen against its reference before a merge), and its cost measured:
//     workfx:<name>         shown with no error, at 58 fps or better, costing under its budget against the
//                           same view with nothing shown (blast 1.5 ms, the rest 1.0 ms).
// Each logs "DI TEST PASS <step>" or "DI TEST FAILED <step>: why"; "DI TEST PASS workfx" at the end. Then it quits.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIWorkFxCheck.generated.h"

class ACameraActor;
class ADITruck;
class UNiagaraComponent;

UCLASS(NotPlaceable, Transient)
class ADIWorkFxCheck : public AActor
{
	GENERATED_BODY()

public:
	ADIWorkFxCheck();
	virtual void Tick(float DeltaSeconds) override;
	static bool IsAsked();

	static constexpr double Settle = 1.5, Each = 6.0, Timeout = 240.0, MinFps = 58.0;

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

	void Pass(const FString& Step);
	void Fail(const FString& Step, const FString& Why);
	void Quit();
	bool FindTruck();
	void Start(int32 Index);
	void Feed(const FCase& C, float Dt);
	void Judge(const FCase& C);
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
