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
// plugs in as the lights do, and its arc trips the small one. They work as real ones (the person, 2026-12-03: "they need
// oil and petrol. They have a power button and an electric starter button. They tend to vibrate when they are
// running, sometimes don't like to start first time. They have a couple of plugs on them"): left mouse on its
// engine switch turns it on or off, on its start button turns it over (it may not catch: more often cold);
// left mouse held with a can of petrol or engine oil in your hands fills its tank or its sump. Its controls and
// outlets are points on its model (lights.json "power" points). It burns its tank faster the more it powers,
// stops when it runs dry or its oil falls under the low-oil cut-out, and shakes on its feet while it runs.
//
// The host keeps each generator's state here (by its actor's name, as Gear does), gives each light its power
// from where its plug is (Sim/Lights/Power.h Feed: a plug further than its lead reaches is pulled out), and
// runs the generators. Every machine plays each running generator's engine. It also finds the shed's real
// floor (the level's floor can sit off the planned height): the lights stand on it, the sockets go up from it.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIWorkPower.generated.h"

class UProceduralMeshComponent;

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
	// Its sump (litres), its engine switch, how warm it is (0 cold to 1) and the starts that didn't catch since it last ran.
	UPROPERTY()
	float OilL = 0.f;
	UPROPERTY()
	bool bSwitchOn = false;
	UPROPERTY()
	float Warm = 0.f;
	UPROPERTY()
	uint8 Tries = 0;
	// What it last did, for every machine's one-shot sounds: Beat counts up each time, BeatWhat says what
	// (EDIGenBeat).
	UPROPERTY()
	uint8 Beat = 0;
	UPROPERTY()
	uint8 BeatWhat = 0;
	// What it powers now (W) and how many lights are plugged into it.
	UPROPERTY()
	float LoadW = 0.f;
	UPROPERTY()
	uint8 Plugged = 0;
	// Its petrol and oil filler caps taken off (0.13.0 playtest: "caps removable for both"): a can pours in
	// only with its cap off; off, the cap sits beside the filler on the tank.
	UPROPERTY()
	bool bFuelOpen = false;
	UPROPERTY()
	bool bOilOpen = false;
};

// What a generator last did (FDIGenerator::BeatWhat).
enum class EDIGenBeat : uint8
{
	Caught = 0,     // the starter turned it over and it caught: it runs
	NoCatch = 1,    // it turned over and didn't catch
	Stopped = 2,    // switched off, ran dry, cut out or tripped: it runs down
	Switch = 3,     // its engine switch was turned
};

