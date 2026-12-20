// What every machine sees of recovery (one per world, made by the host's UDIRecoverySubsystem and
// replicated to all): each truck's winch (where her hook is, how much cable is out, how hard it pulls),
// the ropes between trucks, the straps round trees, what kit each truck still carries, and the jobs.
// The host writes it 20 times a second.
//
// It draws them all, on every machine, between the trucks as they are drawn this frame:
//   - the winch cable, with Unreal's cable component (a verlet rope: slack it sags, wound in taut it
//     runs straight), from her fairlead to the hook, or by way of the snatch block;
//   - the hook (in a player's hand, lying, or on a post, tree or tow point);
//   - the kinetic rope between two tow hooks (or one and a player's hand);
//   - a rigged strap round its tree and the block on it.
// And plays the winch's whine (Dead Iron's, computed: its pitch the engine's revs) and the thumps.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "DIRecoveryState.generated.h"

class ADITruck;
class APawn;
class UAudioComponent;
class UDIRopeComponent;
class UDIRecoverySound;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UProceduralMeshComponent;

USTRUCT()
struct FDIWinchSnap
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<ADITruck> Truck = nullptr;
	UPROPERTY() uint8 Hook = 0; // DeadIronSim::EHook
	UPROPERTY() FVector_NetQuantize10 HookPos = FVector::ZeroVector; // lying (Unreal's)
	UPROPERTY() TObjectPtr<APawn> Holder = nullptr;
	// On: an anchor, or a truck's tow point (drawn where that truck is drawn).
	UPROPERTY() int16 OnAnchor = -1;
	UPROPERTY() TObjectPtr<ADITruck> OnTruck = nullptr;
	UPROPERTY() int8 OnPoint = -1;
	UPROPERTY() int16 Via = -1; // through the block of this anchor's strap
	UPROPERTY() float Cable = 0.f;   // m out
	UPROPERTY() float Tension = 0.f; // N
	UPROPERTY() float Pull = 1.f;    // her winch's rated pull, N
	UPROPERTY() bool bSlipping = false;
	UPROPERTY() int8 Lever = 0;
	UPROPERTY() float Rpm = 0.f;
	UPROPERTY() bool bRunning = false;
	// (V5) Which of her winches: 0 her own at her nose, 1 the rear winch upgrade's at her tail
	// (Docs/VehicleUpgrades.md "The rear winch"), each with its own cable and hook.
	UPROPERTY() uint8 Which = 0;
};

USTRUCT()
struct FDIRopeSnap
{
	GENERATED_BODY()

	UPROPERTY() int32 Piece = -1;
	UPROPERTY() TObjectPtr<ADITruck> TruckA = nullptr;
	UPROPERTY() int8 PointA = -1;
	UPROPERTY() TObjectPtr<ADITruck> TruckB = nullptr; // null: the other end is in Holder's hand
	UPROPERTY() int8 PointB = -1;
	UPROPERTY() TObjectPtr<APawn> Holder = nullptr;
	UPROPERTY() float Health = 1.f;
};

USTRUCT()
struct FDIStrapSnap
{
	GENERATED_BODY()

	UPROPERTY() int32 Piece = -1;
	UPROPERTY() int16 Anchor = -1;
	UPROPERTY() float Health = 1.f;
	UPROPERTY() float Load = 0.f; // what its block carries, N
};

// A player's hand winch out of their pack (Docs/Recovery.md "The hand winch"): slung round a tree or post with its
// hook in their hand, hooked on a truck's tow point, or lying broken (its shear pin gone).
USTRUCT()
struct FDIPullerSnap
{
	GENERATED_BODY()

	UPROPERTY() int32 Piece = -1;
	UPROPERTY() TObjectPtr<APawn> Owner = nullptr;
	UPROPERTY() uint8 Place = 0; // DeadIronSim::EKitPlace: Held (hook in Owner's hand), Rigged, Laid (broken)
	UPROPERTY() int16 Anchor = -1;
	UPROPERTY() TObjectPtr<ADITruck> OnTruck = nullptr;
	UPROPERTY() int8 OnPoint = -1;
	UPROPERTY() float Cable = 0.f;  // m out
	UPROPERTY() float Load = 0.f;   // N
	UPROPERTY() int32 Strokes = 0;  // lever swings, + in, - out
	UPROPERTY() FVector_NetQuantize10 LaidAt = FVector::ZeroVector; // lying broken (Unreal's)
	UPROPERTY() float LaidYaw = 0.f;
};

// The kit still on a truck, by kind (plank, shovel, strap, rope).
USTRUCT()
struct FDIStowSnap
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<ADITruck> Truck = nullptr;
	UPROPERTY() TArray<uint8> Count;
};

USTRUCT()
struct FDIJobSnap
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<ADITruck> Truck = nullptr;
	UPROPERTY() FString Name;
	UPROPERTY() bool bDone = false;
};

USTRUCT()
struct FDIRecoveryNetEvent
{
	GENERATED_BODY()

	UPROPERTY() uint8 Kind = 0; // DeadIronSim::ERecoveryEvent, or 4 for a winch's clutch slipping
	UPROPERTY() FVector_NetQuantize10 At = FVector::ZeroVector;
	UPROPERTY() float Strength = 1.f;
};

