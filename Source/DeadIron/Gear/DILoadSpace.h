// A truck's load spaces: where a carried thing can be put down on her and ride with her (Docs/Gear.md "In a
// truck and on her roof"; the person, 2026-12-01: "When you pick them up we should get an orange square in
// the boot of the scout and kintail. We also need a method to put things on the roof").
//
// Two kinds, both flat rectangles in her own actor frame (the maths: Sim/Gear/LoadSpace):
//   her load floor   the bed, the deck, the floor behind a car's seats (her JSON's loadFloor; the box
//                    trailer's only while a rear door is open), reached from beside her (FloorReach)
//   her roof         her JSON's roofLoad, measured off her roof's own model (or her roof rack's, fitted:
//                    the V-upgrade roofRack), reached stood up on her (bonnet, rear step, a wheel: Jump
//                    climbs on) or with the shed's ladder stood by her
//
// Every machine works out the same spaces from her kind and her model. FDICarryPlace puts the orange square
// on the one looked at; the host checks a put-down is on one (At) and that the one putting it there can reach
// it (CanReach), then fits the thing to her: the shed's equipment rides in her frame (Gear/DIGearSubsystem),
// a thing of the kit is fitted to her (ADIKitItem::HostFit at FloorSpot / RoofSpot), a work light is lifted on
// (ADIWorkLight::HostLoadOn), a loose part goes in with the cargo's packing (Cargo/DICargoComponent::HostStow).
// None of them bump about while she drives: they are held where they were put (strapped down).
//
// Her body's box (ADITruck's Body: one box round all of her for traces) stands over her floor, so a look at a
// thing riding on her looks through her box to it (LookThrough).
#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Gear/LoadSpace.h"

class ADITruck;
class AActor;
class UObject;
class APawn;
class UWorld;
struct FCollisionQueryParams;
struct FHitResult;

struct FDILoadSpace
{
	TWeakObjectPtr<ADITruck> Truck;
	bool bRoof = false;
	DeadIronGear::LoadRect Rect;   // her actor frame, cm
	FString Word;                  // "the floor behind her seats", "her roof", "her roof rack"

	// Every space on her now (none while she lies over, her roof off, or the trailer's doors shut).
	// (Her locker bays: each while its door is open; with bShutToo, shut ones too, for what is already in them.)
	static void Of(ADITruck* T, TArray<FDILoadSpace>& Out, bool bShutToo = false);
	// Every space on the trucks within Within cm of Where.
	static void Near(const UObject* Ctx, const FVector& Where, float Within, TArray<FDILoadSpace>& Out);
	// Her space (floor or roof); false if she has none now.
	static bool Find(ADITruck* T, bool bRoof, FDILoadSpace& Out);
	// The space a thing's foot (world) is on, within the host's slack; false if it isn't on one.
	static bool At(const UObject* Ctx, const FVector& Foot, FDILoadSpace& Out);

	// Her frame (the space's rect is in it).
	FTransform Frame() const;
	// The world height of the space's top under a point.
	FVector ToWorld(double X, double Y) const;
	// Whether Who can reach it from where they stand (Slack: the host's allowance for lag). Why if not.
	bool CanReach(const APawn* Who, FString& Why, float Slack = 0.f) const;
	// "on the floor behind her seats", "on her roof", "in the trailer".
	FString OnWords() const;
	// The kit's fit spot names on her.
	static const FName FloorSpot, RoofSpot;
	FName Spot() const { return bRoof ? RoofSpot : FloorSpot; }

	// Whether a thing loose on her (a Chaos body sliding about on her bed: Docs/Cargo.md "Loose on her") is still
	// on one of her spaces: its foot within 10 cm of a space's edges and no more than 60 cm off its top. False
	// when she lies over (she has no spaces then) or it has slid off.
	static bool Holds(ADITruck* T, const AActor* A);
	// The middle of the bottom of what a thing's shapes take up (world): its foot, however it lies.
	static FVector FootOf(const AActor* A);

	// The truck a thing rides on (fitted, attached or set on her: null if none).
	static ADITruck* RidesOn(const AActor* A);
	// A line trace that looks through a truck's body box to a thing riding on her (else stops at her, as
	// before). True if it hit anything.
	static bool LookThrough(const UWorld* World, const FVector& From, const FVector& To, ECollisionChannel Channel, const FCollisionQueryParams& Q, FHitResult& Hit);
};
