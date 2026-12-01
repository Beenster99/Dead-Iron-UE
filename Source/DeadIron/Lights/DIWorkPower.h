// Power for the work lights (Docs/Lights.md "Power"; the person, 2026-11-29: "Can we use the generator in
// the game to plug a light into for working in the field at night?"; 2026-11-30: "The lights shouldn't switch
// on or off unless they have power. Please allow them to be plugged into the wall in the shed or the
// generator with a 3 pin plug").
//
// One per level, spawned by the host's UDIWorkLightSubsystem and replicated to everyone. Each light has a
// lead with a 3-pin plug (ADIWorkLight): the plug goes into a double socket on the shed's walls (Data/Lights/
// placed.json "sockets": every machine puts them up from it, carried to a baked map's yard with the shed) or
// into one of a generator's outlets. The generators are the shed's small_generator prop (the "generator"
// upgrade) and field_generator prop (the "field_generator" upgrade), our own models (Tools/upgrades/
// make_upgrade_models.py), hidden till bought, carried about as any shed equipment (Gear/): out to the field
// on a truck's bed. Each kind has its own rating and tank (lights.json "power"): the welder (Weld/ADIWelder)
// plugs in as the lights do, and its arc trips the small one. Interact (E, the pad's A) at it starts or stops it; left mouse held with a jerry can in your hands
// pours diesel into it. It burns its tank faster the more it powers and stops when it runs dry.
//
// The host keeps each generator's state here (by its actor's name, as Gear does), gives each light its power
// from where its plug is (Sim/Lights/Power.h Feed: a plug further than its lead reaches is pulled out), and
// runs the generators. Every machine plays each running generator's engine. It also finds the shed's real
// floor (the level's floor can sit off the planned height): the lights stand on it, the sockets go up from it.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIWorkPower.generated.h"

class ADIKitItem;
class ADIWorkLight;
class UAudioComponent;
class UStaticMeshComponent;

namespace DeadIronLights
{
struct Power;
struct ShedBox;
}

USTRUCT()
struct FDIGenerator
{
	GENERATED_BODY()

	// The generator prop's actor name (the same on every machine).
	UPROPERTY()
	FName Id;
	UPROPERTY()
	bool bRunning = false;
	// Being pulled over (s left before it runs; 0: not starting).
	UPROPERTY()
	float Starting = 0.f;
	UPROPERTY()
	float FuelL = 0.f;
	// What it powers now (W) and how many lights are plugged into it.
	UPROPERTY()
	float LoadW = 0.f;
	UPROPERTY()
	uint8 Plugged = 0;
};

UCLASS(NotPlaceable)
class ADIWorkPower : public AActor
{
	GENERATED_BODY()

public:
	ADIWorkPower();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual ~ADIWorkPower();
	// A wall socket's outlets on its face (cm from its origin: out, across, up), when its mesh has no Outlet sockets.
	static constexpr float FaceOut = 4.6f;
	static constexpr float OutletAcross = 3.65f;

	// The level's (null until the host has spawned it and it has replicated).
	static ADIWorkPower* Find(const UObject* WorldContext);
	// lights.json's "power" block, read once.
	static const DeadIronLights::Power& Rules();

