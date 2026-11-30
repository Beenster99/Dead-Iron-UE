// The mechanic's creeper (Docs/Lie.md, Sim/Lie): a padded board on six castors to lie on and roll about
// under a truck. It is the shed's "Creeper" upgrade (Data/Upgrades: two of them, hidden until bought, as
// the person's empty-shed rule wants), and shed equipment (Data/Gear/gear.json kind "creeper"): one left
// click picks it up, the next puts it down at the orange square, as everything carried (Docs/Gear.md).
//
// Lie down on it (L, the pad's LB + right stick click) looking at it or standing over it: the host puts you
// on it, your head at its head rest, and it rides under you (UDIGearSubsystem::HostRide: in your feet's
// frame, turned your way) wherever you roll, on every machine. Get up and it lies where you left it.
#pragma once

#include "CoreMinimal.h"

class ADICharacter;
class AActor;
class APawn;

struct FDICreeper
{
	// The gear kind and shed prop it is.
	static const TCHAR* Kind;
	static bool Is(const AActor* A);
	// A creeper free to lie on (bought, not held, nobody on it).
	static bool Free(const AActor* A);
	// The one a player would lie down on: looked at (within reach) or stood over; null: none.
	static AActor* FindFor(const APawn* Who, const FVector& Eye, const FVector& Dir);
	// Which end is its head, in its own (actor) frame: a unit vector across the floor.
	static FVector HeadDir(const AActor* A);
	// Where it goes under a rider, in their feet's frame (Gear: FeetFrame).
	static FTransform UnderRider(const AActor* A);
	// Host: puts Who on it (moved to its head end, it turned their way under them). False and why if not.
	static bool HostLieOn(ADICharacter* Who, AActor* A, FString& Why);
	static void HostGetOff(ADICharacter* Who, AActor* A);
	// Every creeper in the level (the tests).
	static TArray<AActor*> All(const UObject* WorldContext);
};
