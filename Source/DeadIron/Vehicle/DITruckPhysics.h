// Trucks as Unreal (Chaos) rigid bodies (Docs/TruckPhysics.md).
//
// Each truck's root is one simulated Chaos body. Her part meshes are welded to it by their own
// collision (convex hulls and boxes, Tools/ue_build_workshop.py part_collision), so she meets the
// world, posts, trees and other trucks by her real shape, rolls and tips under Chaos. Her mass, centre
// of mass and inertia are her kind's (Data/Sim/Vehicles/<kind>.json, less what is off her).
//
// Her wheels are not bodies: every Chaos substep (240 Hz) the truck sim (Sim/Vehicle/Truck.h, with
// ExternalBody) reads her pose and velocities from the body, finds the ground under each wheel (and any
// made thing higher than it, by a sphere sweep: FDITruckWheelProbe), runs her springs, tyres, engine,
// gearbox, diffs, brakes, mud, water, jacks and outside pulls, and the sum is added to the body as a
// force and a torque for Chaos to integrate. FDITruckSimCallback is the hook into the solver.
//
// Threads: physics runs synchronously (not async) with substepping (Config/DefaultEngine.ini
// [/Script/Engine.PhysicsSettings]); the solver's task overlaps only TG_DuringPhysics on the game thread.
// RULE: no game code reads or writes a truck's TruckState in TG_DuringPhysics. DITruckPhysics::InStep()
// is true while the trucks are being stepped, for checks.
#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Misc/Optional.h"
#include "Sim/Vehicle/Truck.h"

class ADITruck;
class UDITruckSubsystem;
class UWorld;

namespace DITruckPhysics
{
// The object channel every truck's welded part shapes are (Config/DefaultEngine.ini: "DITruck").
constexpr ECollisionChannel TruckChannel = ECC_GameTraceChannel1;
// The object channel of the dug ground under each truck (Vehicle/DIDugGround.h: "DIDugGround").
constexpr ECollisionChannel DugGroundChannel = ECC_GameTraceChannel2;
// The tag on the level's own terrain tiles (Map/DIEstate, MapBaker/DIBakedGround): under a truck's dug-ground
// patch the trucks' bodies do not meet these, only the patch.
const FName TerrainTag(TEXT("DIEstateGround"));
// A rope's beads' object channel (UDIRopeComponent::BeadChannel): their contacts with a truck's body never move
// her (OnContactModification), nor do a hung load's (SetHung).
constexpr ECollisionChannel RopeChannel = ECC_Destructible;
// A load on a hook (ADILoosePart::HostHook) or let off it (game thread); read by the solver's contact hook.
void SetHung(const UPrimitiveComponent* Load, bool bHung);
bool IsHung(const UPrimitiveComponent* Load);

// Whether the trucks are being stepped by the physics solver now.
bool InStep();

// (Tests) Every Chaos contact pair one truck's body is in, as the solver sees it each substep: what with,
// how many contact points, how deep, which way, and whether it was switched off (the terrain under her
// patch). WatchContacts(nullptr) stops; TakeContacts empties what was seen since the last take.
struct FContactSeen
{
	int32 Points = 0, Disabled = 0;
	int32 OneWay = 0;   // (points where she was made immovable to it: a rope bead, a hung load)
	double MinSeparationCm = 1e9;
	FVector Normal = FVector::ZeroVector, Where = FVector::ZeroVector;
};
void WatchContacts(const AActor* Truck);
void TakeContacts(TMap<FString, FContactSeen>& Out);

// The body under a truck's root: pose and velocities into the sim's frame, the sim's force and torque
// (N and N m about her centre of mass, sim frame) onto the body. Physics thread only (inside the step).
struct FBodyAccess
{
	void* Handle = nullptr; // Chaos::FRigidBodyHandle_Internal*
	bool Valid() const { return Handle != nullptr; }
	bool IsDynamic() const;
	void Read(DeadIronSim::V3& Pos, DeadIronSim::Quat& Rot, DeadIronSim::V3& Vel, DeadIronSim::V3& AngVel) const;
	// Puts her where the state says (a teleport from the game: righting, a deck, a test).
	void Write(const DeadIronSim::V3& Pos, const DeadIronSim::Quat& Rot, const DeadIronSim::V3& Vel, const DeadIronSim::V3& AngVel) const;
	void AddForceTorque(const DeadIronSim::V3& Force, const DeadIronSim::V3& Torque) const;
	// (Parked and still: held asleep, out of Chaos's collision work, until something wakes her.)
	bool IsSleeping() const;
	void Sleep() const;
	void Wake() const;
};
FBodyAccess BodyOf(const ADITruck* Truck);
} // namespace DITruckPhysics

// The wheels' sweep for made things under them (another truck, a deck, a ramp, cargo): a sphere of the
// wheel's radius down its spring's line, against trucks' welded parts and physics bodies, never the
// truck's own (or the one she is coupled to or carried on). The ground itself is the sim's ITerrain.
class FDITruckWheelProbe : public DeadIronSim::IWheelProbe
{
public:
	TWeakObjectPtr<UWorld> World;
	TArray<const AActor*, TInlineAllocator<4>> Ignore;
	// (Resting: each wheel's last finding again, no sweep: Docs/TruckPhysics.md "Resting".)
	TArray<TOptional<DeadIronSim::WheelHit>>* Cache = nullptr;
	bool bFromCache = false;
	virtual bool Probe(int Wheel, const DeadIronSim::V3& From, const DeadIronSim::V3& Dir, double MaxLen, double Radius, double Width, DeadIronSim::WheelHit& Out) const override;
};

// Registered on the world's physics solver by UDITruckSubsystem (both sides): each substep, before the
// solver integrates, the subsystem steps the trucks (host) or adds the host's last forces (guests).
class FDITruckSimCallback;
namespace DITruckPhysics
{
FDITruckSimCallback* RegisterCallback(UWorld* World, UDITruckSubsystem* Owner);
void UnregisterCallback(UWorld* World, FDITruckSimCallback* Callback);
} // namespace DITruckPhysics
