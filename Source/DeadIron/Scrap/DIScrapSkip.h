// The yard's scrap skip and Mr Hughes's skip lorry (Docs/Scrap.md; the rules and the lorry's run are Sim/Scrap/Skip.h).
//
// One actor: its root is the skip itself (a real steel box with complex collision, so what is scrapped lands in it and
// lies there as Chaos bodies), its chains, and the lorry's pieces (body, arms, legs, wheels, rams, lamps, its engine),
// which are placed in the world each frame (absolute transforms) from the run's state. The host stands it on the shed's
// DIScrapSkip spot at the start of a game (UDIScrapSubsystem); every machine draws the run from the same clock (the
// call's server time, less any time the lorry stood waiting for someone in its way), so nothing of the lorry is sent.
//
// What is in it: every loose part lying inside its walls, plus (once the chains are on) the ones riding with it. Parts can
// be taken back out until the lorry hooks it; from then they ride on it (stowed on it: still, attached), Mr Hughes pays
// for them when it's on the lorry's bed, and they are gone when the lorry is out of the yard.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Scrap/Skip.h"
#include "DIScrapSkip.generated.h"

class ADILoosePart;
class APawn;
class UAudioComponent;
class USpotLightComponent;
class UStaticMeshComponent;

UCLASS(NotPlaceable)
class ADIScrapSkip : public AActor
{
	GENERATED_BODY()

public:
	ADIScrapSkip();
	// The one in this world (null: none here).
	static ADIScrapSkip* Find(const UObject* WorldContext);
	// Data/Scrap/skip.json, read once.
	static const DeadIronScrap::Tuning& Tune();
	// Pounds a kilo Mr Hughes pays for scrap (the price list's trade.scrapPerKg).
	static double PerKg();
	// The shed's models, imported by Tools/shed/ue_shed.py (null if not).
	static class UStaticMesh* Model(const TCHAR* Id);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// Host: stood at its home (the spot's place, on the ground under it).
	void HostSetHome(const FTransform& Spot);

	// ---- every machine ----
	// Its home on the ground (the skip's frame: +y along it, z up from its bottom).
	const FTransform& Home() const { return HomeAt; }
	// What is in it now: parts lying in it, and those riding on it.
	void Contents(TArray<ADILoosePart*>& Out) const;
	double ContentsKg() const;
	int32 ContentsPence() const;
	bool InSkip(const ADILoosePart* L) const;
	// Riding on it, going to Mr Hughes's yard: it can't be taken out again.
	bool Locked(const ADILoosePart* L) const;
	// Called for, or away: it takes no more scrap.
	bool Busy() const { return CallAt > 0.0; }
	// The run now (Waiting before a call).
	const DeadIronScrap::RunState& Now() const { return State; }
	double RunSeconds() const { return RunT; }
	const DeadIronScrap::Run& TheRun() const { return *RunPlan; }
	// What it fetches.
	static int32 PenceFor(const ADILoosePart* L);
	// The prompt's words for it: what is in it and what it's worth, or where the lorry is.
	FString StatusWords() const;
	// The contents listed, for the call's confirmation ("engine block 210 kg, door 35 kg ... £4.12").
	FString ListWords(int32 Most = 6) const;
	// Whether the look along Dir from Eye meets the skip itself first (not a part in it), and how far.
	bool LookedAt(const FVector& Eye, const FVector& Dir, float MaxCm, float& OutCm) const;
	// The lorry's frame in the world now (its rear axle's middle on the ground, +x forward), and whether it's out.
	bool LorryWorld(FTransform& Out) const;
	UStaticMeshComponent* SkipMesh() const { return Body; }

	// ---- host ----
	// Into the skip: a real thing dropped in from above, landing on what's there. False and Say why not.
	bool HostScrap(ADILoosePart* L, APawn* By, FString& Say);
	// Out of it, put down on the ground beside it on By's side. False and Say why not.
	bool HostTakeOut(ADILoosePart* L, APawn* By, FString& Say);
	// Mr Hughes called: his lorry sets off. False and Say why not (empty, or it's away already).
	bool HostCall(APawn* By, FString& Say);
	// Where a part would land (its bottom's middle) and how high its top would stand over the skip's bottom; false if
	// it finds no spot (too big for it, or nowhere it fits). (The scrap check asks too.)
	bool FindLanding(const ADILoosePart* L, FTransform& OutAt, double& OutTopZ) const;
	// (Host) pounds Mr Hughes has paid for skips this game, and the pence on his slate.
	int32 HostPaid() const { return PaidPounds; }
	int32 HostOwed() const { return OwedPence; }
	// (Host, the tests) the run's clock put on by Seconds (the lorry's time off in Mr Hughes's yard).
	void HostSkipAhead(double Seconds);
	// Seconds the run has stood waiting for something in the lorry's way.
	double WaitedFor() const { return Paused; }

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Chains;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Lorry;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Arms;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Legs;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Wheels;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Barrels;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Rods;
	UPROPERTY()
	TArray<TObjectPtr<USpotLightComponent>> Lamps;
	UPROPERTY()
	TObjectPtr<UAudioComponent> EngineIdle;
	UPROPERTY()
	TObjectPtr<UAudioComponent> EngineWork;

	// Replicated: its home, when it was called (server time; 0: not called) and how long the run stood waiting.
	UPROPERTY(ReplicatedUsing = OnRep_Home)
	FTransform HomeAt;
	UPROPERTY(Replicated)
	double CallAt = 0.0;
	UPROPERTY(Replicated)
	float Paused = 0.f;
	UFUNCTION()
	void OnRep_Home();

	TUniquePtr<DeadIronScrap::Run> RunPlan;
	DeadIronScrap::RunState State;
	double RunT = 0.0;
	// (Host) the steps done this run: hooked (contents frozen, pence fixed), paid, gone (contents destroyed), done.
	bool bHooked = false, bPaid = false, bGone = false;
	int32 RunPence = 0, RunParts = 0;
	// (Host) pence earned but not yet paid (the purse holds whole pounds), and pounds paid this game (the tests).
	int32 OwedPence = 0;
	int32 PaidPounds = 0;
	double RunKg = 0.0;
	FString CalledBy;
	// The run's last state this machine played sounds for.
	DeadIronScrap::EPhase LastPhase = DeadIronScrap::EPhase::Done;
	DeadIronScrap::ESkipAt LastSkip = DeadIronScrap::ESkipAt::Ground;
	bool bLastChains = false;
	bool bBuilt = false;
	double GroundAtHome = 0.0;

	double ServerNow() const;
	void BuildLorry();
	void Place(float Dt);
	// The ground's height under a point (cm), what it stands on.
	double GroundZ(const FVector& At, double Fallback) const;
	// The lorry's pose in the world, on the ground under its wheels.
	FTransform LorryOnGround(const DeadIronScrap::Pose& P) const;
	FTransform SkipOnLorry(const FTransform& Lorry, double Theta, bool bOnBed) const;
	bool HostBlocked(const FTransform& Lorry, double Speed) const;
	void HostSteps();
	void HostFreeze();
	void HostPay();
	void HostClear();
	void PlaySounds();
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastClang(FVector_NetQuantize At, bool bHeavy);
	UFUNCTION(NetMulticast, Reliable)
	void MulticastSay(const FString& S, FVector_NetQuantize At, float Within);
};
