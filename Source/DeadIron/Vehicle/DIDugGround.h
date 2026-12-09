// The dug ground as a truck's body meets it (Docs/TruckPhysics.md "Dug ground").
//
// The estate's terrain tiles are the ground as surveyed; the ruts, holes and berms the wheels make are
// the dig map's (Sim/Ground/DigMap.h, as deep as 1.2 m). A truck's Chaos body must rest in a rut on its
// floor, not on the undug surface above it, so every truck carries a patch of ground with her: a
// collision mesh of the survey plus the dig map's HeightAt (berms in), 24 m across on a 25 cm grid,
// centred under her and made again as she moves on or the map under it changes. It is of its own object
// channel (DIDugGround, ECC_GameTraceChannel2), blocks only trucks' parts and is never drawn. Within it,
// the trucks' contacts with the terrain tiles themselves are switched off by the truck physics' contact
// hook, so the patch is the only ground their bodies meet there. Every machine has one per truck (guests
// keep a copy of the dig map: Ground/GroundMemorySubsystem).
#pragma once

#include <atomic>

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIDugGround.generated.h"

class ADITruck;
class UProceduralMeshComponent;

UCLASS(NotPlaceable)
class ADIDugGround : public AActor
{
	GENERATED_BODY()

public:
	ADIDugGround();
	virtual void Tick(float DeltaSeconds) override;

	// The truck it follows (set once, as it is spawned).
	void Follow(ADITruck* InTruck);
	// Whether the patch is under her now: the terrain's own contacts with her may then be switched off
	// within Covers (world XY, cm). Read on the physics thread.
	bool IsReady() const { return bReady.load(); }
	bool Covers(const FVector& At) const;

	static constexpr double HalfM = 12.0;   // half its side, m
	static constexpr double CellM = 0.25;   // its grid, m
	static constexpr double ShiftM = 5.0;   // she moved this far from its middle: made again round her
	static constexpr double EveryS = 0.2;   // at most this often, when the dig map under it has changed

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UProceduralMeshComponent> Patch;
	TWeakObjectPtr<ADITruck> Truck;
	bool Build(bool bFirst);
	FVector2D Centre = FVector2D::ZeroVector;   // cm
	double SinceBuilt = 1e9;
	uint64 BuiltRev = 0;   // the dig map's revision when it was last made
	bool bMade = false;
	std::atomic<bool> bReady{false};
	// (Covers, read on the physics thread: the square's corners in cm.)
	std::atomic<double> MinX{0}, MinY{0}, MaxX{0}, MaxY{0};
};
