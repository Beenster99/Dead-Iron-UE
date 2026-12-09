// The canvas cloth check, hands off, alone (Tools/cloth/cloth_test.ps1; Docs/Physics.md "Cloth"). -DIClothTest on
// the Estate; it logs "DI TEST PASS cloth:<step>" or "DI TEST FAILED cloth:<step>: why" and quits.
//
//   stand   a Ranger stood in front of the player with her canvas tilt shown: her tilt has a Chaos Cloth
//           component with its asset, shown, simulating
//   calm    no wind (held at 0): after settling, every cloth point is within 12 cm of where the sheet lies
//           (pinned at the hoops, a little belly between)
//   wind    a held 12 m/s wind across her: the cloth moves (its points 1 cm or more from where they were calm, on
//           average over the free ones) and still keeps within 12 cm of the sheet
//   drive   she is shoved forward at 6 m/s: the cloth comes along with her (still within 12 cm of the sheet)
// On screen, a camera stands off her rear quarter looking at the tilt.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIClothTest.generated.h"

class ADITruck;
class UChaosClothComponent;

UCLASS(NotPlaceable, Transient)
class ADIClothTest : public AActor
{
	GENERATED_BODY()

public:
	ADIClothTest();
	virtual void Tick(float DeltaSeconds) override;
	static bool IsAsked();

private:
	int32 Step = 0;
	double StepAge = 0.0, Age = 0.0, SimFrom = -1.0;
	bool bDone = false, bAll = true, bPutOn = false;
	TWeakObjectPtr<ADITruck> Truck;
	TWeakObjectPtr<UChaosClothComponent> Cloth;
	TArray<FVector> Calm;   // (the cloth's points, in its frame, settled with no wind)
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	// Its simulated points now, in the cloth component's frame; and how far the furthest is from the sheet's.
	bool Points(TArray<FVector>& Out) const;
	FString Why() const;
	float FurthestFromSheet(const TArray<FVector>& Now) const;
	void LookAtTilt();
};

UCLASS()
class UDIClothTestSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
};
