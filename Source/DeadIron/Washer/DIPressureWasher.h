// The wash bay's pressure washer (Docs/Washer.md; the person, 2026-12-01: "make the power washer look like one ...
// It needs to be plugged in with a 3 pin for power. It should use the power spray method that was originally in
// Dead Iron as a pointed spray nozzle which emits water at high speed and creates a mist cloud, you can see the
// mud coming off. When the vehicle is at 80% clean it auto finishes").
//
// The machine is the "wash_bay" upgrade's prop (Prop:pressure_washer, Tools/washer/blender_pressure_washer.py),
// pushed about as any shed equipment (Gear/). This actor goes with it: the host spawns one for each machine
// (Washer/UDIWashSubsystem) and it follows the machine on every machine. It adds what makes it work:
//
//   - its UK 3-pin plug and mains lead, as the work lights' and the welder's (Lights/DIWorkPower: a wall socket,
//     or a generator's outlet; out of reach, the plug pulls out). Plugged in it draws IdleW; with the trigger
//     held RunW (Data/Washer/washer.json);
//   - its trigger gun and lance on the high-pressure hose (HoseCm): in its holster on the machine's side, or in
//     someone's hand. Walked further than the hose, the gun is pulled from the hand and goes back in its holster;
//   - the jet: with power and the trigger held, a fast narrow water jet from the pointed nozzle (Sim/Jet Jet
//     EJet::Water's numbers; drawn by NS_DIMudFling, Mud/UDIMudSubsystem::JetWater: its drops clear her coat
//     where they strike, and bounce off in a fine spray), the mud thrown off in flecks and globs (Mud/), and the motor, jet and splash heard as layers of their own.
//
// Points on the machine are in its prop's frame (metres, x right, y up, z front: the .glb's), laid on its mesh as
// Unreal's glTF importer lays them: (x, z, y) in cm.
//
// The host owns it; its power, plug, who holds the gun, whether it's spraying, the truck it's washing and how
// clean she is replicate. Each machine draws the jet and scrubs her coat itself from the gun's aim.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIPressureWasher.generated.h"

class ADITruck;
class APawn;
class UAudioComponent;
class UDIRopeComponent;
class UMaterialInstanceDynamic;
class UNiagaraComponent;
class USceneComponent;
class UStaticMeshComponent;

// Where the jet meets something, as one machine sees it.
struct FDIWasherHit
{
	bool bHit = false;
	FVector At = FVector::ZeroVector, Normal = FVector::UpVector;
	TWeakObjectPtr<ADITruck> Truck;   // a truck's panel (null: a wall, the floor)
	TWeakObjectPtr<AActor> Other;     // what else it met first (for the tests' word on a miss)
	float Dist = 0.f;
	FName Part;                       // her part it met (for the tests' word)
};

UCLASS(NotPlaceable)
class ADIPressureWasher : public AActor
{
	GENERATED_BODY()

public:
	ADIPressureWasher();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	// Host: a washer for this machine.
	static ADIPressureWasher* SpawnFor(AActor* Machine);
	AActor* MachineOf() const { return Machine; }
	// The machine is shown (the upgrade owned): it can be plugged in and used.
	bool IsInUse() const;
	FString Label() const { return TEXT("pressure washer"); }

	// ---- the machine's own frame ----
	// A point in its prop's frame (m: x right, y up, z front) in the world.
	FVector OnMachine(const FVector& PropM) const;
	FVector MachineUp() const;
	FVector MachineFront() const;
	// The floor it stands on (cm).
	double FloorZ() const;

	// ---- power (Lights/DIWorkPower) ----
	bool HasPower() const { return bPowered; }
	AActor* FedBy() const { return Feed; }
	uint8 PlugAt() const { return PlugState; }   // DeadIronLights::EPlugAt
	APawn* PlugHolder() const { return PlugHand; }
	int32 PlugSocket() const { return PlugWall; }
	AActor* PlugGenerator() const { return PlugGen; }
	int32 PlugOutlet() const { return PlugHole; }
	void PlugPlace(FVector& At, FRotator& Rot) const;
	FVector LeadOut() const;
	// What it draws now (W): idle (a total-stop machine: its motor stops with the trigger let go), or running.
	double DrawW() const;
	void HostFeed(AActor* Gen, bool bNewPowered);
	void HostTakePlug(APawn* Who);
	void HostPlugWall(int32 Socket, int32 Outlet);
	void HostPlugGenerator(AActor* Gen, int32 Outlet);
	void HostCoil();

	// ---- the gun and lance ----
	APawn* GunHolder() const { return GunHand; }
	// The gun's frame now (in a hand, or in its holster): its grip at the origin, the lance along its Y.
	FTransform GunFrame() const;
	// The nozzle's tip, and which way the jet leaves it.
	FVector Nozzle() const;
	FVector JetDir() const;
	// Where the gun sits in its holster (its middle, for the look to find).
	FVector Holster() const;
	void HostTakeGun(APawn* Who);
	void HostHolster();

