// The ground and workshop kits' hands-off check (Docs/VehicleUpgrades.md, plan stage V5 part C), alone on
// the estate (Tools/role_kits_test.ps1):
//
//   -DIRoleKitTest
//
// A box trailer is ordered and the workshop fit-out goes on her: a field press rides in her (attached to
// her, found as a press, a look at its bed lands on it), a bent wing is laid in it and pumped straight
// there, away from the shed's own press. A Drover is ordered and the dozer blade and recovery spade go on
// her: driven forward with the blade down it is drawn let down and levels as she goes (its strokes
// counted); stopped with the spade down, its teeth are in. Each step logs "DI TEST PASS rolekit:<step>" or
// "DI TEST FAILED rolekit:<step>: why"; the run quits when done.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIRoleKitTest.generated.h"

class ADILoosePart;
class ADITruck;

UCLASS(NotPlaceable, Transient)
class ADIRoleKitTest : public AActor
{
	GENERATED_BODY()

public:
	ADIRoleKitTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	double Age = 0.0, StepAt = 0.0, PumpAt = 0.0;
	bool GenChecked = false, bFitOutOff = false;
	int32 Step = 0;
	FVector BladeRest = FVector::ZeroVector;
	// (The Drover's fit-out, 15 Dec 2026: its boom luffed, its own legs, a locker.)
	double Reach0 = 0.0, Rated0 = 0.0, Z0 = 0.0;
	int32 Spaces0 = 0;
	TWeakObjectPtr<ADITruck> Trailer, Dozer, Wayfarer;
	TWeakObjectPtr<ADILoosePart> Wing;
	void Pass(const FString& What);
	void Fail(const FString& What, const FString& Why);
	void Next() { ++Step; StepAt = Age; }
	void Quit();
};
