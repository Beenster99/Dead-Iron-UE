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
// And all the while, every player's blaster as this machine sees it (watch): never left going more than
// 4 s at a time (no hold is longer than 2.5 s), and silent once it has stopped. The host passes "guest"
// once it has seen the guest's blaster start and stop twice and the guest has gone.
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
	bool bDone = false, bAll = true, bDriverDone = false, bGuestSeen = false;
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
};