// A control on a generator's model (lights.json "power" points).
enum class EDIGenPart : uint8
{
	None,
	Switch,
	Start,
	Fuel,
	Oil,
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
	// The shed's inside, its floor found (false: no shed, or not yet): its frame's origin at the floor, its x axis
	// (horizontal, unit), its box in that frame (x0, y0, x1, y1 cm) and floor to roof (cm). Shed/ADIShedAir's air.
	bool ShedSpace(FVector& Origin, FVector& Across, FVector4& Box, double& Height) const;
	// The wall sockets (every machine): how many, where outlet Outlet of socket S is (the middle of its face,
	// where a plug's pin face goes) and how a plug in it is turned (its pins into the wall).
	int32 NumSockets() const;
	bool SocketOutlet(int32 S, int32 Outlet, FVector& At, FRotator& Rot) const;
	// The socket looked at along Eye + Dir within Reach (-1: none), and how far.
	int32 SocketLookedAt(const FVector& Eye, const FVector& Dir, float Reach, float& Dist) const;
	UStaticMeshComponent* SocketMesh(int32 S) const;
	// Where outlet Outlet on a generator is, and how a plug in it is turned (its face, pins in).
	bool GenOutlet(const AActor* Gen, int32 Outlet, FVector& At, FRotator& Rot) const;
	// How many outlets it has (its kind's).
	static int32 OutletsOf(const AActor* Gen);
	// Whether it has its controls on its model (not a trailer fit-out's generator, an invisible box).
	static bool HasPoints(const AActor* Gen);
	// Where one of its controls is (world), and which one is looked at along Eye + Dir (None: its body).
	static bool PartAt(const AActor* Gen, EDIGenPart Part, FVector& At);
	static EDIGenPart PartLookedAt(const AActor* Gen, const FVector& Eye, const FVector& Dir);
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
	// A filler cap (bFuel: the petrol's, else the oil's) taken off or screwed back on. Say: what to tell them.
	bool HostCap(AActor* Gen, bool bFuel, FString& Say);
	static bool CapOff(const FDIGenerator* G, bool bFuel) { return G && (bFuel ? G->bFuelOpen : G->bOilOpen); }
	// How long a cap takes to unscrew (or screw on) and go to (or from) its place beside the filler (s).
	static constexpr float CapUnscrew = 0.75f;
	static constexpr float CapMove = 0.4f;
	// Where a generator's cap is drawn now (world; for the tests), false if it has none drawn.
	bool CapDrawnAt(const AActor* Gen, bool bFuel, FVector& At) const;
	// Its engine switch turned (on or off: off, a running one stops). Say: what to tell them.
	bool HostSwitch(AActor* Gen, FString& Say);
	// Its start button pressed: the starter turns it over for a moment and it catches, or doesn't. Say: what to tell them.
	bool HostStart(AActor* Gen, FString& Say);
	// Both at once: a running one switched off, a stopped one switched on and started (a trailer fit-out's
	// generator, which has no model of its own to press, and the tests). bSure: it catches first time (the tests).
	bool HostToggle(AActor* Gen, FString& Say, bool bSure = true);
	// A can poured in for Dt seconds: petrol into its tank, engine oil into its sump (diesel refused); returns the
	// litres moved. Say: when it's full, the can's empty or it's the wrong stuff.
	float HostPour(AActor* Gen, ADIKitItem* Can, float Dt, FString& Say);
	// The tests and a loaded game: its tank and whether it runs, set (OilL < 0: its sump full; its switch on if it runs).
	void HostSet(AActor* Gen, float FuelL, bool bRunning, float OilL = -1.f);
	// The save (one line a generator: "gen <actor> <litres> <running> <oil> <switch on>"; older lines without oil load full).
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
	// (Every machine) each generator's sound layers, by its actor's name: its engine (Engines), the starter
	// (Pulls), its frame's rattle (Rattles); its one-shots follow its Beat (BeatsHeard).
	TMap<FName, TWeakObjectPtr<UAudioComponent>> Engines;
	TMap<FName, TWeakObjectPtr<UAudioComponent>> Pulls;
	TMap<FName, TWeakObjectPtr<UAudioComponent>> Rattles;
	TMap<FName, uint8> BeatsHeard;
	// (Every machine) how it sits shaking on its feet: the offset it was last given, and the load it last
	// carried (a sudden load bogs it down a moment: Bog).
	struct FShake
	{
		FVector Off = FVector::ZeroVector;
		FRotator Turn = FRotator::ZeroRotator;
		float LastLoad = 0.f;
		float Bog = 0.f;
	};
	TMap<FName, FShake> Shakes;
	// (Host) the generators the tests want to catch first time.
	TSet<FName> SureStart;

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
	void Sounds(float Dt);
	// The filler caps drawn on every machine (their own procedural caps, Kit/DIFluidDraw), turning off or on.
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UProceduralMeshComponent>> CapLooks;
	TMap<FName, float> CapShown;   // 0 on its neck .. 1 beside the filler
	void DrawCaps(float Dt);
	void Shake(AActor* Gen, const FDIGenerator* G, float Dt);
	void HostBeat(FDIGenerator& G, EDIGenBeat What);
	void Tell(const AActor* Gen, const FString& Say) const;
};
