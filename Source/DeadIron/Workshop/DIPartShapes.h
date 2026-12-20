// The workshop's look-ups, shared by everything in Workshop/: each kind's parts register (Sim/Workshop's
// Register, from Data/Vehicles/<kind>/vehicle.json) and each part's shape read from its .glb, in the
// imported mesh's own frame (cm), so the hands can find what you're pointing at, where its bolts are,
// and the spray and blast jobs can cover it. The truck's part meshes have no collision (her body's box is
// what people bump into), so pointing is done against these triangles, not by line traces.
//
// Frames: Unreal's glTF importer lays glTF's (x, y, z) on its (x, z, y) (Tools/vehicles/ue_import_vehicles.py
// check_frame), in cm. The first time a mesh is seen its bounds are checked against the .glb's, and
// another of the four likely axis swaps is used (with a warning) if that fits better.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Workshop/PartsRegister.h"

class UStaticMeshComponent;
class UStaticMesh;

DECLARE_LOG_CATEGORY_EXTERN(LogDIWorkshop, Log, All);

struct FDIPartShape
{
	TArray<FVector> Pos;          // mesh frame, cm
	TArray<int32> Tris;           // every three a triangle
	TArray<FName> TriTag;         // each triangle's surface (paint, raw_steel...), by triangle
	FBox Box = FBox(ForceInit);
	bool bValid = false;
	// The paintable triangles only (paint, paint_frame, paint_engine, paint_trim), for spray and blast.
	TArray<FVector> PaintPos;
	TArray<int32> PaintTris;
};

namespace DIPartShapes
{
// The kind's register, loaded once (nullptr if her vehicle.json is missing).
const DeadIronWorkshop::Register* RegisterOf(FName Kind);
const DeadIronWorkshop::Place* PlaceOf(FName Kind, FName Part);
// A part's shape (its .glb), matched to the mesh it's drawn with (for the axis check; may be null).
const FDIPartShape* ShapeOf(FName Kind, FName Part, const UStaticMesh* Mesh = nullptr);
// The part's .glb on disk: Data/Vehicles/<kind>/parts/<part>.glb (the Blender rebuild, Docs/VehicleRebuild.md).
FString GlbPath(FName Kind, FName Part, const UStaticMesh* Mesh = nullptr);
// Whether a mesh is a truck's part (/Game/Vehicles/<Title>/SM_...): every truck is the Blender rebuild, so its
// parts wear the surface library and keep the rebuild's rules (bolt seats, holes, welds).
bool IsRebuilt(const UStaticMesh* Mesh);
// Reading ahead (the first spawn of a kind held the game thread ~0.8 s reading .glb files for its bolt seats:
// Docs/Performance.md, sweep 4): Warm reads the parts' shapes (and their condition shapes) on the thread pool and
// keeps them; Ready says whether one is read (or known to have none), warming it if not; Made counts the shapes
// read ahead so far, for anything waiting on them.
void Warm(FName Kind, const TArray<TPair<FName, const UStaticMesh*>>& Parts);
bool Ready(FName Kind, FName Part, const UStaticMesh* Mesh);
uint32 Made();
// The kind's axis swap (0-3) and a point or direction under one, for work off the game thread (the kinds'
// table is the game thread's): EnsureMap checks the swap against Mesh if the kind has not been checked yet.
void EnsureMap(FName Kind, FName Part, const UStaticMesh* Mesh);
int32 MapOf(FName Kind);
FVector SwapBy(int32 Map, const DeadIronSim::V3& Gltf);
// A point or direction in a part's glTF frame (m) in its mesh's frame (cm).
FVector ToMesh(FName Kind, const DeadIronSim::V3& Gltf);
FVector DirToMesh(FName Kind, const DeadIronSim::V3& Gltf);
// And back: a point in its mesh's frame (cm) in the part's glTF frame (m), and a direction.
DeadIronSim::V3 FromMesh(FName Kind, const FVector& Mesh);
DeadIronSim::V3 DirFromMesh(FName Kind, const FVector& Mesh);
// Where the line from Start along Dir first meets the shape drawn by C (world). False if it doesn't
// within MaxDist. OutTag: the surface it met.
bool Trace(const FDIPartShape& S, const UStaticMeshComponent* C, const FVector& Start, const FVector& Dir, double MaxDist, double& OutDist,
	FVector* OutNormal = nullptr, FName* OutTag = nullptr);
// A bolt's place in the world on a part drawn by C.
FVector BoltWorld(FName Kind, const DeadIronWorkshop::Place& P, int32 Bolt, const UStaticMeshComponent* C);
bool IsPaintTag(FName Tag);
FString Label(FName Kind, FName Part);
}
