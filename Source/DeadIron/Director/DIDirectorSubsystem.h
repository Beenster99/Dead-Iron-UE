// The job director in the game (Docs/Director.md): deals the estate's work, stands the callers' trucks,
// posts the offers, and runs the CB.
//
// Every machine, once the estate's ground (ADIEstate) and trees (ADIFoliage) have loaded: reads the map's
// features (features.json, Data/Director/landmarks.json) and prints the paper map (Sim/Chart) for the
// map's panel (Chart/SDIChart).
// Host: finds the pool of places (Sim/Director/Sites.h), begins the director from the game's seed (or the
// save's), and every couple of seconds:
//   - deals what's due (board cards, CB call-ins, and now and then Despatch's call to a cab out on the estate);
//   - stands each deal's truck where it was dealt (UDITruckSubsystem::Spawn; her condition dealt on
//     her alone by UDIFixSubsystem::HostFitOutAs, a recovery job through UDIRecoverySubsystem::MakeJob), tags her
//     for the contract's goals (UDIContractSubsystem::HostTagTruck "dir-<n>") and posts the offer
//     (HostPost; Offer.Seed "dir:<n>"). A CB deal's call-in, or a cab's, is heard on the radio (ADIRadioState);
//   - when a contract ends (done, expired, lost, withdrawn), tells the director and takes her truck away
//     once nobody is near (as if her owner drove her off);
//   - answers the CB's hands: a call back (another clue, a narrower wedge, a little less pay: HostAmend),
//     a bearing from a cab, taking a CB job over the air.
// The save keeps the director (section "director"): its seed and deals, and each job's calls.
//
// Hands-off check: -DIDirectorTest=host|guest (Director/DIDirectorTest.h, Tools/director_test.ps1).
#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Subsystems/WorldSubsystem.h"
#include "Director/Director.h"
#include "Director/Sites.h"
#include "Radio/CallIn.h"
#include "Radio/Despatcher.h"
#include "Radio/DIRadioState.h"   // (FDIRadioCall: held by value in SavedCalls)
#include "Radio/DIDespatcher.h"   // (the host's line to Despatch, held by TUniquePtr)
#include "Chart/MapLayers.h"
#include "Chart/PaperMap.h"
#include "Chart/Grid.h"
#include "Sim/Vehicle/VecMath.h"
// (Whole: the generated code deletes GroundView, so its type must be complete here.)
#include "Sim/Director/EstateDirectorGround.h"
// (The paper map printed off the game thread: the features, the sheet and its top layers. In the .cpp.)
struct FDIPaperMapJob;

#include "DIDirectorSubsystem.generated.h"

class ADITruck;
class ADIRadioState;
class APawn;
class UTexture2D;
struct FDIRadioCall;

namespace DeadIronDirector
{
class FEstateDirectorGround;
}
namespace DeadIronSim
{
struct Json;
}

