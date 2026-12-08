// The exhaust's hands-off check (Docs/Exhaust.md "Tests"; Tools/exhaust_test.ps1), alone:
//   -DIExhaustTest   a Ranger stood in front of the player (any map: the packaged estate too), checked that
//                    her puffs wear M_DIExhaustSmoke, compiled (exhaust:material: never the checker-board),
//                    a camera stood beside her stack, then her smoke shown as each of the
//                    looks in turn (her exhaust component's preview), five seconds each:
//                      exhaust:black      a big old truck pulling hard: dark, thick
//                      exhaust:grey       a newer one just started from cold: pale grey, not blue
//                      exhaust:blue       burning oil: bluish
//                      exhaust:hot        boiling: steam off her radiator and heat haze
//                    each passes when its puffs are out, its colour is right and its fog volumes are lit
//                    in; a screenshot of each (Saved/Screenshots/exhaust_<look>.png). Then
//                      exhaust:perf       the frame time with her smoking black against none at all
//                                         (uncapped, VSync off), at 58 fps or better and costing under 2 ms.
// Each logs "DI TEST PASS <step>" or "DI TEST FAILED <step>: why"; "DI TEST PASS exhaust" at the end. Then it quits.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Exhaust/Exhaust.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIExhaustTest.generated.h"

class ADITruck;
class ACameraActor;
class UDIExhaustComponent;

UCLASS(NotPlaceable, Transient)
class ADIExhaustTest : public AActor
{
	GENERATED_BODY()

public:
	ADIExhaustTest();
	virtual void Tick(float DeltaSeconds) override;
	static bool IsAsked();

	static constexpr double Settle = 1.5, Each = 5.0, Timeout = 150.0;
	// exhaust:perf: at least this many fps with the smoke (58 allows for a frame held to a 60 Hz screen),
	// and the smoke dearer than none by at most this many ms.
	static constexpr double MinFps = 58.0, MaxCostMs = 2.0;

private:
	struct FCase
	{
		FString Name;
		DeadIronExhaust::ExhaustIn In;
		bool bClose = false;             // the camera 2.5 m from her pipe, level with it
		FVector Wind = FVector::ZeroVector; // m/s past her stack (driving), with bClose
	};
	FVector StackAt = FVector::ZeroVector, SideDir = FVector::RightVector, AheadDir = FVector::ForwardVector;
	void PlaceCamera(bool bClose);
	TArray<FCase> Cases;
	int32 Case = -1;
	double Age = 0, CaseAt = 0;
	bool bShot = false, bAllOk = true, bDone = false;
	int32 MostPuffs = 0, MostFog = 0;
	float MostHaze = 0.f;
	TArray<float> Times;
	double OffMs = 0, OnMs = 0, OnWorst = 0;
	int32 PerfStage = 0;
	TWeakObjectPtr<ADITruck> Truck, Own;
	TWeakObjectPtr<UDIExhaustComponent> Exhaust;
	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Camera;

	void Pass(const FString& Step);
	void Fail(const FString& Step, const FString& Why);
	void Quit();
	bool FindTruck();
	void Judge(const FCase& C);
	static double Mean(const TArray<float>& T);
	static double Worst(TArray<float> T);
};

// Spawns the check when the command line asks for it.
UCLASS()
class UDIExhaustSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
};
