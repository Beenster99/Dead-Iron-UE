// The shed's upgrades in the game (Docs/Upgrades.md). The person's ask (2026-11-28): "add upgrades for our
// shed which is why we are earning money. There can be a lot of simple upgrades for us."
//
// Every machine: reads the catalogue (Data/Upgrades/upgrades.json, Sim/Upgrades), finds each upgrade's
// props in the level (actors tagged DIUpgrade_<id> by Tools/shed/ue_shed.py from
// Data/Upgrades/layout_upgrades.json), and shows the owned ones' props (hiding the rest, with no
// collision) and their lights (on the shed's light switch where they say so). The owned list comes from
// the host through ADIUpgradeState.
//
// Host: buys (HostBuy: the rules, then the contract core's purse through HostCharge) or grants
// (HostGrant: the shop, or a test), keeps the owned upgrades' kit laid to hand at their spots, does what
// Interact at an upgrade does (HostUse: the stove's wait for morning, the wireless's forecast), and saves
// the owned list in the save's "upgrades" section. Other areas ask Boost(): how much faster a job goes at
// a place (the jack, the tyre pump).
//
// The noticeboard's Upgrades page (SDIUpgradesPage) is registered with the board's pages (Shed/DIBoardPages).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Upgrades/Upgrades.h"
#include "DIUpgradeSubsystem.generated.h"

class APawn;
class ULightComponent;
class UStaticMeshComponent;

UCLASS()
class UDIUpgradeSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIUpgradeSubsystem* Get(const UObject* WorldContext);
	// Data/Upgrades/upgrades.json, read once.
	static const DeadIronUpgrades::FCatalogue& Catalogue();
	// Every machine: the prices on a game's Economy level (UDIContractSubsystem, as a game begins or loads).
	static void UseEconomy(double Prices);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// Every machine.
	const DeadIronUpgrades::FOwned& Owned() const { return Mine; }
	bool Owns(const FString& Id) const { return Mine.Has(TCHAR_TO_UTF8(*Id)); }
	// The team's money (the contract core's purse; 0 without one).
	int32 Purse() const;
	// Whether it can be bought now, and why not, in words.
	DeadIronUpgrades::EWhy CanBuy(const FString& Id, FString* Say = nullptr) const;
	// Anything owned changed (and the props have been shown or hidden).
	FSimpleMulticastDelegate OnChanged;
	int32 Version() const { return Changes; }
	// An upgrade's props in the level (looked for again every 2 s while there are none).
	TArray<AActor*> PropsOf(const FString& Id);
	// What stands in its place until it's bought (tagged DIUpgradeNot_<id>: the pit's cover plates, the
	// boards over the rooms' doorways), shown with collision while not owned.
	TArray<AActor*> NotPropsOf(const FString& Id);
	// Another area's actor made at run time that belongs to an upgrade (the overhead hoist, its remote):
	// tagged DIUpgrade_<id>, shown or hidden with the rest of its props.
	void Adopt(AActor* A, const FString& Id);
	int32 PropCount();
	// How many times faster a job goes at a place: the best owned upgrade boosting What ("jack",
	// "tyrePump") whose props are within its reach of At; 1 when none.
	static float Boost(const UObject* WorldContext, const FString& What, const FVector& At);

	// Host.
	bool HostBuy(const FString& Id, APawn* By, FString& Say);
	bool HostGrant(const FString& Id, FString& Say);
	// Interact at an upgrade's prop (the wall clock, the wireless): false and Say why not. The wall clock
	// (use "clock"): Id alone puts the estate's clock on to the next whole hour, "<id>:day" on a day.
	bool HostUse(const FString& Id, APawn* By, FString& Say);
	// Every machine: what the estate's clock reads, as the wall clock's prompt says it ("7 Dec 2026, 14:00").
	FString ClockText() const;
	// The yard floodlights' own switch (the person, 2026-12-03: "wired to a new light switch next to the
	// existing main switch"): the floodlight upgrade's prop tagged DIYardSwitch (null: not here or not
	// bought), whether they are on (every machine, from ADIUpgradeState), and the host flipping it.
	static const FName YardSwitchTag;
	AActor* YardSwitch();
	bool YardLightsOn() const { return bYardOn; }
	void HostFlipYardLights();
	// Host: everyone by a stove (any of Stoves, within 8 m) waits for first light: the clock to 7 o'clock.
	// The shed's stove, and a truck's tea stove (Vehicle upgrades V5). False and Say why not (day, someone away).
	static bool HostWaitForMorning(const UObject* WorldContext, const TArray<FVector>& Stoves, FString& Say);
	FString SaveText() const;
	void HostLoad(const FString& Text);
	// Every kit spot the host keeps: (upgrade, kind, where).
	struct FTap
	{
		FString Upgrade;
		FName Kind;
		FVector At = FVector::ZeroVector;
		FRotator Rot = FRotator::ZeroRotator;
		double Missing = 0.0;
		bool bPlaced = false;
		// How far under At what it stands on is (cm): the floor at a marked spot, the top of its prop.
		float Drop = 40.f;
		// Laid on the ground beside this prop, wherever it has been pushed (the bunds' cans: "tapBeside").
		TWeakObjectPtr<AActor> Beside;
	};
	const TArray<FTap>& Taps() const { return TapList; }

	// ADIUpgradeState, on a client: the host's list.
	void FromHost(const TArray<FString>& Ids);

