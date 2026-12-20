// Recovery in the world (Docs/Recovery.md): the host's RecoveryWorld (Sim/Recovery, plain C++), stepped
// inside the trucks' own tick (UDITruckSubsystem's step hooks), so a winch between two trucks, a rope
// between them, a plank under a wheel are solved in the one loop on the host and work the same in co-op.
//
// Every machine keeps:
//   - each kind's winch and tow points (RecoverySpec, from Data/Sim/Vehicles/<kind>.json) and the kit's
//     tuning (Data/Sim/Recovery/kit.json), to draw the cable from her fairlead and to aim at her points;
//   - the posts and trees a hook or a strap goes round (AddAnchor, called the same way on every machine
//     by whatever places them: the proving ground, the estate).
// The host also keeps the RecoveryWorld itself, what the players' hands do to it (the Host* calls,
// checked for reach), the jobs (MakeJob), and publishes what the others draw to ADIRecoveryState.
//
// Console (host):
//   DI.Recovery.Job <bogged|edge|hill>   makes the truck you look at (or the nearest) into that job.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Recovery/Recovery.h"
#include "Vehicle/DITruckSubsystem.h"
#include "DIRecoverySubsystem.generated.h"

class ADIKitItem;
class ADIRecoveryPiece;
class ADIRecoveryState;
class ADITruck;
class APawn;
class UDIKitComponent;

// A post or a tree, as every machine has it.
struct FDIAnchor
{
	FName Id;
	bool bTree = false;
	double X = 0, Z = 0; // sim, m
	FVector At = FVector::ZeroVector; // where a hook or strap goes (Unreal's, cm)
	FVector Foot = FVector::ZeroVector;
	int8 WildKind = -1; // a wild anchor's EDIWildKind once placed (TargetName), else -1
};

// What a hook goes on: an anchor (by index), or a truck's tow point (her spec's index).
USTRUCT()
struct FDIHookTarget
{
	GENERATED_BODY()

	UPROPERTY() int32 Anchor = -1;
	UPROPERTY() TObjectPtr<ADITruck> Truck = nullptr;
	UPROPERTY() int32 Point = -1;

	bool IsSet() const { return Anchor >= 0 || (Truck && Point >= 0); }
};

// (19 Dec 2026, the person: "I couldn't get the hand winch to attach to a post of a tree, or a tree stump") Something
// solid in the world a strap, a hand winch or a hook goes round, found where you look: any of the map's solid trees,
// stumps and big rocks (ADIFoliage's sets), or a fence post (ADIBarriers). Every machine reads the same map files, so
// what it is (Source, Index) means the same thing on each; the host checks it and gives it a wild anchor (WildNear,
// HostClaimWild).
UENUM()
enum class EDIWildKind : uint8
{
	Tree,
	Stump,
	Rock,
	Post,
};

USTRUCT()
struct FDIWildSpot
{
	GENERATED_BODY()

	UPROPERTY() EDIWildKind Kind = EDIWildKind::Tree;
	UPROPERTY() int32 Index = -1; // into its set (a foliage set's trees, or the barriers' pieces)
	UPROPERTY() int8 Set = 0;     // which ADIFoliage set (in actor order), for trees, stumps and rocks
	UPROPERTY() double X = 0;     // sim m: its middle
	UPROPERTY() double Z = 0;
	UPROPERTY() double AtY = 0;   // sim m: where the hook or strap goes round it

	bool IsSet() const { return Index >= 0; }
	FVector At() const;           // Unreal's
};

