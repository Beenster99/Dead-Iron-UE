// The hands-off check of the game loop's stage L1 (Docs/Loop.md "Stage L1"): restored trucks earn their keep, on
// the host and as a co-op friend sees it. For Tools/earn_test.ps1 on the PC.
//
//   -DIEarnTest           one copy, alone: the steps below
//   -DIEarnTest=host      hosts and does the steps; stays until the guest has gone (or two minutes)
//   -DIEarnTest=guest     joined: reads the host's board as a friend would
//
// The steps (host or alone), on the estate:
//   fleet      a Scout ordered at the shed: the team's fleet is the Scout
//   refused    a job that needs a 6 t winch: the card says what is missing, and taking it is refused
//   opens      a Ranger ordered: the card opens and is taken
//   kitoff     the Ranger's winch taken off: another such card is shut again; winch back on: open
//   nobonus    a job done with the Ranger as bought: paid, no bonus, and it says it was done with the Ranger
//   bonus      the Ranger made the yard's own restoration (recovered as a wreck from a barn, restored past the
//              share): a job done with it pays the bonus on top, and earns more reputation
//   agree      a standing work card taken: a truck of the team's that can do it holds it; the card comes off
//   run        the arrangement's run comes round: the director deals it and it is posted as the arrangement's
//   sale       selling the truck that holds it: the buyer's offer says what would be lost; sold, it ends
//   save       the arrangements saved and read back the same
// The guest:
//   seeneeds   a card that needs tracks reads "needs tracks" as missing on the friend's machine, and the
//              Ranger's winch card reads as one the team can do
//   seebonus   the job done with the Ranger shows the bonus and the truck
//
// Logs "DI TEST PASS earn:<step>" / "DI TEST FAILED earn:<step>: why", then "DI TEST PASS earn" and quits.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIEarnTest.generated.h"

class ADITruck;

UCLASS(NotPlaceable, Transient)
class ADIEarnTest : public AActor
{
	GENERATED_BODY()

public:
	ADIEarnTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	enum class EMode : uint8 { Solo, Host, Guest };
	EMode Mode = EMode::Solo;
	int32 Step = 0;
	double StepAge = 0.0, Age = 0.0;
	bool bDone = false, bAll = true, bSeenNeeds = false;
	TWeakObjectPtr<ADITruck> Scout, Ranger, Holder;
	int32 Card = 0, Purse0 = 0, Rep0 = 0, RepPlain = 0, Arrangement = 0;
	TSet<int32> Finished;

	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	void HostSteps();
	void GuestWatch();
	// A job by the Ranger with these needs, done when Finished holds its id.
	int32 PostJob(const FString& Title, const TArray<FString>& Needs, int32 Pay);
	bool Order(FName Kind, TWeakObjectPtr<ADITruck>& Out);
};
