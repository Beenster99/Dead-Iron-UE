// The sandblaster's hands-off check (Docs/Workshop.md "The sandblaster"), for Tools/blaster_test.ps1 on the
// PC. The person's 0.5.2 co-op test: the blaster kept spitting grit after their friend (the guest) had
// stopped, its sound never stopped, and they didn't want the distance mini game. So, on each machine:
//
//   -DIBlasterTest           one copy, alone (a listen server): its own player does the steps below
//   -DIBlasterTest=host      hosts: grit on the shelf, a wing laid in front of each player; does the steps
//                            itself, and watches the guest's blaster as the host sees it
//   -DIBlasterTest=guest     joined: does the steps, and watches the host's blaster as it sees it
//
// The steps, the player's own keys pressed (simulated), as a person would:
//   blaster   the 8 key puts the blaster in hand, looking at a wing on the floor
//   fire      left mouse held: it blasts, and the prompt has no distance or pace readout
//   letgo     the button let go: the jet stops, and its sound with it
//   switch    blasting again, the 1 key (hands) with the button still down: the jet stops and is silent
// Then the clip-style work (the person, 1 Dec 2026: "create this sort of experience for sandblasting,
// priming and painting ... from anywhere in the shed"), wherever the player stands:
//   pickup    left mouse at the wing: carried
//   hold-up   the 8 key with it in hand: the blaster comes out and the wing comes up in front of the eyes
//   turn      turned (as right mouse held and the mouse moved do): it turns, and stays held up
//   aim       looking across it moves the aim over it, not the wing
//   blast-all left mouse held, the aim swept over it and the wing turned round: it finishes by itself at
//             80 % bare (a blasted finish, no rust), at 60 fps or better
//   prime     the 9 key (primer gun): primed all over the same way, finishing at 80 %
//   paint     the 0 key (spray gun): painted all over, finishing at 80 %
//   tool-away the 1 key: the gun goes away and the wing is carried again (not dropped)
//   put-down  G: it goes down
// And all the while, every player's blaster as this machine sees it (watch): never left going more than
// 4 s at a time (no hold is longer than 2.5 s, the sweeps let go every 2 s), and silent once it has stopped;
// and the other player's wing held up in front of them as this machine draws it. The host passes "guest"
// once it has seen the guest's blaster start and stop twice and the guest has gone.
//
// And the fine work mask (Workshop/DIWorkPaint, the clip's "beautiful surface being revealed"): each job,
// once finished, shows on every texel of the wing's mask, a millimetre or so a texel (fine-blast,
// fine-prime, fine-paint).
//
//   -DIBlasterShots=<folder>  (with -DIBlasterTest) screenshots of the look as it goes, for the side by side
//                            with the clip (Tools/workshop/compare_shots.py): the rusty wing held up, being
//                            blasted, half done, blasted, being primed, primed, being painted, painted, and
//                            the grit on the floor after. (The 60 fps check is off then: a screenshot is a hitch.)
//
// Logs "DI TEST PASS blaster:<step>" / "DI TEST FAILED blaster:<step>: why", then "DI TEST PASS blaster"
// and quits.
#pragma once

#include "CoreMinimal.h"
#include "Game/DIKeys.h"
#include "GameFramework/Actor.h"
#include "DIBlasterTest.generated.h"

class ADICharacter;
class ADILoosePart;
class UDIWorkshopHands;

UCLASS(NotPlaceable, Transient)
class ADIBlasterTest : public AActor
{
	GENERATED_BODY()

public:
	ADIBlasterTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	enum class EMode : uint8 { Solo, Host, Guest };
	EMode Mode = EMode::Solo;
	int32 Step = 0;
	double StepAge = 0.0, Age = 0.0;
	bool bDone = false, bAll = true, bDriverDone = false, bGuestSeen = false, bGuestHeldUp = false;
	// Sweeping the aim over the held-up wing: how far through, the frames and time spent (for the fps).
	double Sweep = 0.0, WorkTime = 0.0;
	int32 WorkFrames = 0, Turns = 0;
	FQuat TurnedFrom = FQuat::Identity;
	FVector UpAt = FVector::ZeroVector;
	TWeakObjectPtr<ADILoosePart> Target;
	TSet<TWeakObjectPtr<APawn>> Given;   // (host: the pawns a wing was laid for)
	TSet<EDIKey> Held;
	TArray<TPair<EDIKey, int32>> Taps;
	// Watching every player's blaster: how long it has been going, and since it stopped; starts seen.
	struct FWatch
	{
		double On = 0.0, Off = 0.0;
		int32 Starts = 0;
		uint8 Was = 0;
		bool bRemote = false;
	};
	TMap<TWeakObjectPtr<UDIWorkshopHands>, FWatch> Watched;

	ADICharacter* Player() const;
	UDIWorkshopHands* Hands() const;
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	void Next();
	void Key(EDIKey K, bool bDown);
	void Tap(EDIKey K);
	void HostSetUp();
	void Watch(float Dt);
	void Drive();
	bool LookAt(AActor* A, float Dist);
	// One frame of the work on the held-up wing: the aim swept over it, the button let go now and then, the
	// wing turned round every so often. True once Done says so; fails past Most seconds.
	bool Work(float Dt, const TCHAR* Step, TFunctionRef<bool()> Done, double Most);
	static bool HeldUpRight(const UDIWorkshopHands* H, FString& Why);
	// Whether the wing's fine mask shows Act (0 blast, 1 prime, 2 paint) all over; fails the step if not.
	bool FineAllOver(int32 Act, const TCHAR* StepName);
	TSet<FString> FineChecked;
	bool bLiveChecked = false;
	// Where every wing's middle has been, 20 cm apart (the pile should lie under one of them).
	TArray<FVector> WingsSeen;
	// The screenshots (-DIBlasterShots): where, which taken.
	FString ShotDir;
	TSet<FString> ShotsTaken;
	bool Shot(const TCHAR* Name, bool bAim = false);   // true once taken (or not taking shots)
	// A still of the wing just finished, square on, a moment after the job (true once taken).
	bool Still(const TCHAR* Name);
	double StillWait = 0.0;
	TMap<FString, int32> Aimed;   // (still shots: frames since the view was turned to the wing)
	// Mid-job shots: the jet on the wing, the job part done (Share of it on the map).
	void ShotMidway(const TCHAR* Name, double Share);
};
