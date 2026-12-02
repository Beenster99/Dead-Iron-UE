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
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Sim/Cargo/Cargo.h"
#include "Sim/Vehicle/VecMath.h"
#include "DICargoComponent.generated.h"

class ADILoosePart;
class ADITruck;
class APawn;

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
	// Their weight (kg) and its moment about her design origin (kg m) in her design frame.
	void Weigh(double& Kg, DeadIronSim::V3& Moment) const;

private:
	UPROPERTY(Replicated)
	TArray<TObjectPtr<ADILoosePart>> Loaded;

	// (Host) where each lies, as the sim has it, the same order as Loaded.
	std::vector<DeadIronCargo::Laid> Lies;
	void HostTick();
	// Its parts' weight onto the truck's sim (not a trailer: UDITrailerComponent writes that).
	void HostWriteWeight();
	// A loose part's box lying down on her (the sim's shape) and the turn that lays it so (her actor's frame).
	bool LyingShape(const ADILoosePart* L, DeadIronCargo::Shape& Out, FQuat& OutLie, FVector& OutMid) const;
	// The rooms on her floor taken by what is not a loose part: her fixed rooms, her own load, the kit on her.
	std::vector<DeadIronCargo::Room> FixedRooms() const;
	// Where a lying part goes in the world, from where the sim lays it.
	FTransform WorldOf(const DeadIronCargo::Laid& At, const FQuat& Lie, const FVector& Mid) const;
	std::vector<FQuat> LieOf;
	std::vector<FVector> MidOf;
};
