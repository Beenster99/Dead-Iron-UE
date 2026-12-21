// Contracts in the world (Docs/Contracts.md): paid work for the team. The host holds the book
// (Sim/Contracts: what's on offer, what's taken, the two clocks, pay, the purse, reputation and tiers),
// steps it against what is true in the world a couple of times a second, and writes what players see to
// ADIContractState. Every machine reads the purse and the list here, and draws the taken contracts at
// the top left of the screen.
//
// Work reaches the team three ways, and all three post through HostPost: the shed's noticeboard (this
// area's fixed cards, Data/Contracts/<map>_board.json, and the job director's), the CB radio, and
// chance encounters. The purse buys vehicles at the board (Data/Contracts/prices.json; every game
// starts with a rough Scout instead of a free truck), the shed's upgrades and the shop's parts: they all end in HostCharge.
//
// The shared interface other areas build against is /mnt/project-files/contracts/interfaces.md.
#pragma once

#include "Contracts/DIContractState.h"
#include "CoreMinimal.h"
#include "Sim/Contracts/Contracts.h"
#include "Sim/Contracts/Economy.h"
#include "Sim/Contracts/Fixed.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIContractSubsystem.generated.h"

class ADITruck;
class AHUD;
class APawn;
class UCanvas;

DECLARE_MULTICAST_DELEGATE_TwoParams(FDIContractPaid, const FString& /*Label*/, int32 /*Amount*/);

UCLASS()
class UDIContractSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIContractSubsystem* Get(const UObject* WorldContext);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// ---- Host only ----
	// Posts an offer (the director, the CB and encounters call this). 0 if its tier isn't open yet.
	int32 HostPost(const DeadIronContracts::Offer& O, bool bEvenIfLocked = false);
	bool HostTake(int32 Id, APawn* By, FString* Why = nullptr);
	bool HostWithdraw(int32 Id);
	bool HostGiveUp(int32 Id);
	// Another clue: a narrower wedge and less pay; the id is kept.
	bool HostAmend(int32 Id, const DeadIronContracts::Wedge& Where, int32 NewPay);
	// The poster rewrites an open contract's brief, or holds an offer on the board longer (Book::Rebrief, Hold).
	bool HostRebrief(int32 Id, const FString& Brief);
	bool HostHold(int32 Id, double Seconds);
	// Something bought (a vehicle, an upgrade, a part). False and why if the purse can't cover it.
	bool HostCharge(const FString& Label, int32 Amount, FString* Why = nullptr);
	void HostRefund(const FString& Label, int32 Amount);
	// Settings > Debug (testing): the purse to £1,000,000, the reputation to the last tier's.
	static constexpr int32 DebugPurse = 1000000;
	// They hold for the rest of this run of the game: applied again to a book loaded or made later.
	void HostMaxPurse();
	void HostMaxReputation();
	// Paid once per Id.
	bool HostAward(const FString& Id, const FString& Label, int32 Amount);
	// The Goal.Who a truck answers to ("running", "upright", "stopped", "at", "home", "found").
	void HostTagTruck(ADITruck* T, const FString& Tag);
	ADITruck* HostTruckOf(const FString& Tag) const;
	// Host: write the board's cards again now (a wreck's job sheet was written: Wreck/DIWreckSubsystem).
	void HostRefreshViews() { Write(); }
	// Who answers Goal.Kind "custom" with Goal.Arg == Key (and "fixed" / "delivered" under those keys).
	void SetCustomFacts(FName Key, TFunction<bool(const DeadIronContracts::Contract&, const DeadIronContracts::Goal&)> Fn);
	// The book itself, for the save and the tests.
	DeadIronContracts::Book* HostBook() { return Book.Get(); }
	// A vehicle ordered at the board was stood: takes its price (or uses up the free truck).
	void HostBought(FName Kind, bool bTruck, const FString& Name);

	// ---- Every machine ----
	int32 Purse() const;
	int32 Reputation() const;
	int32 TierOpen() const;
	const TArray<FDIContractView>& Contracts() const;
	const FDIContractView* Find(int32 Id) const;
	// The clock the contracts' times are on: seconds of play (not the weather's clock).
	double Now() const;
	// What ordering a kind at the board costs now (0: the free first truck, or a test run).
	int32 PriceOf(FName Kind, bool bTruck) const;
	// The kinds of contract (Data/Contracts/types.json).
	const std::vector<DeadIronContracts::TypeDef>& Types();

	// --- The Economy setting (Sim/Contracts/Economy.h, Data/Contracts/economy.json) ---
	// Every level, read once.
	static const DeadIronContracts::Economy& EconomyLevels();
	// Every machine: the level this game is played on (the host's book; a guest what the host sent).
	const DeadIronContracts::EconomyLevel& Level() const;
	// Every machine: a list price on this game's level (bFuel: diesel or petrol).
	int32 Dear(int32 ListPrice, bool bFuel = false) const;
	// Host, a new game (UDISaveGames, once the level is up): the book begins on Settings > Gameplay's
	// Economy level (its start money), and the start Scout stands in the yard in the level's condition,
	// for nothing. For: the player it stands in front of if the yard has no bay.
	void HostBeginNewGame(APawn* For);
	// --- What the team has discovered (new vehicles plan N0b, Docs/Discovery.md) ---
	// Host: a kind of vehicle discovered (a wreck surveyed with the clipboard, one bought or owned, one in a
	// shed bay). True if it is new to the team; unless bQuiet, everyone then sees a line saying what it adds.
	bool HostMarkSurveyed(FName Kind, bool bQuiet = false);
	// Every machine: whether the team has discovered a kind (the host's book; a guest what the host sent).
	bool Discovered(FName Kind) const;
	// Every machine: whether a kind is in the parts book, its manual on the shelf and its chart on the
	// board: discovered, or the level shows everything (booksNeedDiscovery off), or a hands-off test run
	// that isn't checking discovery (EveryKindKnownForTests).
	bool Known(FName Kind) const;
	bool ManualOpen(FName Kind) const { return Known(Kind); }
	// Every machine: the kinds the parts book leaves out now (empty: it shows them all).
	TArray<FName> UnknownKinds(const TArray<FName>& AllKinds) const;
	// Hands-off test runs see every kind (so the shop, manuals and charts checks keep their trucks), except
	// the contracts' co-op check, which checks discovery itself on host and guest.
	static bool EveryKindKnownForTests();
	FSimpleMulticastDelegate OnChanged;
	FDIContractPaid OnPaid;

	// Whether this is the contracts' own hands-off check (-DIContractTest=host|guest).
	static FString TestRole();