	// ---- the jet ----
	bool IsSpraying() const { return bSpraying; }
	// Its water drawn now: the authored NS_DIWasher (/Game/Authored/Niagara/Workshop, Docs/WorkshopFx.md) running.
	bool JetDrawn() const;
	// The jet's numbers as NS_DIWasher is fed them (User.Speed, Rate, Cone, Fan, Reach): one place, so the
	// effects check feeds it as the game does.
	struct FJetLook
	{
		double SpeedCm = 0, Rate = 0, Cone = 0, Fan = 0, ReachCm = 0;
	};
	static FJetLook JetLook();
	// The water's colour where it bounces off: clear, browned by how thick the mud is there (0..1).
	static FLinearColor WaterColour(double Mud);
	// The wash test's cost breakdown (-DIWashTest): parts of the jet switched off, every machine. Bits: 1 the
	// washer's Niagara water, 2 the scrubbing drops (NS_DIMudFling's: UDIMudSubsystem::JetWater), 4 her coat read
	// back while the jet is on her.
	static uint8 ProfileOff;
	// Host: the trigger held a moment more (each word from the hands keeps it running SprayHold).
	void HostSpray();
	// Where the jet from Nozzle along Dir meets something within its reach (this machine's view).
	// Where the holder's look meets (the middle of their screen): where the jet is aimed, and what it washes
	// (0.8.0: worked out from the nozzle, low at the hip, the jet washed below the look: her wheels).
	FDIWasherHit AimHit() const;
	FDIWasherHit JetHit(const FVector& From, const FVector& Dir) const;
	// The truck being washed and how clean she is (0..100), as the host has it.
	ADITruck* Washing() const { return Target; }
	int32 CleanPct() const { return Clean; }
	void HostWashing(ADITruck* Truck, double Share);
	// Host: she's clean (80% and the rest came off): every machine clears her coat and says so.
	void HostFinished(ADITruck* Truck);

	UStaticMeshComponent* PlugMesh() const { return Plug; }
	UStaticMeshComponent* GunMesh() const { return Gun; }
	UDIRopeComponent* LeadCable() const { return Lead; }
	UDIRopeComponent* HoseCable() const { return Hose; }

	// What the kit is told has the hands busy: its plug, or its gun.
	static const FName PlugBusyName;
	static const FName GunBusyName;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Plug;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDIRopeComponent> Lead;
	// The gun's frame (grip at its origin, lance along Y, up Z); the gun's mesh on it.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> GunPivot;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Gun;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDIRopeComponent> Hose;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GunLook;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MotorVoice;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> JetVoice;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> SplashVoice;
	// The jet's water: the fan, its spray, the bounce and splash off what it meets, the mist (NS_DIWasher).
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> JetFx;
	// (Every machine that draws) the trigger eased, how long the jet's been off (it lingers while its mist hangs),
	// the mud where it meets (looked up a few times a second) and the floor under it.
	float Firing = 0.f;
	double FxQuiet = 0.0, MudAge = 1.0, MudThere = 0.0, JetFloorZ = 0.0;
	FVector LastAim = FVector::ZeroVector, LastNormal = FVector::UpVector;
	bool bLastHit = false, bFxTried = false;

	UPROPERTY(ReplicatedUsing = OnRep_Machine)
	TObjectPtr<AActor> Machine;
	UPROPERTY(Replicated)
	bool bPowered = false;
	UPROPERTY(Replicated)
	TObjectPtr<AActor> Feed;
	UPROPERTY(Replicated)
	uint8 PlugState = 0;
	UPROPERTY(Replicated)
	TObjectPtr<APawn> PlugHand;
	UPROPERTY(Replicated)
	int32 PlugWall = -1;
	UPROPERTY(Replicated)
	TObjectPtr<AActor> PlugGen;
	UPROPERTY(Replicated)
	int32 PlugHole = 0;
	UPROPERTY(Replicated)
	TObjectPtr<APawn> GunHand;
	UPROPERTY(Replicated)
	bool bSpraying = false;
	UPROPERTY(Replicated)
	TObjectPtr<ADITruck> Target;
	UPROPERTY(Replicated)
	uint8 Clean = 0;
	// Each truck finished: its count and the truck (every machine clears her coat when it changes).
	UPROPERTY(ReplicatedUsing = OnRep_Finished)
	uint8 Finished = 0;
	UPROPERTY(Replicated)
	TObjectPtr<ADITruck> FinishedTruck;
	uint8 FinishedSeen = 0;
	// (Host) how much longer the jet runs without another word from the hands.
	float SprayFor = 0.f;
	// (Every machine) whether it was spraying last frame (for the start and stop sounds), the flecks owed.
	bool bWasSpraying = false;
	// The machine's mesh, and whether its frame looked right.
	TWeakObjectPtr<UStaticMeshComponent> MachineMeshCache;

	UFUNCTION()
	void OnRep_Machine();
	UFUNCTION()
	void OnRep_Finished();
	UStaticMeshComponent* MachineMesh() const;
	// Kept with the machine: its place, and shown while it is (every machine, every frame).
	void Follow();
	// The plug and gun placed, their lead and hose drawn (every machine, every frame).
	void ApplyLeads();
	// The jet drawn, her coat scrubbed where it hits, the mud thrown off, and its sounds (every machine that draws).
	void Spraying(float Dt);
	void Sounds(bool bJet, const FDIWasherHit& Hit);
	// The jet's water drawn from the nozzle to where it meets (every machine that draws).
	void DrawJet(bool bJet, const FVector& From, const FDIWasherHit& Hit, float Dt);
};
