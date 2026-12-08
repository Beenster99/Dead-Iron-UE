// The shed's overhead hoist (Docs/Hoist.md): a 10 t electric chain hoist on a motorised trolley, running
// along the runway beam over the truck bay, worked by its radio remote (ADIHoistRemote) from anywhere in
// the shed. The hook takes:
//   an engine or gearbox by its lifting eye, in a truck (unbolted, it lifts out: the workshop's rules, as
//   the engine crane's hook) or lying loose; lowered onto its place in a truck it goes back in;
//   a truck by her front or back bumper (a two-leg bridle: that end comes up), or whole, with the hook
//   over her middle above her roof (a four-leg sling to her frame over both axles). The legs pull on her
//   through the truck sim (UDITruckSubsystem's pulls), so she tips or hangs as her own physics says.
// The rules and numbers are Sim/Hoist (plain C++, SimTest/Hoist).
//
// Where it runs: UDIHoistSubsystem puts one on each runway the level marks (the shed's DIHoistWest and
// DIHoistEast spots, Data/Shed/layout.json). Host-owned and replicated: the trolley, chain and swing as
// one snapshot, what's rigged, what hangs. Its meshes are the shed's own models (Tools/shed/
// make_shed_models.py: hoist_trolley, hoist_hook, hoist_link), imported by Tools/shed/ue_shed.py.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Hoist/Hoist.h"
#include "Vehicle/DITruckSubsystem.h"
#include "DIOverheadHoist.generated.h"

class ADILoosePart;
class ADITruck;
class ADIHoistRemote;
class UDITeardownComponent;
class UInstancedStaticMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class USceneComponent;

USTRUCT()
struct FDIHoistSnap
{
	GENERATED_BODY()
	UPROPERTY() float X = 0.f;        // trolley along the runway (cm from the west stop)
	UPROPERTY() float Z = 0.f;        // the bridge across it (cm from where it was set up, + its right)
	UPROPERTY() float Chain = 100.f;  // chain paid out (cm)
	UPROPERTY() float Swing = 0.f;    // the hook's swing along the runway (rad)
	UPROPERTY() float SwingZ = 0.f;   // and across it, the way the bridge runs (rad)
	UPROPERTY() float Kg = 0.f;       // what the hook carries
	UPROPERTY() uint8 Flags = 0;      // 1 moving, 2 lifting, 4 lowering, 8 overloaded, 16 at a limit
};

// What the hook can do where it is now, worked out the same way on every machine (for the prompts and
// the host's Use).
struct FDIHoistOffer
{
	enum class EWhat : uint8 { Nothing, LetGo, FitPart, LowerPart, TakePart, HookPart, RigTruck, Unrig };
	EWhat What = EWhat::Nothing;
	TWeakObjectPtr<ADITruck> Truck;
	TWeakObjectPtr<UDITeardownComponent> Teardown;
	TWeakObjectPtr<ADILoosePart> Loose;
	FName Part;
	DeadIronHoist::ERig Rig = DeadIronHoist::ERig::None;
	FString Text;   // "Left mouse: hook her front bumper"; or why not
	// Nothing in reach: the nearest thing it could take (within a few metres), and what would bring the
	// hook to it (cm): X the trolley along the runway (+ toward its east end, RailDir), Z the hook up (+) or
	// down (-), Y how far it is too far off the runway's line for the hook to reach where the beam is.
	// Side: how far it is off the hook's line across the beam (+ along BridgeDir): the bridge's run to it.
	bool bMiss = false;
	FString Target;   // "the engine's lifting eye", "her front bumper"
	FVector Miss = FVector::ZeroVector;
	float Side = 0.f;
};

UCLASS()
class ADIOverheadHoist : public AActor, public IDITruckPulls
{
	GENERATED_BODY()

public:
	ADIOverheadHoist();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	// Host: on the runway from West to East (world cm, the beam's underside at the trolley's end stops),
	// its hook's lowest a hand's breadth over FloorZ. A travelling bridge (the shed's) runs BridgeLo to
	// BridgeHi cm across it (along BridgeDir, from where it's set up); 0, 0 for a fixed runway.
	void HostSetup(const FVector& West, const FVector& East, float FloorZ, float BridgeLo = 0.f, float BridgeHi = 0.f);
	// Host: the remote's buttons (-1, 0, +1 each). They hold for a moment: the remote resends while held.
	// (Turn: the shed's bridge along the shed, + along BridgeDir; a truck crane's slew, ADITruckCrane.)
	virtual void HostControl(int8 Travel, int8 Lift, int8 Turn = 0);
	// Host: the remote's Use button: does what Offer() says. Returns what was done (or why not).
	FString HostUse();
	// Host: lets go of whatever is rigged or hung (the hook comes away).
	void HostLetGo();

	// Both sides: what the hook can do now.
	FDIHoistOffer Offer() const;

