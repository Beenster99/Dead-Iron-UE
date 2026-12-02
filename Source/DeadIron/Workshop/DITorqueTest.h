// The hands-off check of the torque wrench (Docs/Workshop.md "Torque"), for Tools/torque_test.ps1 on the
// PC: the game alone on a map, -DITorqueTest. The player's own keys are pressed (simulated), as a person
// would. Each step logs "DI TEST PASS torque:<step>" or "DI TEST FAILED torque:<step>: why"; it ends
// "DI TEST PASS torque" and quits.
//
//   inhand   key 2 puts the torque wrench in hand: the real model (SM_Spanner) with its Lcd socket, its
//            LCD drawn, showing the target (50 Nm)
//   adjust   three notches of the mouse wheel up set it to 65 Nm and one down to 60, and the LCD says so
//   aim      a Ranger in the bay, a bolt of hers taken out; standing at it, looking at it
//   slack    the wrench set to half the bolt's torque and the right mouse held: the reading climbs, the
//            LEDs light, it beeps at the target, and the bolt goes in, but slack
//   pullup   set to the bolt's torque and held again: it beeps and the bolt is no longer slack
//   label    (pointed at in aim) the bolt's name is written over its ring, from the data's readable label
//            ("Driver's door: bolt"), and the line above the hot bar doesn't name it again
//   wheel    a wheel nut of hers (the person, 1 Dec 2026: "please add bolts for all of the wheels"): the
//            wheel named "Wheel0" as a packaged game spells it, its nut out, stood at and pointed at: named
//            "Front left wheel: wheel nut" over its ring, one nut fewer drawn on her wheel, and done up
//            again with the wrench set to the Ranger's wheel nuts' 450 Nm
//   wheel-stays  (the person, 0.8.0: "the wheels can be unbolted but not removed") every nut of that wheel
//            out, her corner on the floor: the line says "Jack that corner up first" and left mouse leaves it on
//   wheel-jack   a jack under that axle end, pumped till the host finds her wheel clear of the floor
//   wheel-off    the wrench still in hand, the line offers "Left mouse: take off the ..." and left mouse lifts
//            the wheel off into the player's hands
//   wheel-on     carried, its place glows and offers it; left mouse puts it back, its nuts all out to go in
#pragma once

#include "CoreMinimal.h"
#include "Game/DIKeys.h"
#include "GameFramework/Actor.h"
#include "DITorqueTest.generated.h"

class ADICharacter;
class ADITruck;
class UDITeardownComponent;
class UDIWorkshopHands;

UCLASS(NotPlaceable, Transient)
class ADITorqueTest : public AActor
{
	GENERATED_BODY()

public:
	ADITorqueTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	int32 Step = 0;
	double StepAge = 0.0;
	bool bDone = false, bAll = true, bTapped = false;
	int32 Notches = 0;
	TWeakObjectPtr<ADITruck> Truck;
	FName Part;
	int32 Bolt = -1;
	double Spec = 0.0;
	int32 BeepsWas = 0;
	int32 ClicksWas = 0;
	int32 MostLit = 0;
	bool bSawClimb = false;
	bool bWheel = false;   // FindBolt: a wheel nut (else any other bolt)
	int32 NutsWere = 0;
	bool bWheelClicked = false, bWheelAimed = false;
	float JackWas = 0.f;
	double JackStill = 0.0, JackSettle = -1.0;
	TSet<EDIKey> Held;
	TArray<TPair<EDIKey, int32>> Taps;

	ADICharacter* Player() const;
	UDIWorkshopHands* Hands() const;
	UDITeardownComponent* Teardown() const;
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	void Key(EDIKey K, bool bDown);
	void Tap(EDIKey K);
	// A bolt of hers that can be got at and seen: out with the wrench, and the player stood looking at it.
	bool FindBolt(FString& Why);
	// Looking at that bolt again from the player's own view (the camera caught up): false if the line
	// from there doesn't meet it.
	bool ReAim(FString& Why);
	void Watch();
	FString Seen() const;
};