UCLASS()
class UDIDirectorSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIDirectorSubsystem* Get(const UObject* WorldContext);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	// (Out of line: GroundView's type is only declared here.)
	virtual ~UDIDirectorSubsystem() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// Every machine: whether the map's features are read and its sheet printed.
	bool IsReady() const { return bReady; }
	const DeadIronDirector::Features& MapFeatures() const { return Feat; }
	const DeadIronChart::Sheet& Sheet() const { return Printed; }
	UTexture2D* SheetTexture() const { return SheetTex; }
	// (Sim/Chart/MapLayers) The sheet's ground alone, for the chart panel, which draws the top layers over it sharp at
	// any zoom; SheetTexture has them inked in (the shed's wall map).
	UTexture2D* GroundTexture() const { return GroundTex; }
	const DeadIronChart::Layers& MapLayers() const { return Layered; }
	// The map's National Grid (the pack's origin): grid references on the paper map (Sim/Chart/Grid).
	const DeadIronChart::Grid& MapGrid() const { return GridFrame; }
	// Where the yard is (sim metres).
	DeadIronDirector::Point Yard() const { return Feat.Yard; }

	// The shed's CB set: where it stands (Unreal, cm), and whether a pawn can use a set: in any truck's
	// seat (every cab has one), or standing by the shed's.
	// (Out: where a player stands to use it, in front of the shelf.)
	bool SetAt(FVector& Out) const;
	// The shed's set itself (on the office desk, the spot tagged SetSpotTag), for its click (UDIRadioHands).
	const AActor* SetActor() const { return ShedSetActor.Get(); }
	static const FName SetSpotTag;
	// Whether the shed's set and (given) a truck's cab set are up, with their models; Why if not.
	bool HasSets(const class ADITruck* T, FString& Why) const;
	bool AtSet(const APawn* Pawn) const;
	// Whether the trucks have their sets (every truck has, since 2026-12-15).
	bool HasCabSets() const;
	// Whether a pawn is in a cab out on the estate, away from the yard (a bearing can be taken there).
	bool InCabAway(const APawn* Pawn) const;
	static constexpr float SetReach = 260.f;

	// ---- host: the CB's hands ask, the answer is said back to the player ----
	bool HostCallBack(APawn* By, int32 Deal, FString& Said);
	bool HostBearing(APawn* By, int32 Deal, FString& Said);
	bool HostTake(APawn* By, int32 Deal, FString& Said);
	void HostPencil(APawn* By, float X, float Z);
	// The despatcher (Docs/Despatcher.md): a question asked on the CB by a player at a set. Picks the job
	// (their newest taken one, else the newest call-in), and says back what the AI is given (Turn: the
	// sheet, where they are, the question), the sheet alone (for the reply's checks), her scripted answer
	// (no AI), and how weak the signal is (0 the shed's set, 1 the far end of the estate). False: not at a
	// set (Scripted says so).
	// bCaller: put through to the caller (their rules, what they can hear). System: the AI's rules for whoever
	// answers; Caller: who rang ("Donald from the forestry"), for their voice.
	bool HostDespatch(APawn* By, const FString& Question, bool bCaller, FString& System, FString& Turn, FString& SheetText, FString& Scripted, FString& Caller, float& Weak);
	const DeadIronRadio::Despatcher& GetDespatcher() const { return Despatch; }
	// The host: the team's one line to Despatch (Radio/DIDespatcher: keys, voices, the AI), null elsewhere.
	FDIDespatcher* HostLine() const { return Line.Get(); }
	// How weak a player's signal is at their set: 0 the shed's (or a cab by the yard), 1 a cab at the far end
	// of the estate (more static through their CB filter).
	float WeakAt(const APawn* Pawn) const;

	// ---- host: for the hands-off check ----
	// Deals one of a type from a source now (Type "" any), stands and posts it. Returns the deal's number (0: none fits).
	// (Closing the game loop L1) Variant: "" dealt as ever, "-" the plain job, else that harder form. For: who
	// asked ("standing:<id>": a run of standing work, Loop/UDIEarnSubsystem), dealt at any tier.
	int32 HostDealNow(DeadIronDirector::Source From, const FString& Type, const FString& Variant = FString(), const FString& For = FString());
	ADITruck* TruckOf(int32 Deal) const;
	int32 ContractOf(int32 Deal) const;
	const DeadIronDirector::Director& GetDirector() const { return Dir; }
	// Where on the ground a place is (Unreal, cm), and whether the director saves and loads the same.
	FVector GroundAt(double X, double Z) const;
	// (Game loop L2) A place as a call or card names it ("south-west of the quarry"), for anything posting work.
	FString NameOfPlace(const DeadIronDirector::Site& S) const { return PlaceName(S); }
	// (Game loop L2, Docs/Loop.md "Leads") Host: the kinds the team's commissions are after; rumoured wrecks lean
	// toward them (Director::SetLeads). Not saved: the commissions set it again.
	void HostSetLeads(const std::vector<std::string>& Kinds, double Chance, double Weight) { Dir.SetLeads(Kinds, Chance, Weight); }
	bool HostSaveRoundTrip(FString& Why) const;
	// "host" or "guest" under -DIDirectorTest=, else empty.
	static FString TestRole();
	const DeadIronRadio::Radio& GetRadio() const { return Radio; }

	// Seconds of play on the contracts' clock (UDIContractSubsystem::Now).
	double Now() const;
	// Sim metres of a place in the world, and back.
	static DeadIronDirector::Point ToSim(const FVector& At) { return {At.X / 100.0, At.Y / 100.0}; }