UCLASS(NotPlaceable)
class ADIRecoveryState : public AActor
{
	GENERATED_BODY()

public:
	ADIRecoveryState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UPROPERTY(Replicated) TArray<FDIWinchSnap> Winches;
	UPROPERTY(Replicated) TArray<FDIRopeSnap> Ropes;
	UPROPERTY(Replicated) TArray<FDIStrapSnap> Straps;
	UPROPERTY(Replicated) TArray<FDIStowSnap> Stowed;
	UPROPERTY(Replicated) TArray<FDIJobSnap> Jobs;
	UPROPERTY(Replicated) TArray<FDIPullerSnap> Pullers;
	// Where each wild anchor is (UDIRecoverySubsystem::WildAnchors, by index; unset ones parked): a tree, stump, rock or
	// post a player put something round. Each machine places its own copy of the anchor from it.
	UPROPERTY(ReplicatedUsing = OnRep_Wild) TArray<FDIWildSpot> Wild;
	UFUNCTION() void OnRep_Wild();

	const FDIWinchSnap* WinchOf(const ADITruck* T, int32 Which = 0) const;
	// Where her hook is drawn now (Unreal's), false at home.
	bool HookDrawnAt(const FDIWinchSnap& W, FVector& Out) const;
	// For the hands-off checks: the points her winch line is drawn through (fairlead first, the hook last);
	// false when no line of hers is shown.
	bool WinchLineDrawn(const ADITruck* T, TArray<FVector>& Out) const;
	// The kit a truck still carries of a kind (0 plank, 1 shovel, 2 strap, 3 rope).
	int32 StowedOn(const ADITruck* T, int32 Kind) const;
	// A rigged strap on an anchor (its snap), or null.
	const FDIStrapSnap* StrapOn(int32 Anchor) const;
	// A player's hand winch out of their pack, or null; the one slung round an anchor, or null.
	const FDIPullerSnap* PullerOf(const APawn* Who) const;
	const FDIPullerSnap* PullerOn(int32 Anchor) const;
	// Where a hand winch is drawn now (Unreal's): its body's hook end at the tree, and the wire's end (its hook) and
	// the lever's grip; false when it isn't out.
	bool PullerDrawnAt(const FDIPullerSnap& W, FVector& Body, FVector& Hook) const;

	// Host: thumps and cracks heard by all (sent unreliably, as they happen).
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastEvents(const TArray<FDIRecoveryNetEvent>& Events);

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;

	// One drawing per winch, rope and strap, made as they appear (both sides).
	struct FWinchDraw
	{
		TWeakObjectPtr<ADITruck> Truck;
		uint8 Which = 0; // her front winch or her rear one (FDIWinchSnap::Which)
		UDIRopeComponent* Cable = nullptr; // fairlead to hook (or to the block): a Chaos rope (Physics/DIRope)
		UDIRopeComponent* Second = nullptr; // block to hook
		UProceduralMeshComponent* Hook = nullptr; // a forged hook (Sim/Recovery/HookShape), its eye's top at its origin
		UAudioComponent* Whine = nullptr;
		UDIRecoverySound* Voice = nullptr;
		FVector Shown = FVector::ZeroVector; // the hook, eased toward where it was sent
		bool bHaveShown = false;
		bool bUsed = false;
		bool bTautDrawn = false; // drawn as a taut line (straight, out of Chaos) since its tension passed 500 N, until under 100 N
	};
	TArray<FWinchDraw> WinchDraws;
	struct FRopeDraw
	{
		int32 Piece = -1;
		UDIRopeComponent* Cable = nullptr;
		bool bUsed = false;
	};
	TArray<FRopeDraw> RopeDraws;
	struct FStrapDraw
	{
		int32 Piece = -1;
		UStaticMeshComponent* Band = nullptr;
		UStaticMeshComponent* Block = nullptr;
		bool bUsed = false;
	};
	TArray<FStrapDraw> StrapDraws;
	struct FPullerDraw
	{
		int32 Piece = -1;
		UStaticMeshComponent* Body = nullptr;  // /Game/Tools/SM_handWinchBody (its anchor hook's seat at its origin)
		UStaticMeshComponent* Lever = nullptr; // /Game/Tools/SM_handWinchLever, on its Fwd or Rev socket
		UStaticMeshComponent* Sling = nullptr; // its short sling round the trunk
		UDIRopeComponent* Wire = nullptr;
		UProceduralMeshComponent* Hook = nullptr;
		int32 Strokes = 0;
		float Swing = 0.f;    // the lever's angle now (rad, + toward the wire's end)
		bool bOnRev = false;  // the lever in the reverse socket (letting out)
		bool bTaut = false;
		bool bUsed = false;
	};
	TArray<FPullerDraw> PullerDraws;
	void DrawPullers(float Dt);
	UStaticMeshComponent* NewToolMesh(const TCHAR* Id, const FVector& StandInCm, const FLinearColor& Colour);
	// (Kept alive here: every component above is one of these.)
	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> Made;

	// A Chaos rope of a Data/Physics/ropes.json kind, never longer than MaxCm (Physics/DIRope).
	UDIRopeComponent* NewRope(FName Kind, float MaxCm);
	UStaticMeshComponent* NewShape(const TCHAR* Mesh, const FVector& SizeCm, const FLinearColor& Colour);
	// A winch's hook: the forged hook and its latch as one mesh of two sections.
	UProceduralMeshComponent* NewHook();
	// Where a ring rests in the hook's bight, in its own frame (cm).
	FVector HookSeat = FVector::ZeroVector;
	UMaterialInstanceDynamic* Look(const FLinearColor& Colour);
	static void Lay(UDIRopeComponent* C, const FVector& From, const FVector& To, double LengthCm);
	void DrawWinches(float Dt);
	void DrawRopes();
	void DrawStraps();
};
