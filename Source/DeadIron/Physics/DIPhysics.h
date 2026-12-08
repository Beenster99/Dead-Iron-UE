// Loose things as Chaos rigid bodies (Docs/Physics.md): their surfaces and weights, one place for every kind of
// loose thing (shed gear, kit items, workshop parts, cargo) to become a physics body the same way.
//
// Data/Physics/materials.json's materials are made into Unreal physical materials the first time one is
// asked for (on every machine, kept for the game's life). MakeBody gives a primitive its mass, material,
// damping and continuous collision, as a real thing of that weight and stuff would have.
#pragma once

#include "CoreMinimal.h"

class UPhysicalMaterial;
class UPrimitiveComponent;

namespace DeadIronPhysics
{
struct Table;
struct Rope;
}

namespace DIPhysics
{
// The table (Data/Physics/materials.json and ropes.json), read once.
const DeadIronPhysics::Table& Table();
const DeadIronPhysics::Rope* Rope(FName Name);
// The physical material of that name (steel if there is none of it).
UPhysicalMaterial* Material(FName Name);

struct FBody
{
	float Kg = 10.f;
	FName Material = TEXT("steel");
	// Small or thin (a can, a plate, a bolt): swept every step so it never falls through the floor.
	bool bCCD = true;
	// Start asleep: lies still until something touches it (shed props stood by the level).
	bool bStartAsleep = false;
};
// Make C a Chaos body of that weight and stuff. It isn't set simulating: the caller decides when (only the
// host simulates; the others are put where it says).
void MakeBody(UPrimitiveComponent* C, const FBody& B);
// Can C simulate at all: it has simple collision (a box, hulls, spheres) rather than only its triangles.
bool CanSimulate(const UPrimitiveComponent* C);
}
