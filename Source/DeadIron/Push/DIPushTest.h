// Pushing a vehicle by hand, hands off (Docs/Push.md), for Tools/push_test.ps1 on the PC:
//
//   -DIPushTest          one copy alone (a listen server): its own player does the steps; a second person
//                        for the Ranger is a stand-in character the test walks beside them
//   -DIPushTest=host     hosts: does the steps; the second person for the Ranger is the guest
//   -DIPushTest=guest    joined: stood by the host behind the Ranger, it leans on her with its own Push key
//                        and walks into her; it watches the host lean (its avatar) as it sees it
//
// The steps, with the player's own Push key (P) pressed and their walking (simulated), as a person would:
//   setup        a Scout of its own on the shed's truck bay (anything there cleared off), a Ranger of its own
//                out in the field (the world's other trucks, a job's Rangers among them, left alone)
//   handbrake    behind the Scout, P leans on her (the Push key's prompt first), walking into her: her
//                handbrake on, she doesn't move, and the player is told so
//   small        her handbrake off: one person rolls her over a metre in the shed, no faster than a walk
//   lean         meanwhile the avatar leans into her from the hips, both palms on her
//   letgo        P again lets her go
//   yard         the Scout on the flat yard just outside the shed (firm ground), handbrake off: one person
//                rolls her about as well as in the shed (at least half as far, over a metre)
//   soft         the Scout out on soft ground: she still goes, a little and slowly (less than the yard),
//                and the player is told it's heavy going
//   big-alone    the Ranger back in the shed, handbrake off: one alone doesn't move her, told she wants two
//   big-two      two of them lean on her (the guest, or the stand-in): she rolls
// Guest: guest-push (it leans on the Ranger and sees her roll), guest-sees-lean (the host's avatar leans).
// Logs "DI TEST PASS push:<step>" / "DI TEST FAILED push:<step>: why", then "DI TEST PASS push" and quits.
#pragma once

#include "CoreMinimal.h"
#include "Game/DIKeys.h"
#include "GameFramework/Actor.h"
#include "DIPushTest.generated.h"

class ADICharacter;
class ADITruck;
class APawn;

UCLASS(NotPlaceable, Transient)
class ADIPushTest : public AActor
{
	GENERATED_BODY()

public:
	ADIPushTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	enum class EMode : uint8 { Solo, Host, Guest };
	EMode Mode = EMode::Solo;
	int32 Step = 0;
	double StepAge = 0.0, Age = 0.0;
	bool bDone = false, bAll = true;
	TWeakObjectPtr<ADITruck> Ranger, Scout;
	TWeakObjectPtr<ADICharacter> Helper;
	FVector ShedAt = FVector::ZeroVector, FieldAt = FVector::ZeroVector, FieldAt2 = FVector::ZeroVector, YardAt = FVector::ZeroVector;
	int32 Phase = 0;
	double PhaseAt = 0.0, TwoSince = 0.0;
	bool bHelperTried = false;
	float ShedYaw = 0.f;
	FVector From = FVector::ZeroVector;
	double ShedMoved = 0.0, YardMoved = 0.0, Top = 0.0;
	bool bSawPrompt = false, bLeanSeen = false, bGuestPushed = false, bGuestSaw = false;
	TSet<EDIKey> Held;
	TArray<TPair<EDIKey, int32>> Taps;

	ADICharacter* Player() const;
	APawn* GuestPawn() const;
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	void Next();
	void Key(EDIKey K, bool bDown);
	void Tap(EDIKey K);

	// Host: a truck stood still at a place (Unreal cm, on the ground), facing Yaw (her nose's heading, deg).
	void StandTruck(ADITruck* T, const FVector& At, float NoseYaw);
	// Her nose's heading (deg) and her tail's middle on the ground, behind her by Gap cm.
	static float NoseYaw(const ADITruck* T);
	static FVector Behind(const ADITruck* T, float Gap, float Side = 0.f);
	// Host: a pawn stood behind her, facing her nose.
	void StandBehind(APawn* P, const ADITruck* T, float Side = 0.f);
	void SetHandbrake(ADITruck* T, bool bOn);
	// Host: a clear, level place outside the shed for a truck (not within 15 m of Not or Not2), or false. Firm:
	// the yard, within 30 m of the shed; Soft: soft ground further out; Any: anywhere out in the field.
	enum class EGround : uint8 { Any, Firm, Soft };
	bool FindField(FVector& Out, EGround Want, const FVector* Not = nullptr, const FVector* Not2 = nullptr);
	// Stand behind her, press the Push key, wait for it to take: true once leaning (Phase/PhaseAt).
	bool LeanOn(APawn* P, ADITruck* T, float Side = 0.f);
	double Moved(const ADITruck* T) const;
	void Walk(APawn* P);

	void TickHost(float Dt);
	void TickGuest(float Dt);
};
