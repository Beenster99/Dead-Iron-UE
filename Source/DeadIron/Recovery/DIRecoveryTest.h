// The recovery stage's co-op check, hands off (Tools/recovery_coop_test.ps1): the three jobs on the
// proving ground got out by two players, one on each machine. Logs "DI TEST PASS <step>" or
// "DI TEST FAILED <step>: why" as the other checks do (Game/DIAutoTest.h), then quits.
//
//   -DIRecoveryTest=host    hosts the proving ground; when the guest is in, for each job: stands a
//                           truck to recover her with, has the GUEST take that truck's hook and put it
//                           on the job's truck (the guest's own keys' requests, sent from its machine
//                           and checked by the host as any player's are), then drives the winch from
//                           her seat's control box until the job's truck is out (Recovered).
//   -DIRecoveryTest=guest   joined: does what the host's phase asks with its own hands, and checks it
//                           sees the hook in its own hands and the cable pulling on its own screen.
//
// Spawned by UDIRecoverySubsystem (host) when asked; the guest acts on its replicated copy.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "DIRecoveryTest.generated.h"

class ADITruck;
class APawn;

UCLASS(NotPlaceable)
class ADIRecoveryTest : public AActor
{
	GENERATED_BODY()

public:
	ADIRecoveryTest();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	// What the host asks of the guest now: 1 take the hook of Truck, 2 put it on Target, 9 done.
	UPROPERTY(Replicated) int32 Phase = 0;
	UPROPERTY(Replicated) int32 Step = 0; // counts up with each ask, so each is done once
	UPROPERTY(Replicated) TObjectPtr<ADITruck> Truck = nullptr;
	UPROPERTY(Replicated) FDIHookTarget Target;

	static FString Role();
	static void Pass(const FString& S);
	static void Fail(UObject* Ctx, const FString& S, const FString& Why);
	static void Quit(UObject* Ctx);

private:
	double Age = 0, PhaseAge = 0;
	bool bFailed = false;
	// Host.
	struct FJobRun
	{
		FString Name;
		FString Point;             // her tow point the hook goes on
		double X = 0, Z = 0, Yaw = 0; // where the truck that recovers her stands
		bool bBrake = true, bFreeHer = true;
		TWeakObjectPtr<ADITruck> By;
	};
	TArray<FJobRun> Runs;
	int32 Run = -1;
	int32 Stage = 0;
	TWeakObjectPtr<APawn> Guest;
	void TickHost(float Dt);
	void Ask(int32 InPhase);
	void Next();
	// 0.7.1 "shovel doesn't dig": a shovel spawned as the shop delivers one, taken in hand, digs the ground.
	void LooseShovel();
	bool Place(APawn* P, const FVector& At);
	// Guest.
	int32 DoneStep = 0;
	bool bSawHook = false, bSawPull = false;
	void TickGuest();
};
