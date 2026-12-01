// The hands-off check of lying down and the creeper (Docs/Lie.md), for Tools/lie_test.ps1 on the PC: the
// game alone on the estate, -DILieTest. Every upgrade is granted first so the creepers show. The player's own
// keys are pressed (simulated), as a person would. Each step logs "DI TEST PASS lie:<step>" or
// "DI TEST FAILED lie:<step>: why"; it ends "DI TEST PASS lie" and quits.
//
//   floor     the lie key on open floor: lying, on no creeper, the capsule down to a ball, the eyes by the floor
//   shuffle   walking while lying: they shuffle along, slower than a walk
//   getup     the lie key again: standing, the capsule back to its height
//   under     lying under a truck (beside her pit, if she is over it): no room to stand, and the key won't get
//             them up there
//   slideout  shuffling out sideways: room again, and the key gets them up
//   creeper   looking at a creeper's pad, a left click: lying on it, it under them
//   roll      walking on it: they roll along faster than a shuffle, and it comes with them
//   getoff    the lie key: standing, the creeper free and left where they got off, flat on the floor
#pragma once

#include "CoreMinimal.h"
#include "Game/DIKeys.h"
#include "GameFramework/Actor.h"
#include "DILieTest.generated.h"

class ADICharacter;
class ADITruck;

UCLASS(NotPlaceable, Transient)
class ADILieTest : public AActor
{
	GENERATED_BODY()

public:
	ADILieTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	int32 Step = 0;
	double StepAge = 0.0;
	bool bDone = false, bAll = true, bTapped = false, bOrdered = false;
	TWeakObjectPtr<AActor> Creeper;
	TWeakObjectPtr<ADITruck> Truck;
	FVector From = FVector::ZeroVector, Way = FVector::ForwardVector;
	TSet<EDIKey> Held;
	TArray<TPair<EDIKey, int32>> Taps;

	ADICharacter* Player() const;
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	void Key(EDIKey K, bool bDown);
	void Tap(EDIKey K);
	// A way across the floor with Dist cm clear for the player's capsule as it is now (zero if none).
	FVector FreeWay(float Dist) const;
	// The floor's height under a point (ignoring trucks and the player).
	bool FloorAt(const FVector& At, float& OutZ) const;
	FVector TruckMiddle() const;
	float EyeOverFeet() const;
	float StandHalf() const;
};
