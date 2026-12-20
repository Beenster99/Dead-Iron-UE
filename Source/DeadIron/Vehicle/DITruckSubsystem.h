// Every truck in the world, stepped together by the host (Dead Iron's Simulation.step): one fixed
// 60 Hz tick of 4 small steps, whatever the frame rate, the trucks in the order they arrived, each
// meeting the others as posts. Clients step nothing: each truck draws the host's states as they
// arrive (ADITruck).
//
// It also keeps each kind's tuning, loaded once from Data/Sim/Vehicles/<kind>.json, and the ground
// the sim reads (FDITraceGround). The Ground thread's dig map is handed over with SetDig (the host's
// only; clients get the map's replica, never press it).
//
// The host steps and draws them first thing in each frame (a tick function at the head of
// TG_PrePhysics, every truck's own tick after it), so everything that follows her that frame (her
// chase camera's arm, the body in her seat, the mud off her wheels, the camera itself) sees her where
// she is drawn: smooth at speed (Docs/Smooth.md). Before 0.7.2 she was moved in the subsystem's own
// tick, after the rest of the world had ticked.
//
// Console (host): DI.SpawnTruck [kind] stands a truck 8 m in front of you.
#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/StreamableManager.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Smooth/Smooth.h"
#include "Sim/Vehicle/Hitch.h"
#include "Sim/Vehicle/Truck.h"
#include "Vehicle/DITraceGround.h"
#include "DITruckSubsystem.generated.h"

class ADITruck;
class FDITruckSimCallback;

// Another area's part of the host's tick (Recovery: the winches, ropes and planks), called by StepAll
// in Dead Iron's order: BeginTick once a tick before any truck moves, BeforeStep before each of a
// truck's small steps (it may hand her step planks to stand on and her winch), EndTick after them all.
class IDITruckStepHooks
{
public:
	virtual ~IDITruckStepHooks() = default;
	virtual void BeginTick(double TickDt, DeadIronSim::IDig* Dig) = 0;
	virtual void BeforeStep(ADITruck* Truck, DeadIronSim::IBoards*& Boards, DeadIronSim::IWinch*& Winch) = 0;
	virtual void EndTick(double TickDt) = 0;
};

// Another area's pulls on a truck from outside (the shed's overhead hoist: Source/DeadIron/Hoist), added
// to her OutsideForce list before each of her small steps, after Recovery's hook has set its own.
// With Chaos bodies (Docs/TruckPhysics.md) AddPulls runs on the PHYSICS thread, inside the solver's
// substeps, while the game thread may be ticking other actors: it must only read what PrepareStep has made
// ready (no component lookups, no map inserts, no rebuilding lists). PrepareStep runs on the game thread
// once a tick, before the physics step.
class IDITruckPulls
{
public:
	virtual ~IDITruckPulls() = default;
	virtual void PrepareStep() {}
	virtual void AddPulls(ADITruck* Truck, DeadIronSim::TruckState& S, std::vector<DeadIronSim::OutsideForce>& Out) = 0;
};

// (V5) Another area's part after every truck has stepped and Recovery's EndTick (the Carrier's deck:
// Source/DeadIron/Haul): AfterTick once a tick, before the trucks keep their states; Apart says two
// trucks are no posts to each other (a carried truck and her lorry).
class IDITruckAfterTick
{
public:
	virtual ~IDITruckAfterTick() = default;
	virtual void AfterTick(double TickDt) = 0;
	virtual bool Apart(const ADITruck* A, const ADITruck* B) const = 0;
};

class UDITruckSubsystem;

// The host's step and draw of every truck, at the head of the frame (see above).
struct FDITruckStepTick : public FTickFunction
{
	UDITruckSubsystem* Owner = nullptr;
	virtual void ExecuteTick(float DeltaTime, ELevelTick TickType, ENamedThreads::Type CurrentThread, const FGraphEventRef& MyCompletionGraphEvent) override;
	virtual FString DiagnosticMessage() override { return TEXT("UDITruckSubsystem: step and draw the trucks"); }
	virtual FName DiagnosticContext(bool bDetailed) override { return FName(TEXT("DITruckStep")); }
};

