// The contracts' co-op check, hands off (Tools/contract_test.ps1; Docs/Contracts.md "The check"): a host
// and a guest in the yard. Logs "DI TEST PASS <step>" or "DI TEST FAILED <step>: why", then quits.
//
//   -DIContractTest=host    when the guest is in: a tier 3 card is refused while tier 3 is shut; the first
//                           truck ordered at the board is free and a second can't be afforded; a card goes
//                           on the board; the GUEST takes it at the board from its own machine; the host
//                           makes it true; it is paid into the purse with the early bonus; the purse then
//                           buys a trailer; the book saves and loads the same.
//   -DIContractTest=guest   joined: takes the card with its own hands when asked, and checks it sees the
//                           card taken, the pay and the purse on its own machine.
//
// Spawned by UDIContractSubsystem (host) when asked; the guest acts on its replicated copy.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIContractTest.generated.h"

class APawn;

UCLASS(NotPlaceable)
class ADIContractTest : public AActor
{
	GENERATED_BODY()

public:
	ADIContractTest();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	// What the host asks of the guest now: 1 take Card at the board, 9 check what you see and finish.
	UPROPERTY(Replicated) int32 Phase = 0;
	UPROPERTY(Replicated) int32 Card = 0;
	double PinWaitFrom = -1.0;
	bool bTookPassed = false;
	// The purse the guest should see at the end.
	UPROPERTY(Replicated) int32 PurseAtEnd = 0;

	static void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();

private:
	double Age = 0.0, StageAge = 0.0;
	int32 Stage = 0;
	bool bFailed = false, bTrue = false, bGuestAsked = false, bGuestChecked = false;
	int32 PaidWanted = 0, PurseBefore = 0;
	TWeakObjectPtr<APawn> Guest;
	void Next()
	{
		++Stage;
		StageAge = 0.0;
	}
	void TickHost(float Dt);
	void TickGuest();
};
