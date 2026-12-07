// The lamps, the engine bay and towing, hands off, in the packaged game or the editor (-DIBayTest;
// Tools/bay_test.ps1). 0.4.0's player found no lamps, could not lean into an engine bay or work its
// levers, and could not find a winch to tow with (the person, 30 Nov 2026). It does what a player does,
// on the estate, through the player's own keys where a key does it (Game/DIKeys.h, as key events):
//   bay:order        a Ranger ordered at the shed's noticeboard, and a Scout stood ahead of her
//   bay:lamps        master switch and lamps on: two headlamp beams lit, their glass and her tail lamps glow
//   bay:brake-lamps  her foot brake down: her red glass bright; up again: dim
//   bay:part-boxes   people bump into her parts, not one box: her body box cut behind her engine; her
//                    left wing's box goes when the wing is off (Vehicle/DITruckReach)
//   bay:stand-in     wing and inner wing off, bonnet side up: the player stands nearer her stop lever
//                    than the old whole-truck box allowed (10 cm nearer, or within StandInCm), from her
//                    side or round her front wheel at her front corner; failing, it names what it meets
//   bay:lean         looking down into the bay, the eyes lean in (Game/DICharacter Lean)
//   bay:stop-lever   looking at her injection pump's stop lever: the fix hands have it (not the
//                    workshop's "take this part off"), and the prompt names it
//   bay:primer       the same at her lift pump's primer
//   bay:primer-moves the Work key held on the primer: the drawn lever strokes down and back about its
//                    pivot (Fix/DIHandLevers), and the host counts the strokes
//   bay:stop-moves   the Work key held on the stop lever: its drawn arm rocks about its pivot
//   bay:winch-box    at her front, looking at her winch box's lever: Work takes it, the wheel pushes it
//                    back (wind in): the drawn lever tilts and the host has her winch lever in; Work again
//                    lets go and it springs upright (0.5.0, the person: "the levers that I click on
//                    should move ... on the side of an engine ... and the front of the winch")
//   bay:hook-seen    in front of her bumper, looking at her winch's hook on its rest: the prompt offers it
//   bay:take-hook    the Hook key takes it
//   bay:hook-on      the Hook key puts it on the Scout's rear tow point
//   bay:platform     the mechanic's platform carried from the shed and put down beside her right wing, steps
//                    out: walked up (feet 60 cm or more up) and her stop lever is within the fix hands' reach
//   bay:tow          her engine running and brakes on, the Scout's handbrake off: the WinchIn key held at
//                    her control box draws the Scout at least a metre toward her
// Each logs "DI TEST PASS <step>" or "DI TEST FAILED <step>: why", then "DI TEST PASS bay" if all passed.
// It quits. Started by ADIGameMode::BeginPlay.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Game/DIKeys.h"
#include "DIBayTest.generated.h"

class ADITruck;
class APlayerController;

UCLASS(NotPlaceable, Transient)
class ADIBayTest : public AActor
{
	GENERATED_BODY()

public:
	ADIBayTest();
	virtual void Tick(float DeltaSeconds) override;

	static void StartIfAsked(UWorld* World);

	static constexpr double Timeout = 420.0;
	// The nearest the old box let anyone stand to her stop lever was her half width and a person's; with
	// her wing off they must get this close (cm, level).
	static constexpr float StandInCm = 100.f;

private:
	enum class EStep : uint8 { Arrive, Order, Settle, Lamps, Brake, Boxes, Bay, Lean, Stop, Primer, PrimerMoves, StopMoves, WinchBox, HookSeen, TakeHook, HookOn, Tow, Climb, ClimbBonnet, Platform, Trailer, TrailerWalk, TrailerLet, Done };
	EStep Step = EStep::Arrive;
	bool bDone = false, bAll = true;
	double Age = 0.0, StepAge = 0.0;
	// (The brake-lamp check: the trucks' tick and hers as the pedal went down, and when the lamps lit.)
	int64 BrakeTick0 = 0;
	int32 BrakeSnap0 = 0;
	double BrakeLitAt = -2.0;
	bool bBrakeMissed = false;
	// Her left wing and inner wing held off from bay:part-boxes on. The test hides them as the teardown
	// does, but the teardown shows every part it hasn't taken off again whenever it publishes (opening her
	// bonnet side, the weather on her paint), so 0.8.0 (build 15) saw the wing back and its box with it.
	bool bWingOff = false;
	double WingOffFor = 0.0;
	TWeakObjectPtr<ADITruck> Her, Other;
	TSet<EDIKey> Held;
	TArray<TPair<EDIKey, int32>> Taps;
	// When each key was last tapped: a step's tap in a 0.1 s window is asked for every frame of it, but is ONE
	// press (0.11.0: two quick clicks at her winch box took its lever and let it go again).
	TMap<EDIKey, double> LastTap;
	// The winch box's take and wheel tried once more when a stray second press let its lever go (logged, and
	// named in the pass line): what that press was is in the recovery hands' note.
	FString WinchRetry;
	FVector Look = FVector::ZeroVector;   // re-aimed every frame from the eyes as they are (they lean)
	bool bLooking = false;
	float StartGap = 0.f;
	int32 TowAt = -1;
	double HookedAt = -1.0;   // when the hook was first seen on the Scout (its line drawn a moment later)

	void Go(EStep Next);
	void Pass(const FString& S);
	// A failure that lets the rest of the test run on (Fail ends it).
	void Miss(const FString& S, const FString& Why);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	APlayerController* PC() const;
	void Key(EDIKey K, bool bDown);
	void Tap(EDIKey K);
	bool HintSays(const FString& Part) const;
	FString Hints() const;
	// Stands the player at From (on the ground there, if nothing is in the way: false if something was),
	// looking at At.
	bool StandAt(APawn* Me, const FVector& From, const FVector& At, bool bForce = true);
	void LookAt(const FVector& At);
	FString StoodOn(class ADITruck* T, APawn* Me) const;
	ADITruck* StandScout(ADITruck* T, FName Kind = TEXT("scout"));
	TWeakObjectPtr<ADITruck> Box;   // the box trailer walked by hand
	FVector BoxFrom = FVector::ZeroVector;
	FVector ClimbFrom = FVector::ZeroVector;
	// The mechanic's platform (bay:platform): the shed's, and the step it is at (0 find, 1 carried, 2 down, 3 up).
	TWeakObjectPtr<AActor> Platform;
	int32 PlatformAt = 0;
	double PlatformT = 0.0;
	float PlatformSteps = 0.f;   // its steps' way, degrees from its actor's yaw
	int32 GoneBefore = 0;
	// The hand levers' checks: where the knob started, the most it swung and moved.
	FVector KnobFrom = FVector::ZeroVector;
	float MostSwing = 0.f, MostMove = 0.f, SwingFrom = 0.f;
	int32 StrokesFrom = 0;
};