UCLASS()
class UDITruckSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDITruckSubsystem* Get(const UObject* WorldContext);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// A kind's sim (its tuning loaded on first asking), or nullptr if it is not there or not ported
	// (Every kind of Dead Iron's has her tuning now: the Sixty's came with V5's hauling kits).
	// Clients load it too, to draw her.
	const DeadIronSim::TruckSim* SimOf(FName Kind);
	// A kind taken out of the game (the Thane, 14 Dec 2026): an old save, job or commission naming one
	// stands nothing, quietly.
	static bool IsRetiredKind(FName Kind);
	// A kind's hook and coupling (Sim/Vehicle/Hitch.h), loaded with her sim; null if she isn't loaded.
	const DeadIronSim::HitchSpec* HitchOf(FName Kind);

	// Host: a trailer's coupling by hand (Dead Iron's `hitch` intent): lets her go, or couples her to the
	// nearest tow hook in reach. Whether anything happened.
	bool ToggleHitch(ADITruck* Trailer);
	// (V5) Host: a truck put on the nearest tug's underlift or winch bar in reach of her front, or let down
	// off it (Sim/Vehicle/Hitch.h TowToggle). "" when done, else why not.
	FString ToggleTow(ADITruck* Truck);
	// Every machine: the nearest truck with an underlift or winch bar on her within Cm of Truck's middle.
	ADITruck* TowKitNear(const ADITruck* Truck, float Cm);
	// The truck towing a trailer (host: as the hitches have it), or null.
	ADITruck* TugOf(const ADITruck* Trailer) const;

	void Register(ADITruck* Truck);
	// Every truck in the world, both sides (in the order they arrived; check IsValid).
	const TArray<TObjectPtr<ADITruck>>& AllTrucks() const { return Trucks; }
	void Unregister(ADITruck* Truck);
	// Every truck, in the order they are stepped (both sides; clients have them as they arrive).
	const TArray<TObjectPtr<ADITruck>>& All() const { return Trucks; }

	// Host: one other area's part of the tick (null: none). It must outlive its use (clear it before it goes).
	void SetStepHooks(IDITruckStepHooks* InHooks) { Hooks = InHooks; }
	// Host: more pulls on the trucks (any number; each must be removed before it goes).
	void AddPulls(IDITruckPulls* P) { PullSources.AddUnique(P); }
	void RemovePulls(IDITruckPulls* P) { PullSources.Remove(P); }
	// Host: after-tick parts (any number; each must be removed before it goes).
	void AddAfterTick(IDITruckAfterTick* A) { AfterSources.AddUnique(A); }
	void RemoveAfterTick(IDITruckAfterTick* A) { AfterSources.Remove(A); }

	// The Ground thread's dig map (host): what the wheels press and read. May be null (no ruts).
	void SetDig(DeadIronSim::IDig* InDig) { Dig = InDig; }
	DeadIronSim::IDig* GetDig() const { return Dig; }
	// The world numbers the wheels read (Data/Sim/Vehicles/_world.json: the mud, the dig map): a motorbike's too.
	const DeadIronSim::SimWorld& GetTuning() const { return Tuning; }

	// The ground her wheels read: a level's own (SetTerrain) if it has one, else traces onto the level.
	// SimY is the height (sim's m) of the truck about to read it (the traces start and end round it).
	const DeadIronSim::ITerrain& GroundAround(double SimY)
	{
		Trace.SetAround(SimY);
		return Terrain ? *Terrain : static_cast<const DeadIronSim::ITerrain&>(Trace);
	}
	// A level that knows its ground exactly (the estate's FEstateGround) hands it over on the host at
	// BeginPlay; null goes back to traces. It must outlive its use (clear it before it goes).
	void SetTerrain(const DeadIronSim::ITerrain* InTerrain) { Terrain = InTerrain; }
	const DeadIronSim::ITerrain* GetTerrain() const { return Terrain; }
	FDITraceGround& Traces() { return Trace; }
	// Stands a new truck of a kind at a place (host). Yaw in Unreal's degrees, her nose along +X.
	// (Name: the actor's name, a saved game's truck; NAME_None, Unreal's own. Taken already: Unreal's own.)
	ADITruck* Spawn(FName Kind, const FVector& At, float Yaw, FName Name = NAME_None);
	// Whether a truck of a kind standing there (as Spawn takes it) would be clear of everything solid
	// but the ground under her wheels: a box her length and width, from a hand's breadth over the
	// ground to her roof. Besides (and everything fitted to it) is left out: the truck a trailer is
	// stood behind to couple to, whose tail her drawbar reaches over.
	// Blocker, if given, is told what is in the way (for a log line).
	bool ClearFor(FName Kind, const FVector& At, float Yaw, const AActor* Besides = nullptr, FString* Blocker = nullptr);

	// The fixed tick (Dead Iron CONFIG.tick: 60 Hz, 4 small steps each).
	int32 TickRate() const { return Tuning.TickRate > 0 ? Tuning.TickRate : 60; }
	int32 Substeps() const { return Tuning.Substeps > 0 ? Tuning.Substeps : 4; }
	int64 Ticks() const { return TickCount; }

	// The frame's step and draw (FDITruckStepTick): host only.
	void Frame(float DeltaTime);
	// One Chaos substep of every truck whose body is a Chaos body (Vehicle/DITruckPhysics.h): physics
	// thread, both sides (the host steps them; guests add the host's last forces).
	void PhysicsSubstep(double Dt);
	// (Physics thread, contact modification) Whether two trucks' bodies are kept apart (KeepApart's pairs):
	// their contacts are switched off each substep, whatever the constraint between them has done yet.
	bool AreApart(const AActor* A, const AActor* B) const;
	// Every truck's own tick waits on it (Register adds the prerequisite).
	FTickFunction& StepTickFunction() { return StepTick; }

