// Parts off trucks carried on a load floor (Docs/Cargo.md): on every ADITruck whose kind has a
// `loadFloor` (the Ranger's bed, the Carrier's and the Drover's decks, behind the cars' seats, the
// Colossus's bed, the box trailer's floor), added by UDICargoSubsystem on every machine.
//
// A workshop loose part (a wheel, a door, a starter...) carried to her and put in with J lies where it
// fits (Sim/Cargo: the nearest place to where you stand, slid to the front, turned a quarter if it must,
// stacked or nested once her floor is full), fitted to her so it rides with her. Picked up again as any
// loose part is (left mouse, the workshop's hands). Its weight is on her where it lies (the sim's
// TruckState.Cargo and CargoAt; the box trailer's kit is added by UDITrailerComponent).
//
// The host owns it: which parts are on her and where (replicated), and their weight.
//
// Loose on her (the person, 2026-12-08: cargo is fully physical, it slides and can fall off unless strapped):
// on a truck that is a Chaos body (every truck since Q5), a part put in is a Chaos body lying on her bed. It
// slides when she brakes hard, corners or climbs, and goes over her side or tail if nothing holds it. Its
// weight is on her through the contact, so it is not added to the sim's Cargo as well. Slid off her (its foot
// off her floor for half a second) it is no longer on her: it lies wherever it fell.
//
// Ratchet straps (a hand tool every player carries, endless: Data/Kit/items.json "ratchetStrap"; the person,
// 16 Dec 2026, "infinite ratchet straps without the need to buy them"): anything loose on her bed or roof (a
// part, a thing of the kit, the shed's equipment) is strapped down with the strap in hand and a left click
// on it, and unstrapped with empty hands and a left click. Strapping uses nothing up. A strap is a
// Chaos joint between the load and her body: a couple of centimetres and a few degrees of give, and it snaps
// past the strap's breaking load (Data/Physics/ropes.json "ratchetStrap"), as in a roll. Drawn over the load
// as webbing with its buckle (Cargo/DIStrapLook). The straps are replicated: every machine joins and draws them.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Sim/Cargo/Cargo.h"
#include "Sim/Vehicle/VecMath.h"
#include "DICargoComponent.generated.h"

class ADILoosePart;
class ADITruck;
class APawn;
class UDIStrapLook;
class UPhysicsConstraintComponent;
class UPrimitiveComponent;

// A ratchet strap over a load on her (replicated).
USTRUCT()
struct FDICargoStrap
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<AActor> Thing;
};

// A kind's load floor as its JSON says, and the rooms on it nothing is stacked on (her tool chest).
struct FDICargoFloor
{
	DeadIronCargo::Floor F;
	std::vector<DeadIronCargo::Room> Fixed;
};