private:
	DeadIronUpgrades::FOwned Mine;
	int32 Changes = 0;
	// The estate's ground the hardstanding was last laid on, and at which change (FirmGround).
	const void* FirmOn = nullptr;
	int32 FirmAt = -1;
	void FirmGround();
	TMap<FString, TArray<TWeakObjectPtr<AActor>>> Props;
	TMap<FString, TArray<TWeakObjectPtr<AActor>>> NotProps;
	TMap<FString, TWeakObjectPtr<AActor>> TapSpots;
	double PropsLookedAt = -1.0;
	int32 Looks = 0;
	struct FLit
	{
		TWeakObjectPtr<ULightComponent> Light;
		FString Upgrade;
		bool bSwitched = true, bFlicker = false;
		float Base = 0.f;
		bool bYard = false;   // on the yard lights' switch, not the shed's
	};
	TArray<FLit> Lights;
	bool bSwitchOn = true, bYardOn = true;
	// Each light on or off by its switch, and its tubes or face (the led_white slot) glowing with it.
	void ShowLights();
	// The wall clock's two hands (made here, on its prop), turned to the estate's clock.
	struct FClockHands
	{
		TWeakObjectPtr<AActor> On;
		TWeakObjectPtr<UStaticMeshComponent> Hour, Minute;
		FVector Mid = FVector::ZeroVector, Out = FVector::ForwardVector;
	};
	TArray<FClockHands> Clocks;
	// The wall map's face: the current map's printed sheet (UDIDirectorSubsystem::SheetTexture: the whole baked
	// tile, tinted by height, hill-shaded, with its contours, woods, water and ways) on the sheet in its frame.
	// (A placeholder of green squares until 3 Dec: the person asked for the real map.)
	struct FMapFace
	{
		TWeakObjectPtr<AActor> On;
		TWeakObjectPtr<class UWidgetComponent> Face;
		TSharedPtr<struct FSlateBrush> Brush;
		float Glow = -1.f;
	};
	static constexpr double MapFrameCm = 4.4, MapSheetOutCm = 1.3;
	static constexpr int32 MapPixels = 2048;   // (the sheet 2 m square since 2026-12-07: sharp at arm's length)
	TArray<FMapFace> MapFaces;
	TArray<TWeakObjectPtr<AActor>> MapsWanted;
	void MakeMapFaces();
	double HandsTurnedAt = -10.0;
	void MakeClockHands(AActor* A);
	void TurnClockHands();
	double TapClock = 0.0, Clock = 0.0, HandsClock = 0.0;
	TArray<FTap> TapList;

	void FindProps();
	void Apply();
	void Push();
	void LightUp(const FString& Id, AActor* A, const DeadIronUpgrades::FUpgrade& U);
	void TickTaps(float Dt);
	void MakeTaps();
	// The floor beside a prop's right-hand end (seen from its front), where a bund's can stands.
	static FVector BesideOf(const AActor* A);
	// The test plate shed's scrap panel (the person, 2026-12-03: "a mini shed for test plates so that I can
	// test stuff"): a rusty wing off a Ranger laid on its bench, laid again when none is left (tag DITestPanel).
	void TickTestPanel();
public:
	static const FName TestPanelTag;
private:
	bool IsHost() const;
};