private:
	TUniquePtr<DeadIronContracts::Book> Book;
	DeadIronContracts::Tuning BaseTune;
	// The level the shop's prices were last set for, on this machine.
	FString PricedFor;
	void UseLevel();
	UPROPERTY() TObjectPtr<ADIContractState> State;
	std::vector<DeadIronContracts::TypeDef> TypeList;
	DeadIronContracts::Prices PriceList;
	bool bDataRead = false, bFixedPosted = false, bCharging = true;
	float SinceStep = 0.f, SinceWrite = 0.f, FixedWaited = 0.f, SincePins = 1.f, SinceStates = 0.f;
	int32 WrittenVersion = -1;
	TMap<FString, TWeakObjectPtr<ADITruck>> Tagged;
	TSet<FString> FoundOnce;
	TMap<FName, TFunction<bool(const DeadIronContracts::Contract&, const DeadIronContracts::Goal&)>> Custom;
	FDelegateHandle HudHandle;
	TArray<uint8> PendingLoad;
	bool bHasPendingLoad = false;

	static bool bDebugPurseAsked, bDebugRepAsked;
	void ApplyDebugAsks(const TCHAR* When);
	void HostDiscoverFromYard();
	void ReadData();
	ADIContractState* FindState() const;
	void Write();
	void PostFixed(float Dt);
	bool Holds(const DeadIronContracts::Contract& C, const DeadIronContracts::Goal& G);
	void DrawHud(AHUD* Hud, UCanvas* Canvas);
	static void RegisterSave();
	friend struct FDIContractFacts;
};
