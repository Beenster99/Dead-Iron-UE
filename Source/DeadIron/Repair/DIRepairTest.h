// Dent and bend repair's hands-off check, in the packaged game or the editor (-DIRepairTest;
// Tools/repair_test.ps1, Docs/Repair.md). It does what a player does with the real keys (the player's own
// bindings, Game/DIKeys.h, pressed as key events):
//   repair:order     a Ranger ordered at the shed's noticeboard (as a player does)
//   repair:hammer    her left door given an old wreck's dents; the body hammer in hand, looking at the
//                    deepest marked dent, Left mouse clicked in time with the ring until every dent is out.
//                    No dent ever grows, a ding is said, and the chipped paint stays chipped.
//   repair:rod       her track rod bent (her steering pulls); the portable ram in hand, under her front
//                    axle, Left mouse pumped until it is straight; her steering's pull is gone.
//   repair:winch     her front bumper bent; her winch's hook on a post ahead of her, her brakes on, the
//                    winch wound in from beside her fairlead until the bumper is straight (never past it).
//   repair:press     a bent grille laid in the shed's bench press; Left mouse at the press pumps it
//                    straight (skipped if the level has no press).
//   repair:value     a straightened, tapped-out part is worth more than it was.
//   repair:fps       the frames over the hammer's work: 60 fps or better on average.
// Each logs "DI TEST PASS <step>" or "DI TEST FAILED <step>: why", then "DI TEST PASS repair" if all
// passed. It quits. Started by ADIGameMode::BeginPlay.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Game/DIKeys.h"
#include "DIRepairTest.generated.h"

class ADILoosePart;
class ADITruck;
class APlayerController;
class UDITeardownComponent;

UCLASS(NotPlaceable, Transient)
class ADIRepairTest : public AActor
{
	GENERATED_BODY()

public:
	ADIRepairTest();
	virtual void Tick(float DeltaSeconds) override;

	static void StartIfAsked(UWorld* World);

	static constexpr double Timeout = 420.0;

private:
	enum class EStep : uint8 { Arrive, Order, Settle, Hammer, Rod, WinchSet, WinchHook, WinchOn, WinchPull, Press, Done };
	EStep Step = EStep::Arrive;
	bool bDone = false, bAll = true, bTapped = false;
	double Age = 0.0, StepAge = 0.0, Beat = 0.0, NoHint = 0.0;
	TWeakObjectPtr<ADITruck> Her;
	TWeakObjectPtr<ADILoosePart> Pressed;
	TSet<EDIKey> Held;
	TArray<TPair<EDIKey, int32>> Taps;
	int32 Anchor = -1;
	// Where the hammer's work is looked at from: which dent, which spot round it, how long it's been unseen.
	int32 StandFor = -1, StandTry = 0;
	double Blind = 0.0;
	// The hammer's: what was left, the chips, the frames.
	double LeftWas = 0.0, WorthWas = 0.0;
	int32 Chipped = 0, Clicks = 0;
	bool bGrew = false, bDinged = false;
	double FrameSum = 0.0, FrameWorst = 0.0;
	int32 Frames = 0;

	void Go(EStep Next);
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	APlayerController* PC() const;
	void Key(EDIKey K, bool bDown);
	void Tap(EDIKey K);
	void LetGoAll();
	FString Hints() const;
	bool HintSays(const FString& Part) const;
	void StandAt(APawn* Me, const FVector& From, const FVector& Look);
	void LookAt(APawn* Me, const FVector& Look);
	UDITeardownComponent* Td() const;
	void Tick2(float Dt, APawn* Me);
};
