// CLOSING THE GAME LOOP, stage L2 (Docs/Loop.md "Stage L2"): customer commissions in the world, host side.
//
//   - DEALING: a commission now and then (Data/Loop/commissions.json "deal"), dealt from the game's seed
//     (Sim/Loop/Commission DealCommission): a working, collector or trade customer, the kind they want, the
//     brief, and whether it is delivered to the customer's place (a place on the estate from the director's
//     pool, named as calls name places) or collected at the yard. Posted on the shed's noticeboard as a card
//     (UDIContractSubsystem::HostPost: never lost, paid less a little at a time past its date).
//   - THE JOB SHEET: once taken, the team's truck of that kind that comes nearest the brief carries the sheet
//     (Loop/UDICommissionSheet) with a tick for each line met, worked out again twice a second.
//   - DELIVERED: driven (or carried) to the customer's place and stopped there with someone by it, the
//     customer looks it over: short, they say what is wrong; right, the sheet says so and a left click on it
//     hands it over (Loop/UDICommissionHands -> HostHandOver). The price (its base and the extras met) goes
//     on the card, the contract's goal "custom:commission" holds, and the book pays it. The truck is theirs
//     (no longer DIOwned) and goes once nobody is near.
//   - COLLECTED: once a truck of that kind in the yard meets every must-have, the customer is told and comes
//     (ComeAfter seconds of play) with their own vehicle and trailer, stood by the yard: their Scout towing a
//     car transporter trailer (the car transporter thread's, through StandHitched and Lashed), or their own
//     Lomond Carrier. The team loads the truck and straps it down (the Carrier: winched up the deck, home at
//     the headboard, ramps up); loaded, the customer looks it over, pays, and drives off down the way out of
//     the yard (Sim/Loop/Commission PathOut and Follow through the rig's controls); gone once out of sight.
//   - LEADS: a taken commission for a kind the team has no truck of tells the director (HostSetLeads).
//   - SAVED: section "commission" (the seed, what is dealt, every commission). A rig on its way or in the yard
//     at a save comes again a minute after the load.
//
// Checks: SimTest/Commission (the rules); -DICommissionTest=host|guest (Tools/commission_test.ps1).
#pragma once

#include "CoreMinimal.h"
#include "Sim/Loop/Commission.h"
#include "Subsystems/WorldSubsystem.h"
#include "DICommissionSubsystem.generated.h"

class ADITruck;
class APawn;
namespace DeadIronContracts
{
struct Contract;
struct Goal;
}

UCLASS()
class UDICommissionSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDICommissionSubsystem* Get(const UObject* WorldContext);
	// Data/Loop/commissions.json, read once.
	static const DeadIronLoop::CommissionTuning& Tune();
	// A customer's own vehicle, trailer, or a truck handed over: not the team's, never saved or sold.
	static const FName CustomerTag;
	// The contract type every commission's card is posted as, and its goal's key.
	static const FName GoalKey;

	// ---- The car transporter trailer (thread "Add a car transporter trailer") wires these; until it does, no
	// commission is collected with a car trailer (they are delivered instead). ----
	// Host: a trailer of kind Trailer stood hitched behind Tow; null if it can't be.
	static TFunction<ADITruck*(ADITruck* /*Tow*/, FName /*Trailer*/)> StandHitched;
	// Host: whether Truck is on Trailer's bed, strapped down and ready to tow (bed level); Why says what isn't.
	static TFunction<bool(const ADITruck* /*Trailer*/, const ADITruck* /*Truck*/, FString& /*Why*/)> Lashed;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// ---- Host ----
	const std::vector<DeadIronLoop::Commission>& All() const { return List; }
	const DeadIronLoop::Commission* FindByContract(int32 Contract) const;
	// What a customer sees of a truck when they look it over.
	DeadIronLoop::TruckLook HostLook(ADITruck* Truck) const;
	// A left click on a truck at its customer's place: looks it over and, if every must-have is met, hands it
	// over and the card is paid. Said: what to tell the player either way.
	bool HostHandOver(ADITruck* Truck, APawn* By, FString& Said);
	// The customer's rig in the yard for a collected commission (null: none yet), and its trailer.
	ADITruck* RigOf(int32 Contract) const;
	ADITruck* TrailerOf(int32 Contract) const;
	// The rig's driving away (it has started to).
	bool RigDriving(int32 Contract) const;
	// Seconds of play a customer takes to come to the yard once told (the test shortens it).
	static float ComeAfter;
	// Tests: a commission dealt as asked (its customer, kind and handover, these brief items, delivered at
	// Place (Unreal, cm) if given), posted at once whatever the tier. Its contract's id, 0 if refused.
	int32 HostDealFor(DeadIronLoop::ECustomer Who, FName Kind, DeadIronLoop::EHandover How, const std::vector<DeadIronLoop::BriefItem>& Items, const FVector* Place = nullptr);
	// Tests: count the rig as loaded and strapped (the haul and trailer tests drive the real loading).
	void HostTestLoaded(int32 Contract);
	// The save's text, and back (false if it doesn't read: nothing changes).
	FString SaveText() const;
	bool LoadText(const FString& Text);

private:
	std::vector<DeadIronLoop::Commission> List;
	uint32 Seed = 0;
	int32 Dealt = 0;
	double NextDeal = -1.0;
	float SinceStep = 0.f;
	bool bReadyLogged = false;
	// Every truck's last moment its engine was running (the book's clock), by its actor name.
	TMap<FString, double> LastRan;
	std::vector<std::string> LeadsSent;
	FDelegateHandle SpawnedHandle;

	struct FLive
	{
		TWeakObjectPtr<ADITruck> Rig, Trailer, Handed, Loaded;
		std::vector<DeadIronLoop::P2> Path;
		double Along = 0;
		float Driving = -1.f;   // seconds since the rig set off (below 0: not yet)
		float Quiet = 0.f;      // seconds nobody has been near what is going
		bool bTestLoaded = false;
	};
	TMap<int32, FLive> Lives;

	void FitOut(AActor* A);
	void HostStep(float Dt);
	void Sync();
	void DealIfDue();
	bool Deal(int32 N, DeadIronLoop::Commission& C, const FVector* Place, bool bAnyTier);
	int32 Post(DeadIronLoop::Commission& C, bool bAnyTier);
	void StampRunning();
	void Work(DeadIronLoop::Commission& C, float Dt);
	void Accept(DeadIronLoop::Commission& C, ADITruck* Truck, const std::vector<DeadIronLoop::CheckLine>& Lines);
	bool StandRig(DeadIronLoop::Commission& C);
	bool IsLoaded(const DeadIronLoop::Commission& C, FLive& L, ADITruck* Truck, FString& Why) const;
	void DriveRigs(float Dt);
	void Clear(int32 Contract, bool bRigToo);
	void Leads();
	void Sheets(const DeadIronLoop::Commission& C, ADITruck* Best, const std::vector<DeadIronLoop::CheckLine>& Lines);
	TArray<ADITruck*> TrucksOf(const FString& Kind) const;
	TArray<APawn*> Players() const;
	bool AnyoneWithin(const FVector& At, float Cm) const;
	void Tell(const FString& Line, const FVector* Near = nullptr, float Within = 0.f) const;
	FVector PlaceOf(const DeadIronLoop::Commission& C) const;
	FString KindName(const std::string& Kind) const;
	double Now() const;
	bool IsHost() const;
	bool Holds(const DeadIronContracts::Contract& C, const DeadIronContracts::Goal& G) const;
};