	// The hook's bowl (world), where loads hang; the runway's direction (world, unit).
	FVector HookWorld() const;
	// Where the hook is drawn (what Offer measures from).
	FVector HookComponentWorld() const;
	USceneComponent* HookPoint() const { return Hook; }
	FVector RailDir() const;
	// The way the bridge runs (world, unit, across the beam), and whether it has one; where it is (cm
	// from where it was set up) and its end stops.
	FVector BridgeDir() const;
	bool HasBridge() const { return BridgeHi > BridgeLo; }
	float BridgeAt() const { return Snap.Z; }
	float BridgeMin() const { return BridgeLo; }
	float BridgeMax() const { return BridgeHi; }
	// The trolley along the runway (cm from the west stop), the runway's length between its stops (cm).
	float TrolleyX() const { return Snap.X; }
	float RailLength() const { return Length; }
	float ChainOut() const { return Snap.Chain; }
	bool Overloaded() const { return (Snap.Flags & 8) != 0; }
	// What's rigged or hung (both sides).
	ADITruck* RiggedTruck() const { return RigTruck; }
	DeadIronHoist::ERig RigKind() const { return DeadIronHoist::ERig(RigKindNum); }
	ADILoosePart* Hung() const { return HungPart; }
	// What the hook carries now (kg; host), and the hoist's rating (kg).
	float LoadKg() const;
	float RatingKg() const { return float(Sp.RatingKg); }
	ADIHoistRemote* Remote() const { return RemoteActor; }

	// IDITruckPulls (host): the rig's legs on her.
	virtual void AddPulls(ADITruck* Truck, DeadIronSim::TruckState& S, std::vector<DeadIronSim::OutsideForce>& Out) override;
	virtual void PrepareStep() override { StepXf = GetActorTransform(); }
	// (Game thread, each tick: where she hangs, for AddPulls on the physics thread.)
	FTransform StepXf;

	// The hoist's models' importer frame (Tools/shed/ue_shed.py imports them as every shed prop), read off
	// the trolley's lopsided shape: the relative transform that lays a model's own x along the runway and
	// its y up. Identity if the models aren't there.
	static FTransform ModelFix(const UStaticMesh* Trolley);
	static UStaticMesh* Model(const TCHAR* Id);

	// (V5) What the remote in hand works and says: the shed's hoist, or a truck's crane (ADITruckCrane).
	virtual bool IsCrane() const { return false; }
	// Which way (world, across the floor) the hook moves for Turn +1; zero for none.
	virtual FVector TurnDir() const { return FVector::ZeroVector; }
	// Whether its hook may rig this truck (a crane never its own; most cranes none at all).
	virtual bool CanRigTruck(const ADITruck* T) const { return true; }
	// Where its remote rests when stowed, if not on a shed cradle (a crane's on her, by its base).
	virtual bool RemoteRest(FTransform& Out) const { return false; }

	// Where the hook takes hold is Sim/Hoist's reach (EyeReach, BumperReach). A part on the hook goes into
	// its place in a truck when its eye comes within this of where its eye would be there (cm).
	static constexpr float FitReach = 50.f;

protected:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Trolley;
	// The shed hoist's bridge: the beam and its two end carriages on the wall rails (none on a crane).
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> BridgeMesh;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Block;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> BlockMesh;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Hook;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UInstancedStaticMeshComponent> Links;

	UPROPERTY(ReplicatedUsing = OnRep_Setup)
	FVector West = FVector::ZeroVector;
	UPROPERTY(ReplicatedUsing = OnRep_Setup)
	FVector East = FVector(100, 0, 0);
	UPROPERTY(ReplicatedUsing = OnRep_Setup)
	float ChainMost = 400.f;
	UPROPERTY(ReplicatedUsing = OnRep_Setup)
	float BridgeLo = 0.f;
	UPROPERTY(ReplicatedUsing = OnRep_Setup)
	float BridgeHi = 0.f;
	UPROPERTY(ReplicatedUsing = OnRep_Snap)
	FDIHoistSnap Snap;
	UPROPERTY(Replicated)
	TObjectPtr<ADITruck> RigTruck;
	UPROPERTY(Replicated)
	uint8 RigKindNum = 0;
	UPROPERTY(Replicated)
	TObjectPtr<ADILoosePart> HungPart;
	UPROPERTY(Replicated)
	TObjectPtr<ADIHoistRemote> RemoteActor;

	UFUNCTION()
	virtual void OnRep_Setup();
	UFUNCTION()
	void OnRep_Snap();

	float Length = 100.f;
	DeadIronHoist::Spec Sp;
	DeadIronHoist::State St;
	DeadIronHoist::Input In;
	double InputAge = 0.0;
	double RigTension = 0.0;   // N, the legs' pull on the hook (host): the most over the last frame's small steps
	double RigTensionNow = 0.0;
	bool bTensionFresh = false;   // a truck step has added to RigTensionNow since the last Tick
	DeadIronHoist::Rig SimRig;
	FTransform Fix = FTransform::Identity;
	bool bBuilt = false;
	// The sounds (every machine but a dedicated server): the motors' hum, and what changed since last frame.
	UPROPERTY(Transient)
	TObjectPtr<class UDIRecoverySound> Hum;
	UPROPERTY(Transient)
	TObjectPtr<class UAudioComponent> HumPlayer;
	uint8 WasFlags = 0;
	// Its recorded layers (Tools/shed/make_shed_sounds.py; null until imported): the lifting motor and chain,
	// the trolley's wheels on the beam.
	UPROPERTY(Transient)
	TObjectPtr<class UAudioComponent> LiftVoice;
	UPROPERTY(Transient)
	TObjectPtr<class UAudioComponent> TravelVoice;
	TWeakObjectPtr<AActor> WasOn;
	uint32 DrawnHash = 0;

	virtual void BuildLook();
	virtual void Place();  // the trolley, block and chain where Snap says
	void DrawLinks();
	FVector LocalToWorld(const DeadIronSim::V3& L) const;   // the hoist's frame (m) to the world (cm)
	void SpawnRemote();
	void Thump(float Hz, float Gain, float Dur, const FVector& At);
	void Sounds();
};
