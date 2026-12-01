// Drawing the see-through cans, the fluid sloshing in them and the filler caps (Sim/Kit/Fluids: the
// shapes and the slosh, from the person's Torque Shed UE). Used by Kit/DIFluidCan (the cans) and
// Fix/DIFillerCap, Fix/DIFillerLook (the caps, in hand and on her). Docs/Fix.md "Caps, cans and pouring".
//
// Materials (Tools/ue_build_fix.py): /Game/Fix/M_FluidShell (translucent two-sided plastic: Color,
// LabelColor, Opacity, Roughness; the label where the vertex colour's red is 1) and /Game/Fix/M_FluidLiquid
// (masked two-sided, cut at the plane PlaneP / PlaneN in world space; Color, SurfaceColor, Roughness,
// SurfaceRoughness). Until they are built the cans are drawn opaque and the fluid can't be seen.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Kit/Fluids.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;
class USceneComponent;

namespace DIFluidDraw
{
// A kit kind's can for Litres (built once a kind and kept), or null for a kind that isn't one.
const DeadIronFluid::Vessel* VesselOf(FName Kind, float Litres);
// A cap of Radius cm (built once a size and kept).
const DeadIronFluid::Geo& CapOf(float Radius);

// A mesh of G under Parent (at its origin, cm), drawn with Material, no collision.
UProceduralMeshComponent* Make(AActor* Owner, USceneComponent* Parent, const DeadIronFluid::Geo& G, UMaterialInterface* Material, FName Name);

// Its mesh made over as G (an empty G: nothing drawn), the material kept.
void SetGeo(UProceduralMeshComponent* M, const DeadIronFluid::Geo& G);

// /Game/Fix/<Name>, or null if it hasn't been built (said once in the log).
UMaterialInterface* Master(const TCHAR* Name);
// The void down an open filler: unlit black, no surface or shine to be seen even with a torch on it
// (/Game/Fix/M_Void, Tools/ue_build_fix.py); a plain black until it's built.
UMaterialInterface* Void(UObject* Outer);
// A plain lit colour (the engine's basic shape material).
UMaterialInstanceDynamic* Solid(UObject* Outer, const FLinearColor& Colour);
// The see-through plastic in Tint (Opacity how milky), with its label in LabelColour; a solid colour
// if M_FluidShell hasn't been built.
UMaterialInterface* Plastic(UObject* Outer, const FLinearColor& Tint, const FLinearColor& LabelColour, float Opacity, float Roughness, bool& bSeeThrough);

// A fluid's colour: water a faint blue-green, oil amber, diesel straw; "usedOil" (a drain tub's, the waste
// drum's) near black, "coolant" (out of a radiator) green.
FLinearColor FluidColour(FName Kind);

// A can's fluid as drawn: its mesh and material, the level shown and its slosh.
struct FLiquid
{
	TWeakObjectPtr<UProceduralMeshComponent> Mesh;
	TWeakObjectPtr<UMaterialInstanceDynamic> Material;
	const DeadIronFluid::Vessel* Vessel = nullptr;
	DeadIronFluid::Slosh Slosh;
	float Shown = -1.f;
	FVector Normal = FVector::UpVector;
};
// Makes a can's fluid mesh under Parent (null if M_FluidLiquid isn't built).
bool MakeLiquid(AActor* Owner, USceneComponent* Parent, const DeadIronFluid::Vessel& V, FName Kind, FLiquid& Out);
// Each frame: how full it is (0..1) and the frame time. The level eases to it as it pours, the surface
// leans as the can is swung and settles. Its parent's transform is the can's frame.
void Update(FLiquid& L, float Fill, const FLinearColor& Colour, float Dt);

// To and from the plain shapes' points (cm, the same axes).
inline FVector ToVector(const DeadIronFluid::Vec& V) { return FVector(V.X, V.Y, V.Z); }
inline DeadIronFluid::Vec ToVec(const FVector& V) { return {V.X, V.Y, V.Z}; }
} // namespace DIFluidDraw