private:
	// (Docs/Performance.md "Spawns") Every vehicle's meshes and what they draw with, loaded in the background from the
	// start of play and kept: the first truck of a kind stood out mid-play (a job's wreck, an order) loaded hers
	// from disk on the game thread, 0.75-0.96 s for the big trucks and a 2 s frame after it (19 Dec sweep).
	FStreamableManager Streamable;
	TSharedPtr<FStreamableHandle> Preload;
	double PreloadFrom = 0.0;
	FDelegateHandle PreloadWait; // bound to the asset registry's scan end while it is still scanning
	void PreloadVehicles();
	double CoolLogIn = 30.0;   // (Frame: the next "DI COOL" log line)
	void StepAll();
	// Steps one hitch group (a truck, or a truck and her trailer) a small step of Dt: her pulls, then the
	// step itself. bChaos: their bodies are Chaos's (forces handed to them), else the step moves them.
	void StepGroup(TArrayView<ADITruck* const> Group, double Dt, bool bChaos, int32 GroupIndex = INDEX_NONE);
	FDITruckSimCallback* Callback = nullptr;
	// The hitch groups in stepping order, made on the game thread each tick for the physics substeps.
	TArray<TArray<ADITruck*, TInlineAllocator<2>>> StepGroups;
	// Each group's wheel probes' trucks to look through (her own group's and any kept apart from her), and
	// each group's index into Members: made with StepGroups on the game thread, so the physics thread never
	// reads Trucks or MemberTrucks, which the game thread changes (8 Dec: a truck spawned or destroyed by a
	// component ticking during physics).
	TArray<TArray<const AActor*, TInlineAllocator<4>>> StepIgnores;
	TArray<TArray<int32, TInlineAllocator<2>>> StepMembers;
	// A guest's trucks with Chaos bodies, for the physics thread (copied on the game thread each frame).
	TArray<TWeakObjectPtr<ADITruck>> GuestBodies;
	FCriticalSection GuestBodiesLock;
	// Substeps parked and still before a truck is held asleep (Docs/TruckPhysics.md "Resting").
	static constexpr int32 RestAfter = 120;
	// Far from everyone (Docs/TruckPhysics.md "Far away"): a group with no player within FarM is held asleep
	// and her sim paused until someone comes within NearM. Each group's flag, made with StepGroups.
	static constexpr double FarM = 300.0, NearM = 250.0;
	TArray<bool> StepFar;
	void MarkFar();
	// Pairs of trucks whose Chaos bodies must not collide (a truck and her trailer or tug, a carried truck
	// and her lorry): each held by a constraint of free motion with collision off between them.
	void KeepApart();
	mutable FCriticalSection ApartLock;
	TSet<TPair<const AActor*, const AActor*>> ApartPairs;
	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<class UPhysicsConstraintComponent>> ApartJoints;
	FDITruckStepTick StepTick;

	// The hitches' view of every truck, in the stepping order (rebuilt each tick).
	void HitchMembers();

	struct FKind
	{
		DeadIronSim::VehicleSpec Spec;
		DeadIronSim::HitchSpec Hitch;
		TUniquePtr<DeadIronSim::TruckSim> Sim;
	};
	TMap<FName, TUniquePtr<FKind>> Kinds;
	TSet<FName> Missing;
	DeadIronSim::SimWorld Tuning;
	bool bWorldLoaded = false;
	// Dead Iron UE's water model for every kind (Data/Sim/Vehicles/_water.json, Sim/Vehicle/Wading.h).
	DeadIronSim::WaterTuning WaterTune;
	bool bWaterLoaded = false;
	bool bSaidWater = false;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ADITruck>> Trucks;

	FDITraceGround Trace;
	const DeadIronSim::ITerrain* Terrain = nullptr;
	DeadIronSim::IDig* Dig = nullptr;
	IDITruckStepHooks* Hooks = nullptr;
	TArray<IDITruckPulls*> PullSources;
	TArray<IDITruckAfterTick*> AfterSources;
	DeadIronSmooth::TickClock Clock;
	int64 TickCount = 0;
	std::vector<DeadIronSim::Obstacle> Others;
	std::vector<DeadIronSim::HitchMember> Members;
	TArray<ADITruck*> MemberTrucks;
};
