// The start-and-drive check, hands off, in the packaged game or the editor (-DIStartTest;
// Tools/start_test.ps1). 0.2.0's player could not get the truck going, so this does what a new player
// does, through the same keys (the player's own bindings, Game/DIKeys.h, pressed as real key events):
//   start:play        Start Solo from the title gave a character
//   start:truck       a truck to drive (ordered as the player would: OrderTruck)
//   start:healthy     she is found with nothing wrong (Settings > Gameplay > How she's found, its default)
//   start:jack-in-hand  the trolley jack in hand is drawn where the player can see it
//   start:jack-set    looking under her left sill, E sets the jack there (the prompt names the place)
//   start:jack-up     Left mouse held pumps her up on it; it is the real model, clear of her tyres
//   start:jack-down   Right mouse held lets her down, E takes it away
//   start:door-hint   at her door the prompt says which key gets in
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
	enum class EStep : uint8 { Title, Arrive, Truck, JackHand, JackSet, JackUp, JackDown, JackAway, Door, Board, Master, Lamps, Stop, Crank, Settle, Off, Gear, Drive, Brake, Done };
	EStep Step = EStep::Title;
	bool bTitle = false, bPressedPlay = false, bDone = false, bAll = true, bStarterHeld = false, bThrottleHeld = false, bOrdered = false;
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
	bool OnScreen(const class UPrimitiveComponent* C) const;
	FString TyreClash(const class UStaticMeshComponent* Jack) const;
};
