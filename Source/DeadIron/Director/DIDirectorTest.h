// The director's co-op check, hands off (Tools/director_test.ps1; Docs/Director.md "The check"): a host and
// a guest on the estate. Logs "DI TEST PASS <step>" or "DI TEST FAILED <step>: why", then quits.
//
//   -DIDirectorTest=host    when the guest is in and the paper map is printed: deals a CB jump start; stands
//                           the guest by the shed's set; the GUEST hears it, calls back from its own machine
//                           (the wedge narrows, the pay drops) and takes it over the air; the host walks out to
//                           her and she is found; the guest pencils a cross on the map and the host has it;
//                           Despatch calls a job to the team (Source::Chance: a wedge, the place kept off the
//                           map, heard by the guest in her words); the
//                           director saves and loads the same; a rumoured wreck is dealt with its lie done to it,
//                           surveyed until its range is known, walked up to and found (Docs/Wreck.md).
//   -DIDirectorTest=guest   joined: does the CB's part with its own hands when asked, and checks it sees each
//                           step on its own machine.
//
// Spawned by UDIDirectorSubsystem (host) when asked; the guest acts on its replicated copy. The director
// deals nothing by itself while the check runs.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIDirectorTest.generated.h"

class APawn;

UCLASS(NotPlaceable)
class ADIDirectorTest : public AActor
{
	GENERATED_BODY()

public:
	ADIDirectorTest();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	// What the host asks of the guest now: 1 hear the call and call back, 2 take it, 3 pencil a cross at
	// (MarkX, MarkZ), 9 check what you see and finish.
	UPROPERTY(Replicated) int32 Phase = 0;
	UPROPERTY(Replicated) int32 Deal = 0;
	UPROPERTY(Replicated) int32 ChanceDeal = 0;
	UPROPERTY(Replicated) float MarkX = 0.f;
	UPROPERTY(Replicated) float MarkZ = 0.f;

	static void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();

private:
	double Age = 0.0, StageAge = 0.0;
	double SetsSince = -1.0, BackSince = -1.0;   // (when her CB set, and the call back's narrower card, were first looked for: each gets a few seconds)
	int32 Stage = 0, GuestDone = 0;
	bool bFailed = false;
	int32 FirstPay = 0;
	int32 WreckDeal = 0;   // (host only: the rumoured wreck's deal)
	double WreckCardWait = 0.0;   // (host only: when its card was first looked for, the wreck done)
	float FirstArea = 0.f;
	TWeakObjectPtr<APawn> Guest;
	void Next()
	{
		++Stage;
		StageAge = 0.0;
	}
	void TickHost();
	void TickGuest();
};
