// The hands-off check of carrying, pushing and putting down (Docs/Gear.md), for Tools/gear/gear_test.ps1
// on the PC: the game alone on a map with the shed, -DIGearTest. Every upgrade is granted first so the
// shed's equipment shows. The player's own keys are pressed (simulated), as a person would. Each step logs
// "DI TEST PASS gear:<step>" or "DI TEST FAILED gear:<step>: why"; it ends "DI TEST PASS gear" and quits.
//
//   found     the shed's equipment found and movable: something carried and something pushed
//   pickup    looking at an axle stand (or another carried piece), left mouse picks it up: it's in front of
//             them, with no collision, and their hands are busy
//   square    the orange square shows, and a notch of the mouse wheel puts it further off
//   putdown   left mouse puts it down where the square showed: there, upright, on the floor
//   push      looking at the tool chest (or another pushed piece), left mouse held while walking 2.5 s:
//             it comes along in front of them, on the floor; letting go of the button leaves it
//   kit       a jerry can in their hands: left mouse puts it down at its square (as every held thing)
//   save      the save's text names each moved piece, and loading a line puts it there
#pragma once

#include "CoreMinimal.h"
#include "Game/DIKeys.h"
#include "GameFramework/Actor.h"
#include "DIGearTest.generated.h"

class ADICharacter;
class UDICarryHands;

UCLASS(NotPlaceable, Transient)
class ADIGearTest : public AActor
{
	GENERATED_BODY()

public:
	ADIGearTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	int32 Step = 0;
	double StepAge = 0.0;
	bool bDone = false, bAll = true, bTapped = false;
	TWeakObjectPtr<AActor> Carried, Pushed, Can;
	FVector From = FVector::ZeroVector;
	FTransform Want;
	float ReachWas = 0.f;
	FString NoRoom;   // (what stood in the way of the first side LookAt tried, for the failure line)
	TSet<EDIKey> Held;
	TArray<TPair<EDIKey, int32>> Taps;

	ADICharacter* Player() const;
	UDICarryHands* Hands() const;
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	void Key(EDIKey K, bool bDown);
	void Tap(EDIKey K);
	// Stands the player Dist cm from A's middle, on the way from Side, looking at its middle.
	bool LookAt(AActor* A, float Dist);
	bool OnFloor(const AActor* A, FString& Why) const;
	FString LookMeets(const AActor* A) const;
	float OpenYaw(const AActor* Thing) const;
	FString InTheSquare(const AActor* Thing) const;
};
