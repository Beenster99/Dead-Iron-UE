// The lifting bag in the world (Docs/Recovery.md "The lifting bag"; the person, 16 Dec 2026: "I do like the idea of the
// inflatable bag which can help to right the vehicle. Plugged into the exhaust if the vehicle can run or into the foot
// pump if not. This would mean we would need to remove the backspace to automatically right a tipped vehicle").
//
// Every player carries one (Data/Kit/items.json liftBag, a tool: free). With it in hand, looking at a truck lying on its
// side or roof, a left click lays it along the truck where it stands it up best (DeadIronSim::BagSpot). Its hose then
// goes on a truck's exhaust within its 6 m (left click on the hose's end; that engine running fills it), or the foot
// pump treads it up (the pump in hand, left click held on the bag). The truck's own exhaust is the usual one; a truck
// that won't run can be lifted by another parked beside it, or by the pump (strong enough for trucks under about
// 9.6 t). Hose off, the bag lets down; let down, a left click on it rolls it up into its owner's pack.
//
// ADILiftBag: one per laid bag, made by the host, replicated (where it lies, how high it is, what feeds it); every machine
// draws it (the tube squashed to its height, its hose as a Chaos hose) and plays its sounds. UDILiftBagSubsystem (host):
// fills and lets each bag down once a tick (DeadIronSim::StepBag), and pushes on the trucks over them in their small steps
// (IDITruckPulls, BagPush). Its hands are Recovery/DILiftBagHands.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Recovery/LiftBag.h"
#include "Vehicle/DITruckSubsystem.h"
#include "DILiftBag.generated.h"

class ADITruck;
class APawn;
class UAudioComponent;
class UDIRopeComponent;
class UStaticMeshComponent;

UCLASS()
class ADILiftBag : public AActor
{
	GENERATED_BODY()

public:
	ADILiftBag();
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Whose bag it is (it goes back in their pack).
	UPROPERTY(Replicated) TObjectPtr<APawn> BagOwner;
	// Where it lies: its middle on the ground (Unreal's, cm), its length's heading (Unreal yaw, degrees).
	UPROPERTY(Replicated) FVector_NetQuantize10 Middle;
	UPROPERTY(Replicated) float Yaw = 0.f;
	// Its height now (cm), what it pushes with (N) and its pressure over the air (Pa).
	UPROPERTY(Replicated) float LiftCm = 3.f;
	UPROPERTY(Replicated) float LoadN = 0.f;
	UPROPERTY(Replicated) float Pressure = 0.f;
	// What fills it (DeadIronSim::EBagFeed): the exhaust of HoseOn, or the foot pump of Pumper.
	UPROPERTY(Replicated) uint8 Feed = 0;
	UPROPERTY(Replicated) TObjectPtr<ADITruck> HoseOn;
	UPROPERTY(Replicated) TObjectPtr<APawn> Pumper;
	// Rising with gas going in this tick (the fill sounds), and letting down (its valve's rush).
	UPROPERTY(Replicated) bool bFilling = false;

	// Both sides: its hose's end at the bag (its mouth, on the ground at one end), the middle of its top now, how far along
	// it reaches from its middle (cm) and which way along it lies.
	FVector Mouth() const;
	FVector Top() const;
	float HalfLengthCm() const;
	FVector Along() const;
	// Where its hose's far end is now: on the exhaust it is on, at the pumper's foot, or lying on the ground.
	FVector HoseEnd() const;
	// The tool's name in Data/Kit/items.json.
	static const FName Item;

	// One of its sounds, everywhere (laid, hose on or off, rolled up).
	UFUNCTION(NetMulticast, Unreliable) void MulticastSound(const FString& Name, FVector_NetQuantize At);

private:
	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Tube;
	UPROPERTY() TObjectPtr<UDIRopeComponent> Hose;
	UPROPERTY() TObjectPtr<UAudioComponent> FillVoice;
	UPROPERTY() TObjectPtr<UAudioComponent> VentVoice;
	bool bStandIn = false;
	float ShownLift = -1.f;
	float CreakFor = 0.f;
	float LastLift = 0.f;
	void Draw(float Dt);
	void Sounds(float Dt);
	UAudioComponent* Loop(const TCHAR* Name, const TCHAR* Sound);
};

UCLASS()
class UDILiftBagSubsystem : public UTickableWorldSubsystem, public IDITruckPulls
{
	GENERATED_BODY()

public:
	static UDILiftBagSubsystem* Get(const UObject* WorldContext);
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	const DeadIronSim::LiftBagTuning& Tuning() const { return T; }
	// The bag a player has laid (null: it is in their pack).
	ADILiftBag* BagOf(const APawn* P) const;
	const TArray<TObjectPtr<ADILiftBag>>& Bags() const { return Laid; }
	// The truck whose exhaust is nearest a bag's mouth within its hose's reach (null: none).
	ADITruck* ExhaustNear(const ADILiftBag* B, FVector* At = nullptr) const;
	// A truck's exhaust's outlet (Unreal's), false if it has none known.
	static bool ExhaustOf(const ADITruck* T, FVector& Out);

	// ---- host: the hands (each checks the player is near and has what it takes; Why says why not) ----
	bool HostLay(APawn* P, ADITruck* Truck, FString* Why = nullptr);
	bool HostHoseOn(APawn* P, ADILiftBag* B, FString* Why = nullptr);
	bool HostHoseOff(APawn* P, ADILiftBag* B, FString* Why = nullptr);
	// The foot pump trodden on its hose for Seconds (the hands send it every tenth of a second while it is held).
	bool HostPump(APawn* P, ADILiftBag* B, float Seconds, FString* Why = nullptr);
	bool HostRollUp(APawn* P, ADILiftBag* B, FString* Why = nullptr);
	// (Tests) A bag laid at a place of the test's choosing, and its sim (host).
	ADILiftBag* HostLayAt(APawn* P, const DeadIronSim::LiftBag& Sim);
	const DeadIronSim::LiftBag* SimOf(const ADILiftBag* B) const;

	// IDITruckPulls (host; AddPulls on the physics thread with Chaos bodies).
	virtual void PrepareStep() override;
	virtual void AddPulls(ADITruck* Truck, DeadIronSim::TruckState& S, std::vector<DeadIronSim::OutsideForce>& Out) override;

private:
	DeadIronSim::LiftBagTuning T;
	UPROPERTY() TArray<TObjectPtr<ADILiftBag>> Laid;
	struct FHostBag
	{
		DeadIronSim::LiftBag Sim;
		double PumpLeft = 0;   // s of treading still to go in
	};
	TMap<TObjectPtr<ADILiftBag>, FHostBag> Host;
	// Each truck's box for the bag (her whole shape's bounds in her design frame), made once.
	TMap<TWeakObjectPtr<ADITruck>, DeadIronSim::BagBody> Boxes;
	const DeadIronSim::BagBody* BoxOf(ADITruck* Truck);
	// What the physics thread reads (PrepareStep).
	TArray<DeadIronSim::LiftBag> PhysBags;
	TMap<const ADITruck*, DeadIronSim::BagBody> PhysBoxes;
	bool bHooked = false;
	bool Near(const APawn* P, const FVector& At, float Cm) const;
	void Publish(ADILiftBag* B, const FHostBag& H);
	void Remove(ADILiftBag* B);
};