UCLASS()
class UDIRecoverySubsystem : public UTickableWorldSubsystem, public IDITruckStepHooks
{
	GENERATED_BODY()

public:
	static UDIRecoverySubsystem* Get(const UObject* WorldContext);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// ---- both sides ----
	// A kind's winch and tow points (loaded on first asking), or null.
	const DeadIronSim::RecoverySpec* SpecOf(FName Kind);
	// A truck's own: her kind's, or hers with vehicle upgrades on (a heavier winch, a longer line, the
	// kit her mounts carry: UDIVehicleUpgradeSubsystem::RecoveryOf).
	const DeadIronSim::RecoverySpec* SpecFor(const ADITruck* Truck);
	const DeadIronSim::KitTuning& KitTuning() const { return Kit; }
	// A post or tree. Call it in the same order on every machine (the index is what is sent).
	int32 AddAnchor(FName Id, bool bTree, double SimX, double SimZ, double GroundY);
	const TArray<FDIAnchor>& Anchors() const { return AnchorList; }
	// A map's posts and trees file (as Data/Maps/Proving/anchors.json: id, kind post|tree, x, z), in its
	// order. Returns how many were read, or -1 if it did not load.
	int32 AddAnchorsFrom(const FString& Path, TFunctionRef<double(double, double)> GroundY);
	int32 FindAnchor(FName Id) const;
	// Spare trees that others put down and move (a fallen tree across a wreck: Wreck/DIWreckSubsystem): the
	// first SpareAnchors anchors on every machine ("spare<n>"), parked far underground until placed. Each
	// machine places them itself (from what it sees replicated). At: where its hook goes (sim m).
	static constexpr int32 SpareAnchors = 6;
	void PlaceAnchor(int32 I, double SimX, double SimZ, double AtY);
	void ParkAnchor(int32 I) { PlaceAnchor(I, 0.0, 0.0, -10000.0); }
	ADIRecoveryState* State() const { return StateActor.Get(); }
	// Wild anchors: after the spares, WildAnchors more ("wild<n>"), parked until a player puts a strap, a hand winch or
	// a hook round a tree, stump, rock or post that isn't one of the map's own anchors (FDIWildSpot). The host places
	// one there and its place replicates (ADIRecoveryState::Wild). One stays where it was put until it is wanted again
	// with nothing round it.
	static constexpr int32 WildAnchors = 16;
	static int32 FirstWild() { return SpareAnchors; }
	// The solid things within RadiusCm of Around (Unreal's), not already an anchor; appended to Out.
	void WildNear(const FVector& Around, float RadiusCm, TArray<FDIWildSpot>& Out) const;
	// "the tree", "the stump", "the rock", "the post".
	static FString WildName(const FDIWildSpot& S);
	// Host: the anchor for a spot a player asked for (checked against the map: it must be there), placing a free wild
	// anchor on it if it hasn't one; -1 if there's nothing there or none is free.
	int32 HostClaimWild(const FDIWildSpot& S, FString* Why = nullptr);

	// Where a point of a truck's design frame is drawn now (Unreal's, cm): her fairlead, a tow point.
	static FVector DesignPoint(const ADITruck* T, const DeadIronSim::V3& P);
	// (Which: 0 her own winch at her nose, 1 the rear winch upgrade's at her tail. False if she has none.)
	bool Fairlead(const ADITruck* T, FVector& Out, int32 Which = 0);
	bool HookRest(const ADITruck* T, FVector& Out, int32 Which = 0);
	// Her second winch (slot 1) is on her front bumper, not at her tail: the Carrier and the Surveyor (RecoverySpec::SecondAtFront).
	bool SecondAtFront(const ADITruck* T);
	bool TowPoint(const ADITruck* T, int32 Point, FVector& Out);
	// Where her kit is taken from and put back (her tail, at waist height).
	bool KitBox(const ADITruck* T, FVector& Out);
	// Where a target is (Unreal's), false if gone.
	bool TargetAt(const FDIHookTarget& T, FVector& Out);
	FString TargetName(const FDIHookTarget& T);

	// Where something carried is held, from a player (Unreal's, cm).
	static FVector HandOf(const APawn* P);
	// The id a player goes by in the sim ("p<PlayerId>").
	static std::string Who(const APawn* P);

	// ---- host ----
	DeadIronSim::RecoveryWorld* World() { return RWorld.Get(); }
	// Her slot in the recovery world (her rear winch's slot also gives her from TruckAt; this is her own).
	int32 SlotOf(const ADITruck* T) const;
	ADITruck* TruckAt(int32 Slot) const;
	// The slot of one of her winches (Which as Fairlead's), -1 for none; and the slot of the hook a player holds.
	int32 WinchSlot(const ADITruck* T, int32 Which) const;
	int32 HeldSlot(const APawn* P) const;

