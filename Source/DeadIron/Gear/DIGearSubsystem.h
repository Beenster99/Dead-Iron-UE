// The shed's equipment that players carry or push about (Docs/Gear.md; the person, 2026-11-29: "when I
// press E on these items they rotate but do not move with me. This should be hold left mouse").
//
// Which props are equipment is Data/Gear/gear.json (by the shed prop's name: its actor is tagged
// Prop:<prop> by Tools/shed/ue_shed.py; or any level actor tagged DIGearKind_<kind>). Every
// machine finds them when the level starts and makes them movable; a prop that is hidden (an upgrade or a
// shop item the team doesn't own) can't be moved. The host keeps what has been moved in ADIGearState
// (replicated), and every machine puts the props where it says: a carried thing in front of whoever has
// it, low down; a pushed one where the host rolled it; the rest where they were put down. Saved with the
// game (section "gear").
//
// The keys are Gear/DICarryHands' (on every character): left mouse picks up or pushes, left mouse or G
// puts down at the square, the wheel moves it nearer or further.
#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIGearSubsystem.generated.h"

class ADIGearState;
class UStaticMeshComponent;
class APawn;
struct FDIGearSpot;

namespace DeadIronGear
{
struct Kind;
struct Table;
}

UCLASS()
class UDIGearSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIGearSubsystem* Get(const UObject* WorldContext);
	static const DeadIronGear::Table& Kinds();

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// What kind of equipment an actor is (null: it isn't, or it's hidden now).
	const DeadIronGear::Kind* KindOf(const AActor* A) const;
	FString Label(const AActor* A) const;
	bool IsPushed(const AActor* A) const;
	// The equipment a player carries or pushes (null: none).
	AActor* HeldBy(const APawn* Who, bool* bPush = nullptr) const;
	APawn* HolderOf(const AActor* A) const;
	// Every piece found (the tests).
	TArray<AActor*> All() const;
	// Its bounds in its own frame, unscaled (as found).
	FBox BoxOf(const AActor* A) const;
	float KeepYawOf(const AActor* A) const;

	// Host.
	// Take hold: picked up (carry) or taken by the handle (push). False and why if not.
	bool HostTake(APawn* Who, AActor* A, FString& Why);
	// Put what Who carries down with its actor at Loc, turned Yaw. False and why if not (it stays held).
	// On a truck's load space (her floor, her roof: Gear/DILoadSpace, found from where its foot is) it rides
	// with her; a pushed thing can be lifted onto one too (the person, 2026-12-01: everything portable goes in
	// the back of the Scout), but is let go of anywhere else.
	bool HostPutDown(APawn* Who, const FVector& Loc, float Yaw, FString& Why);
	// The truck a piece rides on (put on her floor or roof; null: none, or it rides on someone lying down).
	AActor* TruckOf(const AActor* A) const;
	// Let go: a pushed thing stays where it is; a carried thing is set down on the floor under it.
	void HostLetGo(APawn* Who);
	void HostPushReach(APawn* Who, int32 Notches);
	// Riding on someone (Lie/DICreeper: a creeper under whoever lies on it): it goes with them, at Rel in
	// their feet's frame (their capsule's bottom, turned their way), only looked at, never bumped into; no one
	// can take it meanwhile. Unride leaves it lying where it is.
	bool HostRide(AActor* A, APawn* Rider, const FTransform& Rel);
	void HostUnride(AActor* A);
	// Who rides it now (null: nobody; a truck it rides on is not a rider).
	APawn* RiderOf(const AActor* A) const;
	// A pawn's feet frame (what a thing riding on them is placed in).
	static FTransform FeetFrame(const AActor* Who);

	// ---- axle stands (the person, 2026-11-30: under a jacked up or hoisted truck, to set her down on;
	// adjustable heights). Docs/Gear.md "Axle stands". ----
	bool IsStand(const AActor* A) const;
	// How far its pin is wound up (cm).
	float RaiseOf(const AActor* A) const;
	// Its height (cm) from its foot to its head at its lowest, as the model is made.
	float StandLowest(const AActor* A) const;
	// The stands lying on the floor (not held, not riding on a truck): each one's actor and its head's
	// middle (its pin's top) in the world.
	struct FStandAt
	{
		AActor* Actor = nullptr;
		FVector Head = FVector::ZeroVector;
	};
	TArray<FStandAt> StandsDown() const;
	// Host: wind its pin up (+) or down (-) a number of notches. False and why if not (she rests on it).
	bool HostRaise(APawn* Who, AActor* A, int32 Notches, FString& Why);

	// What the kit is told has the hands busy.
	static const FName BusyName;

