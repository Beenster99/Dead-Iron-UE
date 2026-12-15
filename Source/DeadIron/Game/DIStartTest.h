// The start-and-drive check, hands off, in the packaged game or the editor (-DIStartTest;
// Tools/start_test.ps1). 0.2.0's player could not get the truck going, so this does what a new player
// does, through the same keys (the player's own bindings, Game/DIKeys.h, pressed as real key events):
//   start:play        Start Solo from the title gave a character
//   start:truck       a truck to drive (ordered as the player would: OrderTruck)
//   start:healthy     she is found with nothing wrong (a truck stood with no condition asked for is sound)
//   start:jack-in-hand  the trolley jack in hand is drawn where the player can see it
//   start:jack-set    looking under her left sill, E sets the jack there (the prompt names the place)
//   start:prompts-for-tool  with the jack in hand the box has only the jack's lines: no door or CB hint, no "her"
//   start:jack-up     Left mouse held pumps her up on it; it is the real model, clear of her tyres
//   start:jack-down   Right mouse held lets her down, E takes it away
//   start:door-hint   at her door the prompt says which key gets in
//   start:look-said   looking at her, the pointer names her (the Ranger), and the box doesn't
//   start:got-in      the Board key put the player in her seat
//   start:hint        the cab says what to do next (the master switch first)
//   start:master      the Master key turned the master switch on
//   start:lamps       the Lights key put her headlamps on: beams lit, their glass and her tail lamps glow
//   start:runs        holding the Starter key started her
//   start:keeps-running  she is still running a few seconds later
//   start:drove       Handbrake off, Gear Up, Throttle held: she went 8 m or more
//   start:brake-lamps the Brake key held lights her brake lamps
// Each logs "DI TEST PASS <step>" or "DI TEST FAILED <step>: why", then "DI TEST PASS start" if all
// passed. It quits. Started by ADIGameMode::BeginPlay on the title and again after travel.
//
// The axle stand check (-DIStandTest; Tools/stand_test.ps1) is the same player up to start:jack-up, then
// (the person, 2026-11-30: "put the axle stands underneath a jacked up or hoisted vehicle so that I can
// set it down on the axle stands"):
//   stand:fetch       the shed's axle stands shown (its upgrades granted), the player beside one
//   stand:wind        looking at it, a notch of the wheel up winds its pin up a notch, and down again
//   stand:pickup      Left mouse picks it up
//   stand:set         looking under her front axle's left end, the prompt says the stand goes there and
//                     how far it is wound up; Left mouse sets it there, under the point, wound up to it
//   stand:holds       the jack in hand again at her sill, Right mouse held lets her down: she comes to
//                     rest on the stand's head, her front left wheel still clear of the floor
// then "DI TEST PASS stand" and it quits.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Game/DIKeys.h"
#include "DIStartTest.generated.h"

class ADITruck;
class UDIFixComponent;

UCLASS(NotPlaceable, Transient)
class ADIStartTest : public AActor
{
	GENERATED_BODY()

public:
	ADIStartTest();
	virtual void Tick(float DeltaSeconds) override;

	static void StartIfAsked(UWorld* World, bool bTitle);

	static constexpr double Timeout = 240.0;
	// How far she must be driven (cm).
	static constexpr float DriveCm = 800.f;

private:
	enum class EStep : uint8 { Title, Arrive, Truck, JackHand, JackSet, JackUp, JackDown, JackAway, Door, Board, Master, Lamps, Stop, Crank, Settle, Off, Gear, Drive, Brake, Done,
		StandFetch, StandTake, StandSet, StandWind, StandLower, StandHolds };
	// -DIStandTest: the axle stand under her after start:jack-up, instead of the rest.
	bool bStandMode = false;
	int32 StandPlace = -1;
	// Which of her axle ends the stand goes under, and so which sill the jack goes under: one with the floor
	// under it (build 29: the ordered truck stands in the bay over the pit, and the front left end's stand went
	// into it, its head 96 cm under her point). "left"/"right", "front"/"back".
	FString Side = TEXT("left"), End = TEXT("front");
	bool FloorUnder(const FVector& At) const;
	TWeakObjectPtr<AActor> StandActor;
	float StandRaiseWas = 0.f;
	// The last of a step's one-off windows done (0 at its start): a window's press is sent once, not every frame of it.
	int32 Done = 0;
	bool Once(int32 Mark);
	// Stands Me Dist cm from A's middle (a side with room, seen from), looking at it.
	bool LookAtThing(APawn* Me, AActor* A, float Dist, FString* Why = nullptr);
	EStep Step = EStep::Title;
	bool bTitle = false, bPressedPlay = false, bDone = false, bAll = true, bStarterHeld = false, bThrottleHeld = false, bOrdered = false, bLowering = false;
	double Age = 0.0, StepAge = 0.0;
	// At her door: the hint read for the keyboard, then as a PlayStation and an Xbox pad show it (UI/DIInputDevice).
	uint8 PadPhase = 0;
	double PadAt = 0.0;
	TWeakObjectPtr<ADITruck> Her;
	FVector DriveFrom = FVector::ZeroVector;
	// Keys tapped: let go after a few frames.
	TArray<TPair<EDIKey, int32>> Taps;

	void Go(EStep Next);
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	class APlayerController* PC() const;
	UDIFixComponent* Fix() const;
	// The key event as the keyboard would send it (the first key bound to that action).
	void Key(EDIKey K, bool bDown);
	void Tap(EDIKey K);
	bool HintSays(const FString& Part) const;
	FString Hints() const;
	// The truck the player is to drive: the one standing by the start, or (with the shed's noticeboard)
	// the one ordered there.
	// The truck to drive: ordered once at the shed's noticeboard (UDIShedSubsystem::HostOrder, as its button
	// does), else the nearest within 100 m (a level without a board).
	ADITruck* OrderTruck(APawn* Me);
	bool StandAtDoor(APawn* Me, ADITruck* T);
	int32 JackPlace = -1;
	class UDITeardownComponent* Teardown() const;
	bool StandAndLook(APawn* Me, const FVector& Look, const FVector& From);
	// The look on the jack set at JackPlace (its model's middle, a little up), from where they stand.
	void LookAtJack(APawn* Me, const class UDITeardownComponent* TD) const;
	bool OnScreen(const class UPrimitiveComponent* C) const;
	FString TyreClash(const class UStaticMeshComponent* Jack) const;
};