private:
	bool bReady = false, bHostBegun = false;
	float Waited = 0.f, StepClock = 0.f, GuestWaited = 0.f;
	DeadIronDirector::Features Feat;
	DeadIronChart::Sheet Printed;
	DeadIronChart::Grid GridFrame;
	UPROPERTY() TObjectPtr<UTexture2D> SheetTex;
	UPROPERTY() TObjectPtr<UTexture2D> GroundTex;
	DeadIronChart::Layers Layered;
	// The map's features read and its sheet printed on a pool thread (0.21.0: 3.3 s on the game thread at the start);
	// TryReady finishes it on the game thread once it's done.
	TSharedPtr<FDIPaperMapJob> MapJob;
	TFuture<void> MapJobDone;
	FDelegateHandle TearDownHandle;
	void FinishReady();
	void WaitForMapJob();
	TUniquePtr<DeadIronDirector::FEstateDirectorGround> GroundView;
	DeadIronDirector::Director Dir;
	DeadIronRadio::Radio Radio;
	DeadIronRadio::Despatcher Despatch;
	FVector ShedSet = FVector::ZeroVector, ShedFront = FVector::ForwardVector;
	bool bHaveSet = false, bWarnedCabSet = false;
	TWeakObjectPtr<AActor> ShedSetActor;
	// Each kind's cab set (Data/Radio/cab_sets.json, Tools/radio/place_cab_sets.py): in her design frame.
	struct FCabSet
	{
		DeadIronSim::V3 Mount;
		double Yaw = 0.0;
	};
	TMap<FName, FCabSet> CabSets;
	float CabSetClock = 0.f;
	void PlaceShedSet(const DeadIronSim::Json& RadioJson);
	void ReadCabSets();
	void HangCabSets();
	// Every machine: the cabs' sets shown (every truck has one, since 2026-12-15).
	void ShowCabSets();
	// Host: the shed's radio and board upgrades onto the dealing and the call-ins (when they change).
	void ApplyUpgrades();
	int32 UpgradesSeen = -2;
	TWeakObjectPtr<ADIRadioState> State;
	TUniquePtr<FDIDespatcher> Line;
	FDelegateHandle LineHeard;

	// Host: each live deal's truck and what the CB has said of it.
	struct FLive
	{
		TWeakObjectPtr<ADITruck> Truck;
		int32 CallBacks = 0;
		TArray<DeadIronDirector::Point> Bearings;
		double LastCallBack = -1e9;
		bool bFound = false;
		bool bEnded = false;
		int32 BasePay = 0;
		double LastAskDist = -1;   // the despatcher: how far the last asker was (closer or further)
	};
	TMap<int32, FLive> Lives;
	// Deals waiting to be stood (one a tick; Fitting is the last stood, until her fixing has her).
	struct FPending
	{
		DeadIronDirector::Deal D;
	};
	TArray<FPending> Queue;
	TWeakObjectPtr<ADITruck> Fitting;
	// A loaded game's director and calls, until the host has begun.
	FString SavedText;
	TArray<FDIRadioCall> SavedCalls;
	bool bLoaded = false;

	void TryReady();
	void HostBegin();
	void HostStep();
	void Stand(const DeadIronDirector::Deal& D);
	void Post(const DeadIronDirector::Deal& D, ADITruck* T);
	void HearFirst(const DeadIronDirector::Deal& D);
	void Publish();
	FString PlaceName(const DeadIronDirector::Site& S) const;
	// The call-in as heard from where it was taken (the yard, or a cab out on the estate: Director::FromOf).
	DeadIronRadio::Call FirstCall(const DeadIronDirector::Deal& D, const DeadIronDirector::Site& S) const;
	// How near someone must come to find her (a wreck's lie: Wreck/DIWreckSubsystem).
	double FoundFor(const DeadIronDirector::Deal& D) const;
	// From her place to the nearest point of its way (sim, a unit vector): a barn's open front faces it.
	void WayOut(const DeadIronDirector::Site& S, double& OutX, double& OutZ) const;
public:
	// [Bikes M6] The nearest point of any of the map's ways (tracks) to (X, Z) (sim m): the job sheet's way in.
	bool NearestWay(double X, double Z, double& OutX, double& OutZ) const;
private:
	FDIRadioCall ToRep(const DeadIronDirector::Deal& D, const DeadIronRadio::Call& C, int32 Contract) const;
	// Where those in a truck's cab away from the yard are (a cab's call-in is dealt for one of them).
	void CabsAway(std::vector<DeadIronDirector::Point>& Out) const;
	void Players(std::vector<DeadIronDirector::Point>& Out) const;
	void SaveTo(TArray<uint8>& Out) const;
	void LoadFrom(const TArray<uint8>& In);
	static void RegisterSave();
};