UCLASS(ClassGroup = (DeadIron))
class UDICargoComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDICargoComponent();

	static UDICargoComponent* Of(const AActor* Truck);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	ADITruck* Truck() const;
	const FDICargoFloor* Floor() const;

	// ---- every machine ----
	const TArray<TObjectPtr<ADILoosePart>>& Parts() const { return Loaded; }
	float PartsKg() const;
	// Whether parts can go in now (the box trailer: a rear door open; a bed or deck: always).
	bool Open() const;
	// The nearest place to load her from (world, cm), for someone standing at From: on her floor's
	// outline (a bed, a deck), or her open doors (the trailer). Dist: how far From is from it (cm, flat).
	FVector LoadPoint(const FVector& From, double& Dist) const;
	// What she is called in the prompt ("her bed", "her deck", "the trailer").
	FString FloorWord() const;
	static constexpr float Reach = 170.f;     // how near her floor you stand for J (cm)
	static constexpr float HostNear = 450.f;  // how near the host wants you

	// ---- host ----
	// The part someone carries, laid on her floor where it fits, nearest where they stand (or Near: where the
	// orange square was put on her floor, Gear/DILoadSpace). Empty when done, else why not.
	FString HostStow(APawn* Who, const FVector* Near = nullptr);
	// The packing and laying of HostStow without the hands (a part already let go of: the cargo test). Near: where
	// on her it is asked for (world). Empty when done, else why not.
	// From: the hands it is taken out of (they let go of it once it has a place).
	FString HostLoad(ADILoosePart* L, const FVector& Near, const TCHAR* By = TEXT("the test"), class UDIWorkshopHands* From = nullptr);
	// Their weight (kg) and its moment about her design origin (kg m) in her design frame. (Not the parts loose on
	// a Chaos truck: their weight is on her through Chaos.)
	void Weigh(double& Kg, DeadIronSim::V3& Moment) const;

	// ---- ratchet straps ----
	// Whether a thing can be strapped down on her: loose on her floor or roof (simulating, on one of her
	// spaces), and not strapped already.
	bool CanStrap(const AActor* Thing) const;
	bool IsStrapped(const AActor* Thing) const;
	const TArray<FDICargoStrap>& Straps() const { return StrapList; }
	static const FName StrapKind;   // "ratchetStrap"
	// Host: strapped down with one of Who's straps (the one in their hands, else one in their pack). Empty when
	// done, else why not.
	FString HostStrap(APawn* Who, AActor* Thing);
	// Host: its strap undone and back in Who's pack (or put down by them if it won't go).
	FString HostUnstrap(APawn* Who, AActor* Thing);
	// Every machine: the Chaos joint holding it (tests), or null.
	UPhysicsConstraintComponent* StrapJoint(const AActor* Thing) const;
	// Its look (every machine), or null before it is first drawn.
	const UDIStrapLook* StrapLook(const AActor* Thing) const;
	// Every machine: the thing a strap would be done up on or undone from (a load on her, its root body).
	static UPrimitiveComponent* BodyOf(const AActor* Thing);

private:
	UPROPERTY(Replicated)
	TArray<TObjectPtr<ADILoosePart>> Loaded;
	UPROPERTY(Replicated)
	TArray<FDICargoStrap> StrapList;

	// (Every machine) each strap's joint and look.
	struct FStrapNow
	{
		TWeakObjectPtr<UPhysicsConstraintComponent> Joint;
		TWeakObjectPtr<UDIStrapLook> Look;
		float Over = 0.f;   // (host) how long its pull has been past the strap's breaking load
		float Peak = 0.f;   // (host) the most it has pulled, kN (for the log)
		bool bSaid = false; // its path logged once
	};
	TMap<TWeakObjectPtr<AActor>, FStrapNow> StrapsNow;
	void TickStraps();
	void MakeJoint(AActor* Thing, FStrapNow& Now);
	void DrawStrap(const AActor* Thing, FStrapNow& Now) const;
	UFUNCTION()
	void OnStrapBroken(int32 ConstraintIndex);
	// (Host) a loose part's time off her floor (s), by name.
	TMap<FName, float> OffFor;
	float HostAgo = 0.f;

	// (Host) where each lies, as the sim has it, the same order as Loaded.
	std::vector<DeadIronCargo::Laid> Lies;
	void HostTick();
	// Its parts' weight onto the truck's sim (not a trailer: UDITrailerComponent writes that).
	void HostWriteWeight();
	// A loose part's box lying down on her (the sim's shape) and the turn that lays it so (her actor's frame).
	bool LyingShape(const ADILoosePart* L, DeadIronCargo::Shape& Out, FQuat& OutLie, FVector& OutMid) const;
	// Why a part can't go in now (her doors shut, the trailer full), or empty.
	FString Check(const ADILoosePart* L) const;
	bool OnFloor(const ADILoosePart* L, int32 i) const;
	// The rooms on her floor taken by what is not a loose part: her fixed rooms, her own load, the kit on her.
	std::vector<DeadIronCargo::Room> FixedRooms() const;
	// Where a lying part goes in the world, from where the sim lays it.
	FTransform WorldOf(const DeadIronCargo::Laid& At, const FQuat& Lie, const FVector& Mid) const;
	std::vector<FQuat> LieOf;
	std::vector<FVector> MidOf;
};
