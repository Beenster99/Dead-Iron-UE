// CLOSING THE GAME LOOP, stage L3: restore or break (Docs/RestoreOrBreak.md), in the world.
//
//   - THE STORES: every salvaged part (an ADILoosePart not new from the parts book) lying in the yard, on the
//     shed's shelving or floor, graded as the wreck survey grades it. Every machine counts its own (the parts,
//     their tags, finishes and wear all replicate), so a friend reads the same stores as the host. Saved in the
//     section "stores" (the shop's own section keeps what it delivered), so a loaded game has the same stores.
//   - WHAT THE TEAM'S TRUCKS WANT: each owned truck's places with nothing in them that the survey would count.
//     The parts book shows, for a part, how many are in stores and which of the team's trucks want one.
//   - THE VERDICT: once enough of a wreck is surveyed, the clipboard says what restoring it, breaking it for
//     parts and selling it as found would each leave the team, and advises one (Sim/Loop/Verdict.h).
//   - WANTS ON THE CB: other yards call wanting a big part (the CB's own lines: the AI despatcher is on hold),
//     and the team can ask someone to listen out for a part; the CB's "Parts wanted" page (Loop/SDIWantsPage)
//     lists both. Host: deals, calls, sells and buys; guests get the page's lines through their UDIWantsRadio.
//
// Checks: SimTest/Loop restore_break_test (the rules); -DIStoresTest=host|guest (Tools/stores_test.ps1).
#pragma once

#include <set>
#include <string>
#include <vector>

#include "CoreMinimal.h"
#include "Sim/Loop/Stores.h"
#include "Sim/Loop/Verdict.h"
#include "Sim/Loop/Wants.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIStoresSubsystem.generated.h"

class ADILoosePart;
class ADITruck;
class APawn;

UCLASS()
class UDIStoresSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIStoresSubsystem* Get(const UObject* WorldContext);
	// Data/Loop/scarcity.json's verdict and wants numbers, read once.
	static const DeadIronLoop::VerdictTuning& VerdictTune();
	static const DeadIronLoop::WantsTuning& WantsTune();

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// ---- every machine ----
	// The stores and the fleet's wants as this machine sees them now (counted again every second).
	const std::vector<DeadIronLoop::StoredPart>& Stores() const { return StoreList; }
	const std::vector<DeadIronLoop::StoresTruck>& Fleet() const { return FleetList; }
	// The loose parts in stores, in the same order as Stores().
	const TArray<TWeakObjectPtr<ADILoosePart>>& StoredActors() const { return StoreActors; }
	// Counted again now (the hands-off check's; the tick does it every second).
	void Recount();
	// Whether a loose part is in stores: salvaged (not new), lying, in the yard.
	bool InStores(const ADILoosePart* L) const;
	// The parts book's lines for a kind's place ("In your stores: ...", "Wanted by: ...").
	std::vector<std::string> BookLines(const std::string& Kind, const std::string& Place) const;
	// The grade a loose part would get on the survey.
	DeadIronSurvey::Grade GradeOf(const ADILoosePart* L) const;
	// The yard's middle (the shed's delivery spot) and how far round it counts (cm); false: no yard here.
	bool Yard(FVector& OutMiddle, double& OutRadius) const;
	// A kind's short name ("Colossus").
	static FString KindTitle(const std::string& Kind);

	// ---- the verdict (host) ----
	// The verdict on a wreck once enough of it is surveyed; false before then (or with no survey here).
	bool HostVerdict(ADITruck* Truck, DeadIronLoop::Verdict& Out) const;
	// The clipboard's lines for it, one string ("" before it can be given).
	FString HostVerdictWords(ADITruck* Truck) const;

	// ---- wants on the CB (host deals and decides; the page's lines go to every guest) ----
	// Shop days now.
	int32 Day() const;
	// The yards' wants open today, and the team's asks.
	const std::vector<DeadIronLoop::YardWant>& Wants() const { return WantList; }
	const std::vector<DeadIronLoop::Ask>& Asks() const { return AskList; }
	// What the team can ask about: the big parts of the kinds in its fleet or its stores.
	std::vector<DeadIronLoop::WantablePart> Askable() const;
	// Host: a stored part that fills a want (lying anywhere in the yard, off a truck, good enough); null if none.
	ADILoosePart* HostFillerFor(const DeadIronLoop::YardWant& W) const;
	// Host: sell to a yard's want. False and Say why if it can't be done.
	bool HostSellToWant(int32 WantId, APawn* By, FString& Say);
	// Host: ask around for a part. False and Say why.
	bool HostAsk(const FString& Kind, const FString& Place, APawn* By, FString& Say);
	// Host: buy what someone has found for an ask: paid now, on the parts van. False and Say why.
	bool HostBuyFound(int32 AskId, APawn* By, FString& Say);
	// Host: a yard's want put up now (the hands-off check's: the deal's own wants come when they come).
	void HostTestWant(const DeadIronLoop::YardWant& W);
	// A guest's machine: the host's wants, asks and day.
	void GuestSet(int32 OnDay, const TArray<FString>& Lines);
	// Bumped whenever the wants or asks change here (the page redraws).
	int32 Serial() const { return WantSerial; }

	// The save ("stores"): every stored part the shop didn't deliver, the asks, the wants filled and the seed.
	FString SaveText() const;
	void HostLoad(const FString& Text);

private:
	std::vector<DeadIronLoop::StoredPart> StoreList;
	TArray<TWeakObjectPtr<ADILoosePart>> StoreActors;
	std::vector<DeadIronLoop::StoresTruck> FleetList;
	float CountClock = 0.f;

	uint32 Seed = 0;
	bool bSeeded = false;
	std::vector<DeadIronLoop::YardWant> WantList;
	std::vector<DeadIronLoop::Ask> AskList;
	std::set<int> Filled, Heard;
	int32 NextAsk = 1, WantDay = -1, WantSerial = 0, SentSerial = -1;
	float WantClock = 0.f;
	bool IsHost() const;
	void HostSeed();
	void HostTickWants();
	void HostSendWants();
	void HostHear(const FString& Caller, const FString& Title, const FString& Text);
	TArray<FString> WantLines() const;
};
