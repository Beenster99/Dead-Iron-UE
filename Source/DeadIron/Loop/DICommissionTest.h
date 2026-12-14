// The hands-off check of customer commissions, stage L2 of closing the game loop (Docs/Loop.md "Stage L2"),
// on the host and as a co-op friend works on it. For Tools/commission_test.ps1 on the PC.
//
//   -DICommissionTest           one copy, alone: the steps below
//   -DICommissionTest=host      hosts and does the steps; the guest hands the first truck over
//   -DICommissionTest=guest     joined: reads the job sheet and hands the truck over as a friend would
//
// While a test runs no commission is dealt on its own (only the ones the test asks for).
//
// The steps (host or alone):
//   dealt     a working customer's commission for a Scout, delivered where a rough-runner Scout just stood:
//             its card is on the board, never lost, its brief "One you've done up, not a dealer's"
//   take      the card taken
//   sheet     the Scout carries the job sheet, its line not ticked, and it is drawn on the dash
//   short     someone by it at the customer's place: the customer says what is wrong ("just as you got it")
//   fix       the team's hand put in it (its history: every counted place reused and worked)
//   ready     the sheet ticks the line and says it is ready to hand over, with its price
//   handed    handed over (by the guest's click when hosting; by the host's otherwise): the customer's now
//   paid      the book pays the card the price in full, on time
//   late      a second Scout and commission, taken, its clock run out an hour and a half past: still not lost,
//             handed over and paid less than in full, but no less than the customer's late floor
//   collect   a collector's Ranger, collected at the yard: ready, the customer rings back, comes with their
//             own Lomond Carrier, the Ranger counted loaded (the haul test drives real loading), paid, and
//             the Carrier drives off
//   save      the commissions saved and read back: the same text
// The guest:
//   seesheet  a Scout with a job sheet drawn, as the host's
//   handover  hosting: once the sheet says ready, a click (ServerHandOver) hands it over
//
// Logs "DI TEST PASS commission:<step>" / "DI TEST FAILED commission:<step>: why", then "DI TEST PASS commission".
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DICommissionTest.generated.h"

class ADITruck;
class APawn;

UCLASS(NotPlaceable, Transient)
class ADICommissionTest : public AActor
{
	GENERATED_BODY()

public:
	ADICommissionTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);
	// "solo", "host" or "guest" while a test runs; empty otherwise.
	static const FString& Role();

private:
	enum class EMode : uint8 { Solo, Host, Guest };
	EMode Mode = EMode::Solo;
	int32 Step = 0;
	double StepAge = 0.0, Age = 0.0;
	bool bDone = false, bAll = true;
	TWeakObjectPtr<ADITruck> Truck;
	int32 Contract = 0, Price = 0, Base = 0;
	FVector RigFrom = FVector::ZeroVector;
	FString SavedText;
	bool bGuestSaw = false, bGuestAsked = false;
	static FString RoleNow;

	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	void HostSteps();
	void GuestWatch();
	APawn* Me() const;
	// Host: a Scout or Ranger stood at the shed as a rough runner (the board's own if the purse won't run).
	ADITruck* Order(FName Kind, FString& Why);
	// Host: everyone stood by the truck, out of the way of its doors.
	void StandBy(ADITruck* T);
	// Host: the team's hand put in every counted place (as a full restoration would).
	void PutHandIn(ADITruck* T);
};