private:
	friend class ADIGearTest;
	struct FPiece
	{
		TWeakObjectPtr<AActor> Actor;
		const DeadIronGear::Kind* Kind = nullptr;
		FBox Box;
		FVector Scale = FVector::OneVector;
		uint8 Look = 0;   // 0 lying, 1 carried, 2 pushed, 3 riding on a truck: its collision set for that (every machine)
		// (Riding: each part's collision as it was, put back when it comes off her.)
		TMap<FName, FCollisionResponseContainer> Responses;   // (by the part's name)
		float StuckFor = 0.f;
		FString Caught;   // what its last push sweep met (for the let-go line)
		// As a Chaos body (Docs/Physics.md; quality plan Q5, 2026-12-08): lying on the floor on the host it
		// simulates, of its kind's weight and material, so it can be knocked over, rolled and stacked against;
		// the others are put where the host's physics has it, eased there. Carried, pushed, on a shelf, riding
		// on a truck or a stand with a truck on it: held still as before.
		bool bBody = false;      // made a body (mass, material) once
		bool bSim = false;       // simulating now (host)
		bool bCanSim = false;    // its mesh has simple collision to simulate with
		float LoadedCheck = 0.f; // (a stand: when it was last looked at for a truck resting on it)
		bool bLoaded = false;
		FTransform Home;         // where the level stood it (moved from there, it gets a spot)
		float SentAgo = 0.f;
		float OffAgo = 0.f;      // (host: loose on a truck, how long its foot has been off her spaces)     // (host: since its pose was last written to the state)
		// (Host, simulating: its spot as it last wrote it or was put there. A spot that differs was set from
		// outside, a save loaded or a test: the body is put there.)
		FTransform SimSpot;
		bool bSimSpot = false;
		// An axle stand's pin (its ratchet bar and cradle: Tools/fittings standPin), drawn wound up out of it (every
		// machine).
		TWeakObjectPtr<UStaticMeshComponent> Pin;
	};
	TMap<FName, FPiece> Pieces;
	TWeakObjectPtr<ADIGearState> State;
	TArray<TWeakObjectPtr<AActor>> Arrived;
	FDelegateHandle SpawnedHandle;
	bool bFound = false;
	FString PendingLoad;

	void FindPieces(UWorld& World);
	void Add(AActor* A, const DeadIronGear::Kind* K);
	ADIGearState* StateNow();
	const FPiece* PieceOf(const AActor* A) const;
	// Every machine: puts each piece where the state says.
	void Apply(float Dt);
	void HostPush(FPiece& P, FDIGearSpot& S, float Dt);
	void ShowHeld(FPiece& P, bool bHeld, bool bPush, bool bRiding = false);
	// The truck whose load floor is under a foot (null: none).
	AActor* TruckUnder(const AActor* A, const AActor* Who, const FVector& Foot) const;
	float FloorUnder(const AActor* A, const FVector& At, float From) const;
	FString SaveText() const;
	void ShowPin(FPiece& P, float Raise);
	// ---- Chaos (Docs/Physics.md) ----
	// Host: should it simulate now, lying where it is (S: its spot, null if never moved).
	bool WantsSim(FPiece& P, const FDIGearSpot* S, float Dt);
	void SetSim(FPiece& P, bool bOn);
	// Host: its pose as Chaos has it written to its spot when it has moved (a few times a second at most).
	void HostSendPose(FName Id, FPiece& P, float Dt);
	// Host: on a Chaos truck's bed or roof, loose (Docs/Cargo.md "Loose on her"): a Chaos body that slides and
	// can fall off; its pose sent in her frame (the others put it there on their truck). False if it isn't.
	bool HostRideLoose(FName Id, FPiece& P, const FDIGearSpot& S, class ADITruck* T, float Dt);
	bool OnShelf(const AActor* A) const;
	// Host: an axle stand put down at Loc, turned Yaw: wound up to just under the jacking point of a truck
	// it stands under (Raise), or why it can't go there. False: nothing to say (not under a truck's point).
	bool HostStandUnder(const FPiece& P, const FVector& Loc, float Yaw, float& Raise, FString& Why) const;
	void HostLoad(const FString& Text);
};
