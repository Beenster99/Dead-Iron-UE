// The hands-off check of the bolts you can see, the bolt that falls, and the place a carried part glows
// (Workshop/DIFallenBolt.h; the person, 30 Nov 2026: "the bolts need to be easier to see and actually animated
// as real bolts (like Dead Iron original). When we undo a bolt it should fall to the ground - the highlighter
// hoop should be a bit bolder. When we have a part in hand and walk to the car, when we are in a certain
// range the location of the part should highlight"). For Tools/bolt_test.ps1 on the PC.
//
//   -DIBoltTest           one copy, alone: its own player does the steps below
//   -DIBoltTest=host      hosts and does the steps; stays until the guest has gone (or two minutes)
//   -DIBoltTest=guest     joined: watches the host's player do them, as a co-op friend would see it
//
// The steps (host or alone), the player's own keys pressed (simulated), as a person would:
//   heads    a Ranger ordered to the bay: a steel head drawn on every bolt and screw of hers that is in
//            (SM_BoltHead / SM_ScrewHead imported)
//   aim      the torque wrench in hand (key 2), stood at one of her bolts, looking at it; her part glows
//   turn     left mouse held: the bolt is drawn turning, rising out of its hole, left out of the heads
//   fall     out: it drops (an SM_Bolt), comes to rest below its hole, on something, and her heads are one fewer
//            and it turns anticlockwise as seen at its head (a right-hand thread undone)
//   doup     the wrench at its torque, right mouse held: the bolt goes back in turning clockwise, its head is drawn again,
//            and the one that fell is gone from the floor
//   fitspot  a light part of hers taken off and carried (empty hands, key 1): 9 m off, no glow; within
//            reach of its place, its place glows (the part's own shape, where it goes)
//   fit      a left mouse click there puts it on
// The guest, watching the host's player:
//   heads    the Ranger's heads drawn on the guest's machine too
//   seeturn  the host's bolt drawn turning (rising) on the guest's machine
//   seefall  a bolt dropped on the guest's machine, and come to rest
//   seedoup  that bolt gone again once the host has done it back up
//
// Logs "DI TEST PASS bolts:<step>" / "DI TEST FAILED bolts:<step>: why", then "DI TEST PASS bolts" and quits.
#pragma once

#include "CoreMinimal.h"
#include "Game/DIKeys.h"
#include "GameFramework/Actor.h"
#include "DIBoltTest.generated.h"

class ADICharacter;
class ADIFallenBolt;
class ADILoosePart;
class ADITruck;
class UDITeardownComponent;
class UDIWorkshopHands;

UCLASS(NotPlaceable, Transient)
class ADIBoltTest : public AActor
{
	GENERATED_BODY()

public:
	ADIBoltTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	enum class EMode : uint8 { Solo, Host, Guest };
	EMode Mode = EMode::Solo;
	int32 Step = 0, Sub = 0;
	double StepAge = 0.0;
	bool bDone = false, bAll = true, bTapped = false;
	TWeakObjectPtr<ADITruck> Truck;
	FName Part;
	int32 Bolt = -1;
	double Spec = 0.0;
	int32 HeadsWas = 0;
	FVector SeatAt = FVector::ZeroVector;
	float MostLift = 0.f;
	bool bSawTurn = false, bSawHidden = false;
	// Which way the turning bolt was seen to go, about its way out (radians, summed frame to frame; in
	// Unreal's frame a positive turn about an axis pointing at you is clockwise): undo anticlockwise
	// (below 0), do up clockwise (above 0). The person, 1 Dec 2026.
	double TurnSeen = 0.0;
	FQuat PrevTurnQ = FQuat::Identity;
	bool bHavePrevTurn = false;
	void WatchTurnWay(const class UDIWorkshopHands* H);
	TWeakObjectPtr<ADIFallenBolt> Dropped;
	FName FitPart;
	TWeakObjectPtr<ADILoosePart> Loose;
	TSet<EDIKey> Held;
	TArray<TPair<EDIKey, int32>> Taps;
	// The guest's watch.
	bool bSeenHeads = false, bSeenTurn = false, bSeenFall = false, bSeenDoUp = false;

	ADICharacter* Player() const;
	UDIWorkshopHands* Hands() const;
	UDITeardownComponent* Teardown() const;
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	void Key(EDIKey K, bool bDown);
	void Tap(EDIKey K);
	// Her bolts and screws in, on parts drawn, not her wheels' (what the heads should number).
	int32 HeadsWanted() const;
	// A bolt of hers that is in and the torque wrench can undo now, stood at and looked at.
	bool FindBolt(FString& Why);
	bool ReAim(FString& Why);
	// Stand the player Dist cm out from a point of hers (away from her middle), looking at it.
	bool StandOff(const FVector& At, float Dist);
	// A light part of hers that comes off by hand once its bolts are out: taken off, in the player's hands.
	bool TakeOffAPart(FString& Why);
	void HostSteps();
	void GuestWatch();
};