	// Whether an actor is a generator that can be used now (the prop, shown: its upgrade is owned).
	static bool IsGenerator(const AActor* A);
	// Which kind of generator an actor is (Sim/Lights/Power.h Power::Kinds: 0 the small one, then the field
	// generator; a trailer fit-out's counts as a field generator), or -1 for none. And what the prompt calls it.
	static int32 KindOf(const AActor* A);
	static FString NameOf(const AActor* Gen);
	// What a generator is known by on every machine and in the save: its actor's name, or a trailer
	// fit-out's generator's Key (VehicleUpgrades/ADIFitGenerator, tagged FitTag).
	static FName KeyOf(const AActor* Gen);
	static FName FitTag() { return FName(TEXT("DIGenerator")); }
	// The level's generators (shown ones), found on every machine.
	TArray<AActor*> Generators() const;
	const FDIGenerator* StateOf(const AActor* Gen) const;
	// Whether a point is inside this level's shed.
	bool InShed(const FVector& At) const;
	// The shed's floor's real height here (cm), traced at its floorAt place (false: no shed, or not found yet).
	bool ShedFloor(double& Z) const;
	// The wall sockets (every machine): how many, where outlet Outlet of socket S is (the middle of its face,
	// where a plug's pin face goes) and how a plug in it is turned (its pins into the wall).
	int32 NumSockets() const;
	bool SocketOutlet(int32 S, int32 Outlet, FVector& At, FRotator& Rot) const;
	// The socket looked at along Eye + Dir within Reach (-1: none), and how far.
	int32 SocketLookedAt(const FVector& Eye, const FVector& Dir, float Reach, float& Dist) const;
	UStaticMeshComponent* SocketMesh(int32 S) const;
	// Where outlet Outlet on a generator is, and how a plug in it is turned (on its side, pins in).
	bool GenOutlet(const AActor* Gen, int32 Outlet, FVector& At, FRotator& Rot) const;
	// Host: whether L's plug can go into wall socket S (Gen null) or Gen, and into which outlet; false and why if not.
	bool CanPlug(const ADIWorkLight* L, int32 S, const AActor* Gen, int32& Outlet, FString& Why) const;
	// The same for anything with a 3-pin lead: a work light, a welder (Weld/ADIWelder) or a pressure washer (Washer/ADIPressureWasher).
	bool CanPlugThing(const AActor* Thing, int32 S, const AActor* Gen, int32& Outlet, FString& Why) const;
	// Out of the shed's open front, level (the shed frame's -Y; the level's -Y with no shed).
	FVector OutOfShed() const;
	// A baked map's shed is placed round the estate's yard in its level and carried to the map's own yard at
	// load (MapBaker/ADIBakedGround, Sim/Map/YardRig.h); a place from placed.json is carried the same way
	// here (X, Y, Z cm and Yaw in degrees, the level's frame). False: nothing to carry (the estate itself).
	static bool CarryToYard(const UObject* WorldContext, double& X, double& Y, double& Z, double& Yaw);
	// "The small generator (2 kW): running, 4.2 l of 6 (2 plugged in, 160 W)".
	FString Describe(const AActor* Gen) const;

	// Host.
	// Interact at it: start it (it is pulled over for a moment, then runs) or stop it. Say: what to tell them.
	bool HostToggle(AActor* Gen, FString& Say);
	// A jerry can's diesel poured in for Dt seconds; returns the litres moved. Say: when it's full or the can's empty.
	float HostPour(AActor* Gen, ADIKitItem* Can, float Dt, FString& Say);
	// The tests and a loaded game: its tank and whether it runs, set.
	void HostSet(AActor* Gen, float FuelL, bool bRunning);
	// The save (one line a generator: "<actor> <litres> <running>").
	FString SaveText() const;
	void HostLoad(const FString& Text);

	// How often the host plugs lights in and runs the generators (s).
	static constexpr float Step = 0.2f;

private:
	UPROPERTY(Replicated)
	TArray<FDIGenerator> Gens;

	float SinceStep = 0.f;
	// (Every machine) the generator props, looked for every FindEvery seconds.
	mutable TArray<TWeakObjectPtr<AActor>> Found;
	mutable double FoundAt = -1.0;
	static constexpr double FindEvery = 5.0;
	FString PendingLoad;
	// (Every machine) each generator's engine, by its actor's name.
	TMap<FName, TWeakObjectPtr<UAudioComponent>> Engines;
	TMap<FName, TWeakObjectPtr<UAudioComponent>> Pulls;

	// This level's shed walls, carried to a baked map's yard (read once), its floor found by a trace.
	mutable DeadIronLights::ShedBox* ShedNow = nullptr;
	mutable bool bShedRead = false;
	mutable bool bFloorFound = false;
	mutable double FloorFound = 0.0;
	// The wall sockets: where (the back's middle on the wall) and which way their faces look; their meshes.
	TArray<FVector> SocketAt;
	TArray<FRotator> SocketRot;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Sockets;
	bool bSocketsUp = false;
	double SocketsTried = 0.0;
	void PutUpSockets();
	FDIGenerator& HostGen(const AActor* Gen);
	const DeadIronLights::ShedBox* Shed() const;
	void HostStep(float Dt);
	void Sounds();
	void Tell(const AActor* Gen, const FString& Say) const;
};
