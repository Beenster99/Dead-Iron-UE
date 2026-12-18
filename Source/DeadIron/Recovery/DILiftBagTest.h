// The lifting bag, hands off (Docs/Recovery.md "The lifting bag"), for Tools/liftbag_test.ps1 on the PC: -DILiftBagTest.
// With the player's own keys pressed (simulated), as a person would:
//   setup     a Scout of its own on the shed's truck bay, laid on its side; nothing rights it by itself
//   nokey     Backspace near it does nothing (the old auto-right is gone)
//   lay       the bag from the backpack in hand, looking at the Scout: the prompt offers to lay it, a left click lays it
//   pump      the foot pump in hand, looking at the bag, left click held: the bag rises and pushes, and the Scout comes
//             back onto its wheels inside three minutes
//   hoseon    the pump put away (its hose comes off it), empty hands at the bag's hose, a left click: on the Scout's exhaust
//   hoseoff   a left click there again: its hose off, it lets down
//   rollup    a left click on the let-down bag: rolled up, none left laid
// Logs "DI TEST PASS liftbag:<step>" / "DI TEST FAILED liftbag:<step>: why", then "DI TEST PASS liftbag" and quits.
#pragma once

#include "CoreMinimal.h"
#include "Game/DIKeys.h"
#include "GameFramework/Actor.h"
#include "DILiftBagTest.generated.h"

class ADICharacter;
class ADITruck;

UCLASS(NotPlaceable, Transient)
class ADILiftBagTest : public AActor
{
	GENERATED_BODY()

public:
	ADILiftBagTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	int32 Step = 0;
	double StepAge = 0.0, Age = 0.0;
	bool bDone = false, bAll = true, bWorking = false;
	float MostLoad = 0.f, MostLift = 0.f;
	float GroundFeetZ = 0.f; // (where the player last stood on the floor: LookAt stands them at that height)
	TWeakObjectPtr<ADITruck> Scout;
	TSet<EDIKey> Held;
	TArray<TPair<EDIKey, int32>> Taps;
	ADICharacter* Player() const;
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	void Next();
	void Key(EDIKey K, bool bDown);
	void Tap(EDIKey K);
	// The player stood Back cm from At on the side toward From, looking at At.
	void LookAt(const FVector& At, const FVector& From, float Back);
};
