// The hands-off check of carrying a part off a truck (Docs/Workshop.md "Carrying"), for
// Tools/workshop/part_carry_test.ps1 on the PC: the game alone on a map, -DIPartCarryTest. A Ranger's rear
// wing is laid on the floor in front of the player, loose, as if just taken off her; the player's own keys
// are pressed (simulated), as a person would. Each step logs "DI TEST PASS partcarry:<step>" or
// "DI TEST FAILED partcarry:<step>: why"; it ends "DI TEST PASS partcarry" and quits.
//
//   part      the wing is there, loose, on the floor, light enough to lift
//   pickup    looking at it, one left mouse click puts it in their hands, and it stays there (0.5.0: it
//             went straight back down at their feet)
//   square    turned to the open floor, the orange square shows and a notch of the mouse wheel puts it further off
//   putdown   a second left mouse click puts it down where the square showed, and their hands are empty
// Then the same rule on a hinged panel of a Ranger ordered to the bay (the person, 2026-11-30: "All objects
// in hand and moved should follow the same rule"):
//   hingeclick  with its fixings in, one click opens it (it isn't taken off, nothing comes to hand)
//   liftoff     its fixings out, one click lifts it off into their hands, and it stays there
//   hingedown   the next click puts it down at the square
//   nuts        her front left wheel's nuts are drawn on its studs, and one undone comes off it
#pragma once

#include "CoreMinimal.h"
#include "Game/DIKeys.h"
#include "GameFramework/Actor.h"
#include "DIPartCarryTest.generated.h"

class ADICharacter;
class ADILoosePart;
class UDIWorkshopHands;

UCLASS(NotPlaceable, Transient)
class ADIPartCarryTest : public AActor
{
	GENERATED_BODY()

public:
	ADIPartCarryTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	int32 Step = 0;
	double StepAge = 0.0;
	bool bDone = false, bAll = true, bTapped = false;
	TWeakObjectPtr<ADILoosePart> Part;
	TWeakObjectPtr<class ADITruck> Truck;
	FName Panel;
	bool bWasOpen = false;
	FVector Foot = FVector::ZeroVector;
	float ReachWas = 0.f;
	TSet<EDIKey> Held;
	TArray<TPair<EDIKey, int32>> Taps;

	ADICharacter* Player() const;
	UDIWorkshopHands* Hands() const;
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	void Key(EDIKey K, bool bDown);
	void Tap(EDIKey K);
	bool SpawnPart(FString& Why);
	bool LookAt(AActor* A, float Dist);
	// Stand beside her, off the panel's side, looking at it.
	bool LookAtPanel(FString& Why);
};