	// A truck that has just been stood (Spawn) made into a job: set up when her sim is first stepped.
	// Recovered when on her wheels and stopped within Radius (cm) of Goal (Unreal's).
	void MakeJob(ADITruck* T, DeadIronSim::EJob Job, const FVector& Goal, float Radius, const FString& Name);
	// A map's jobs file (as Data/Maps/Proving/jobs.json: "trucks" to stand, "jobs" to stand and make
	// into jobs), each stood on the ground GroundY gives (sim metres, at sim x, z). Returns how many jobs.
	int32 StandJobsFrom(const FString& Path, TFunctionRef<double(double, double)> GroundY);
	// The yaw Unreal's spawn takes (degrees, her nose along +X) for a sim heading (rad, 0 faces -z).
	static float UnrealYaw(double SimYaw);

	// The hands (each checks the player is near enough and returns whether it was done; Why says why not).
	bool HostTakeHook(APawn* P, ADITruck* T, FString* Why = nullptr, int32 Which = 0);
	bool HostAttachHook(APawn* P, const FDIHookTarget& To, FString* Why = nullptr);
	bool HostDropHook(APawn* P);
	// The held hook back on its rest: the player must stand within RestReach of it.
	bool HostHomeHook(APawn* P, FString* Why = nullptr);
	static constexpr float RestReach = 350.f;
	bool HostReeve(APawn* P, int32 Strap, FString* Why = nullptr);
	// The control box (+1 wind in, -1 pay out, 0 let go): from her seat, or beside her fairlead.
	bool HostLever(APawn* P, ADITruck* T, int32 Dir, int32 Which = 0);
	// Whether a player stands where her winch is worked from outside: by her fairlead or her control box.
	bool AtWinchControls(const APawn* P, const ADITruck* T, int32 Which = 0);
	bool HostTakeKit(APawn* P, ADITruck* T, DeadIronSim::EKit Kind, FString* Why = nullptr);
	bool HostStowKit(APawn* P, ADITruck* T, FString* Why = nullptr);
	bool HostRigStrap(APawn* P, int32 Anchor, FString* Why = nullptr);
	bool HostTakeStrap(APawn* P, int32 Piece, FString* Why = nullptr);
	bool HostHookRope(APawn* P, ADITruck* T, int32 Point, FString* Why = nullptr);
	bool HostTakeRopeEnd(APawn* P, int32 Piece, int32 End, FString* Why = nullptr);
	bool HostShovel(APawn* P, const FVector& At, FString* Why = nullptr);
	bool HostLayPlank(APawn* P, const FVector& At, float YawDeg, FString* Why = nullptr);
	// Which truck's hook a player holds (null: none).
	ADITruck* HookHeldBy(const APawn* P) const;

	// ---- the hand winch (Docs/Recovery.md "The hand winch"): every player's own tool, kit item "handWinch" ----
	static const FName HandWinchItem;
	// Slung round a post or tree (the tool in hand): its hook in the hand.
	bool HostSlingWinch(APawn* P, int32 Anchor, FString* Why = nullptr);
	// Its hook, in hand, on a truck's tow point within its wire.
	bool HostHookWinch(APawn* P, ADITruck* T, int32 Point, FString* Why = nullptr);
	// Its hook off the truck, back in its owner's hand (empty hands).
	bool HostUnhookWinch(APawn* P, FString* Why = nullptr);
	// Unslung (its hook in hand) or picked up broken: back in hand as the tool (bInHand), or in the pack (key 1).
	bool HostPackWinch(APawn* P, bool bInHand, FString* Why = nullptr);
	// A swing of a rigged winch's lever by whoever stands at it: Dir 1 draws in, -1 lets out.
	bool HostHaulWinch(APawn* P, int32 Piece, int32 Dir);

	// From ADIRecoveryPiece (host): picked up by a player (false: it may not be), put down at a place.
	bool OnPieceTaken(ADIRecoveryPiece* Piece, APawn* By);
	// Host: a piece in hand that the kit doesn't know (from the shop, a shelf, a saved game) joins it,
	// held by By. Its index (the one it had, if it had one), or -1 if it isn't recovery kit.
	int32 Adopt(ADIRecoveryPiece* Piece, APawn* By);
	void OnPieceLaid(ADIRecoveryPiece* Piece, APawn* By, const FTransform& At);

