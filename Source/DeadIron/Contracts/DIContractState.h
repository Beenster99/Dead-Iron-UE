// What every machine sees of the contracts (Docs/Contracts.md): the team's purse and reputation, the
// tier that's open, and each contract on offer, taken or lately ended. One replicated actor, written by
// the host's UDIContractSubsystem a few times a second; it also carries the "paid" banner to everyone.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIContractState.generated.h"

USTRUCT()
struct FDIContractView
{
	GENERATED_BODY()

	UPROPERTY() int32 Id = 0;
	UPROPERTY() FString Type;
	UPROPERTY() uint8 Source = 0; // DeadIronContracts::Source
	UPROPERTY() uint8 Stage = 0;  // DeadIronContracts::Stage
	UPROPERTY() uint8 Tier = 1;
	UPROPERTY() FString Title;
	UPROPERTY() FString Brief;
	UPROPERTY() FString Caller;
	UPROPERTY() FString Place;
	// The place in sim metres (x east, z south). Not sent for a CB call: its wedge is.
	UPROPERTY() float X = 0.f;
	UPROPERTY() float Z = 0.f;
	UPROPERTY() bool bHasWedge = false;
	UPROPERTY() float WedgeFromX = 0.f;
	UPROPERTY() float WedgeFromZ = 0.f;
	UPROPERTY() float BearingMin = 0.f;
	UPROPERTY() float BearingMax = 0.f;
	UPROPERTY() float DistMin = 0.f;
	UPROPERTY() float DistMax = 0.f;
	UPROPERTY() int32 Pay = 0;
	// The parts the customer pays for at book price, on the game's level (0: none; Docs/Contracts.md).
	UPROPERTY() int32 Parts = 0;
	UPROPERTY() int32 Paid = 0;
	// Seconds of play on the book's clock (ADIContractState::Now is the same clock).
	UPROPERTY() double Posted = 0.0;
	UPROPERTY() double Taken = 0.0;
	UPROPERTY() double BoardSeconds = 0.0;
	UPROPERTY() double WorkSeconds = 0.0;
	UPROPERTY() FString TakenBy;
	// The poster's own key (the director finds its deals by it).
	UPROPERTY() FString Seed;
	// (Closing the game loop L1, Docs/Loop.md) What the job asks of the truck that does it, as the rules
	// write it ("crane:1500") for each machine to check against the team's trucks (UDIEarnSubsystem::Missing),
	// and as the card says it ("Needs a crane (1.5 t)."); "" for none.
	UPROPERTY() TArray<FString> Needs;
	UPROPERTY() FString NeedsLine;
	// [Bikes M6] Its wreck's job sheet once surveyed (Wreck/DIWreckSubsystem HostJobLines: "Job sheet", "Carry: ...",
	// "Bring: ..."), pinned to its card on the board; empty until then.
	UPROPERTY() TArray<FString> JobSheet;
	// Done: the team's truck it was done with ("the Ranger you pulled out of a barn") and the own-restoration
	// bonus it paid on top.
	UPROPERTY() FString WorkedWith;
	UPROPERTY() int32 Bonus = 0;
	// Standing work: "offer:<kind>" an arrangement's card, "standing:<id>" one of its runs; "" other work.
	UPROPERTY() FString Standing;

	// Seconds a card has left on the board (a big number when it has no board clock).
	double BoardLeft(double Now) const { return BoardSeconds > 0.0 ? Posted + BoardSeconds - Now : 1e12; }
	// Seconds left to finish a taken contract (a big number with no clock; below 0 when late).
	double WorkLeft(double Now) const { return WorkSeconds > 0.0 ? Taken + WorkSeconds - Now : 1e12; }
};

UCLASS(NotPlaceable)
class ADIContractState : public AActor
{
	GENERATED_BODY()

public:
	ADIContractState();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static ADIContractState* Find(const UObject* WorldContext);

	UPROPERTY(Replicated) int32 Purse = 0;
	UPROPERTY(Replicated) int32 Reputation = 0;
	UPROPERTY(Replicated) int32 TierOpen = 1;
	UPROPERTY(Replicated) int32 NextTierAt = 0;
	// Whether the game's free first truck has been had.
	UPROPERTY(Replicated) bool bFreeTruckUsed = false;
	// Whether the board charges at all (not in most hands-off test runs).
	UPROPERTY(Replicated) bool bCharging = true;
	// The game's Economy level (Data/Contracts/economy.json id; Sim/Contracts/Economy.h), and the kinds of
	// vehicle the team has discovered (in the parts book, on the shelf and the board: Docs/Discovery.md).
	UPROPERTY(Replicated) FString Economy;
	UPROPERTY(Replicated) TArray<FName> SurveyedKinds;
	// The clock the contracts' times are on (seconds of play), as of the last write.
	UPROPERTY(Replicated) double Now = 0.0;
	UPROPERTY(ReplicatedUsing = OnRep_Contracts) TArray<FDIContractView> Contracts;

	// Counts up whenever the list arrives changed (the board's page redraws on it).
	int32 Seen = 0;
	// The last "paid" (or "charged") line and when it came (world seconds), for the banner.
	FString LastLine;
	double LastLineAt = -1e9;

	// Host: tell everyone the team has discovered a kind of vehicle (Docs/Discovery.md).
	UFUNCTION(NetMulticast, Reliable)
	void MulticastFound(const FString& Name);

	// Host: tell everyone something was paid in or out.
	UFUNCTION(NetMulticast, Reliable)
	void MulticastPaid(const FString& Label, int32 Amount, int32 PurseNow);

	UFUNCTION()
	void OnRep_Contracts();
};