	// The item row of a kind of kit (Data/Kit/items.json), and back.
	static FName ItemOf(DeadIronSim::EKit Kind);
	static bool KindOfItem(FName Item, DeadIronSim::EKit& Out);
	static FString KitName(DeadIronSim::EKit Kind);

	// For the jobs' HUD and the test.
	struct FJob
	{
		TWeakObjectPtr<ADITruck> Truck;
		DeadIronSim::EJob Job = DeadIronSim::EJob::Bogged;
		FVector Goal = FVector::ZeroVector;
		float Radius = 0.f;
		FString Name;
		bool bSetUp = false, bDone = false;
	};
	const TArray<FJob>& Jobs() const { return JobList; }

	// IDITruckStepHooks (host).
	virtual void BeginTick(double TickDt, DeadIronSim::IDig* Dig) override;
	virtual void BeforeStep(ADITruck* Truck, DeadIronSim::IBoards*& Boards, DeadIronSim::IWinch*& Winch) override;
	virtual void EndTick(double TickDt) override;

private:
	// The ground as the recovery world reads it: whatever the trucks read, round a height.
	class FGround : public DeadIronSim::ITerrain
	{
	public:
		UDITruckSubsystem* Trucks = nullptr;
		mutable double Around = 0;
		virtual double Height(double X, double Z) const override;
		virtual double Softness(double X, double Z) const override;
		virtual int Surface(double X, double Z) const override;
	};
	FGround Ground;
	DeadIronSim::KitTuning Kit;
	bool bKitLoaded = false;
	TMap<FName, TUniquePtr<DeadIronSim::RecoverySpec>> Specs;
	TSet<FName> Missing;
	TArray<FDIAnchor> AnchorList;
	TWeakObjectPtr<ADIRecoveryState> StateActor;

	// Host.
	TUniquePtr<DeadIronSim::RecoveryWorld> RWorld;
	TArray<TWeakObjectPtr<ADITruck>> Slots; // by slot
	TMap<int32, TWeakObjectPtr<ADIRecoveryPiece>> Pieces; // kit index to its actor while in the world
	// Planks stack (the person, 2026-12-03: "they need to be stackable"): one put down on another lies square
	// on it. The order they were laid in (kit index to a count), and how many lie under one.
	TMap<int32, int32> LaidOrder;
	int32 LaidCount = 0;
	int32 PlanksUnder(int32 Index) const;
	TMap<FString, TWeakObjectPtr<APawn>> Players;         // sim id to pawn
	TSet<TWeakObjectPtr<UDIKitComponent>> Bound;          // kits whose BusyLetGo drops the hook
	struct FLever
	{
		TWeakObjectPtr<APawn> By;
		int32 Dir = 0;
	};
	TMap<int32, FLever> Levers; // by slot
	TArray<FJob> JobList;
	TMap<int32, int64> LastSlip; // slot to the tick it last slipped (one thump a slip)
	int64 Ticks = 0;
	bool bHooked = false;
	float GuestWait = 0.f;

	void Sync();
	void SetUpJob(FJob& J);
	void CarryHooks();
	// (V5) Her rear winch's slot given her in Slots, after AddTruck or Retarget made or dropped it.
	void MapRear(ADITruck* T, int32 Slot);
	void Publish();
	void CheckJobs();
	void PieceSettled(int32 Piece);
	bool Near(const APawn* P, const FVector& At, float Cm = 400.f) const;
	UDIKitComponent* KitOf(const APawn* P) const;
	void BindLetGo(APawn* P);
	ADIRecoveryPiece* SpawnPiece(int32 Piece, const FTransform& At);
	void ClearHands(APawn* P);
	int32 StrapOn(int32 Anchor) const;
	// (Wild anchors) Anything round anchor I: a strap, a hand winch, a winch's hook.
	bool AnchorInUse(int32 I) const;
	// The fence posts by 8 m square (Unreal's cm positions), made the first time they're asked for.
	mutable TMap<int64, TArray<FVector>> PostSquares;
	mutable bool bPostsIndexed = false;
	int32 WildNext = 0; // (host) where the search for a free wild anchor starts: the one after the last placed
	void IndexPosts() const;

public:
	// Both sides: put wild anchor I (0 .. WildAnchors - 1) round a spot (the host, and each machine from ADIRecoveryState::Wild).
	void PlaceWild(int32 I, const FDIWildSpot& S);
};
