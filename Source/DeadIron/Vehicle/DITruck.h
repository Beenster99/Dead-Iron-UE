// A truck in the world: Dead Iron's truck sim (Sim/Vehicle, plain C++) stepped by the host and drawn
// everywhere.
//
// Host: her whole sim state lives here (TruckState); UDITruckSubsystem steps her with the others at
// 60 Hz. After each tick she writes a small snapshot (place, turn, speeds, springs, wheel spin and
// steer, revs, gear and switches) that is replicated about 30 times a second, and draws herself
// between her last two ticks so she moves smoothly at any frame rate.
// Clients: she draws the host's snapshots 100 ms behind the newest, between the two either side, as
// Dead Iron's joiners do. Her driver's client sends her controls to the host (unreliable, the whole
// set each time, so a lost one is followed by the next).
//
// Drawn by the Vehicles thread's models (Data/Vehicles/<kind>/vehicle.json, imported on the PC to
// /Game/Vehicles/<Kind>/SM_<Kind>_<part>): one mesh component per part, named by its part id (Dead
// Iron's parts register), so the teardown can hide one that is off (ShowPart) and find one (PartMesh).
// Her wheels turn and ride their springs, her axles follow them, her fan turns with the revs. Where a
// kind's meshes are not imported yet she is a box for her body and a cylinder a wheel, as before.
// (The box stays, hidden, as what people on foot bump into.)
//
// Controls (Dead Iron's keys, core/keybindings.ts): W throttle, S brake, A D steer, Space handbrake,
// Left Shift gear up, C gear down, R range, T four-wheel drive, K diff lock, I master switch,
// E starter (hold), O stop knob, ] [ hand throttle, V cab or chase view, F get out.
//
// The cab view (Docs/CabView.md): the camera at her driver's eye (Data/Vehicles/cabs.json, Dead Iron's
// driverEye per kind, Sim/Vehicle/Cab), turning with her, the mouse looking round the cab. Her cab's
// switches and levers are clicked where they are: look at one (the dot) and the left mouse button or
// the pad's A works it (the right button moves a lever the other way). Dead Iron starts you in the cab;
// V (the pad's View) goes outside and back, remembered in Settings (Controller > Driving view).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "Misc/Optional.h"
#include "Sim/Dash/CabGrip.h"
#include "Sim/Dash/Levers.h"
#include "Sim/Camera/HeadMotion.h"
#include "Sim/Smooth/Smooth.h"
#include "Sim/Vehicle/Cab.h"
#include "Sim/Vehicle/Hitch.h"
#include "Sim/Vehicle/Truck.h"
#include "Sim/Vehicle/TrackRun.h"
#include "Sim/V3/Pilot.h"
#include <memory>
#include <string>
#include <vector>
#include "DITruck.generated.h"

class FJsonObject;
class UBoxComponent;
class UCameraComponent;
class UPrimitiveComponent;
namespace DeadIronSim
{
struct CabSeat;
struct CabControl;
}
class UInputAction;
class UInputMappingContext;
class USpringArmComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
struct FInputActionValue;

// What her driver sets (Dead Iron TruckState's controls).
USTRUCT()
struct FDITruckControls
{
	GENERATED_BODY()

	UPROPERTY() float Throttle = 0.f;
	UPROPERTY() float Brake = 0.f;
	UPROPERTY() float Steer = 0.f;
	// (A tracked vehicle) her two steering levers held back by hand, 0..1: either one back wins over Steer
	// (DeadIronSim::SteerFromControls); both forward, Steer moves them (the keys, a stick, a pad).
	UPROPERTY() float LeverL = 0.f;
	UPROPERTY() float LeverR = 0.f;
	UPROPERTY() float HandThrottle = 0.f;
	UPROPERTY() int8 Gear = 0;
	UPROPERTY() uint8 Range = 1;
	// (Engine plan E6, Docs/Clutch.md) The clutch pedal: below 0 the game works it; 0 up .. 1 right down, the
	// player's. bClutchManual: the player's clutch changes her gears (Settings > Gameplay > Clutch button or pedal).
	UPROPERTY() float Clutch = -1.f;
	UPROPERTY() bool bClutchManual = false;
	UPROPERTY() int8 Ctis = 0;
	UPROPERTY() bool bHandbrake = true;
	UPROPERTY() bool bFourWD = false;
	UPROPERTY() bool bDiffLock = false;
	UPROPERTY() bool bMaster = false;
	UPROPERTY() bool bStarter = false;
	UPROPERTY() bool bStop = false;
	UPROPERTY() bool bHorn = false;   // held (Docs/Sound.md: it sounds with the master switch on, weaker on flat batteries)
	UPROPERTY() bool bLights = false; // the headlamps' switch (they and the tail lamps shine with the master switch on: Vehicle/DITruckLamps)
	UPROPERTY() bool bWorkLights = false; // the work lamps' switch (her cab's, or the one rear work lamps bring: Docs/VehicleUpgrades.md)
	UPROPERTY() bool bHeater = false;     // (V4) a heater and demister's switch, on its panel on her console
	UPROPERTY() bool bBlade = false;      // (V5) her dozer blade's switch: down (Sim/VehicleUpgrades/GroundKit)
	UPROPERTY() bool bSpade = false;      // (V5) her recovery spade's switch: down
	UPROPERTY() bool bCabLight = false;   // her cab light's switch (lit with her master switch on: Vehicle/DITruckCab)
	UPROPERTY() bool bWipers = false;     // her windscreen wipers' switch (they run with her master switch on)
	UPROPERTY() bool bSearchlight = false; // a searchlight's own switch (Vehicle/DITruckLamps; with her master switch on)
	UPROPERTY() bool bBeacons = false;     // amber beacons' own switch
	// Where her searchlight is turned to (degrees: round from her nose towards her right, and up), set by her
	// driver's machine from where they look while it is on (ADITruck::SearchAimFrame), in 2 degree steps.
	UPROPERTY() int16 SearchYaw = 0;
	UPROPERTY() int8 SearchTilt = 0;

	bool operator==(const FDITruckControls& O) const
	{
		return Throttle == O.Throttle && Brake == O.Brake && Steer == O.Steer && LeverL == O.LeverL && LeverR == O.LeverR && HandThrottle == O.HandThrottle && Gear == O.Gear && Range == O.Range &&
			   Ctis == O.Ctis && bHandbrake == O.bHandbrake && bFourWD == O.bFourWD && bDiffLock == O.bDiffLock && bMaster == O.bMaster &&
			   bStarter == O.bStarter && bStop == O.bStop && bHorn == O.bHorn && bLights == O.bLights && bWorkLights == O.bWorkLights && bHeater == O.bHeater &&
			   bBlade == O.bBlade && bSpade == O.bSpade && bCabLight == O.bCabLight && bWipers == O.bWipers &&
			   bSearchlight == O.bSearchlight && bBeacons == O.bBeacons && SearchYaw == O.SearchYaw && SearchTilt == O.SearchTilt &&
			   Clutch == O.Clutch && bClutchManual == O.bClutchManual;
	}
	bool operator!=(const FDITruckControls& O) const { return !(*this == O); }
};

// What the others see of her after a tick (Unreal's frame, cm).
USTRUCT()
struct FDITruckSnap
{
	GENERATED_BODY()

	UPROPERTY() int32 Tick = 0;
	UPROPERTY() FVector Pos = FVector::ZeroVector;
	UPROPERTY() FQuat Rot = FQuat::Identity;
	UPROPERTY() FVector_NetQuantize10 Vel = FVector::ZeroVector;
	// Per wheel: spring length (m), spin (rad/s), steer (rad, + to her right).
	UPROPERTY() TArray<float> Spring;
	UPROPERTY() TArray<float> Spin;
	UPROPERTY() TArray<float> WheelSteer;
	// Per wheel, how her tyre is squashed (Docs/VehicleLook.md), whole mm: Flat (the sim's drop for low
	// pressure, already in her spring length) and Sag (the give under load, drawn by lowering the hub).
	UPROPERTY() TArray<uint8> TyreFlat;
	UPROPERTY() TArray<uint8> TyreSag;
	UPROPERTY() float Rpm = 0.f;
	UPROPERTY() float Speed = 0.f; // along her forward, m/s
	UPROPERTY() FDITruckControls Controls;
	UPROPERTY() bool bRunning = false;
	UPROPERTY() bool bCranking = false;
	// In water (Docs/VehicleSim.md "Water"), whole cm: per wheel the water over her tyre's foot, how far
	// down in the ground it is, and how soft that ground is (0..255); her water line up her design frame,
	// her intake under the water, her bow wave, and her cab's water (0..255).
	UPROPERTY() TArray<uint8> WaterCm;
	UPROPERTY() TArray<uint8> SinkCm;
	UPROPERTY() TArray<uint8> Soft;
	UPROPERTY() uint8 WaterLineCm = 0;
	UPROPERTY() uint8 WadingCm = 0;
	UPROPERTY() uint8 BowCm = 0;
	UPROPERTY() uint8 Flooded = 0;
	// (Docs/TruckPhysics.md) The truck sim's force and torque on her body in her last substep (sim frame,
	// N and N m about her centre of mass), which a guest's own Chaos body goes on being driven by between
	// the host's corrections; and her body's mass (kg, what is off her taken away).
	UPROPERTY() FVector Force = FVector::ZeroVector;
	UPROPERTY() FVector Torque = FVector::ZeroVector;
	UPROPERTY() float MassKg = 0.f;
};

// One of her wheels as drawn this frame (for the thrown mud and anything else that follows the tyres).
struct FDIDrawnWheel
{
	FVector Foot = FVector::ZeroVector;    // where the tyre meets the ground, Unreal cm
	FVector Forward = FVector::ForwardVector; // her forward along the ground at that wheel, steer included (unit)
	float Slip = 0.f;                      // tread speed less ground speed, m/s (+ spinning, - skidding)
	bool bContact = false;                 // on the ground
	float WaterDepth = 0.f;                // m of water over the tyre's foot (0 dry)
	float Sink = 0.f;                      // m the tyre is down in the ground
	float Soft = 0.f;                      // the ground's softness under it, 0 hard .. 1 bog
	// For the flung mud (Docs/Mud.md):
	FVector Hub = FVector::ZeroVector;     // the wheel's centre, Unreal cm
	float Spin = 0.f;                      // rad/s, + rolling forward
	float Radius = 0.f;                    // m
	float Width = 0.f;                     // m
};

// (V4 vehicle upgrades, Docs/VehicleUpgrades.md) A lamp an upgrade part of hers carries, from her
// vehicle.json ("beams" on its place): its part, where it is (vehicle.json's frame, glTF), which way it
// shines (degrees round from her nose towards her right, and down), its light, and its switch.
struct FDIUpgradeBeam
{
	FName Part;
	DeadIronSim::V3 At;
	double Yaw = 0, Dip = 0, Lumens = 0, Reach = 0, Inner = 0, Outer = 0;
	bool bWork = false;
	bool bSearch = false;   // a searchlight's: on its own switch, turned where its driver looks
	bool bBeacon = false;   // an amber beacon's: on its own switch, going round
};
// (V4) A cab control an upgrade part of hers brings ("controls" on its place): clicked where it is.
struct FDIUpgradeControl
{
	FName Part;
	std::string Id, Label;
	DeadIronSim::V3 At;   // (vehicle.json's frame)
	double Reach = 0.06;
};
// (V4) A gauge an upgrade part of hers carries ("gauges" on its place): which (Sim/Dash GaugeOf's name),
// the middle of its pod's face (vehicle.json's frame, looking back at the driver) and its face's radius.
struct FDIUpgradeGauge
{
	FName Part;
	std::string Dial;
	DeadIronSim::V3 At;
	double Radius = 0.021;
	// (V3 M7b) Its face's facing where it isn't straight back at the driver ("normal", vehicle.json's frame).
	bool bFacing = false;
	DeadIronSim::V3 Facing;
};

// (V5) A crane's or stabiliser legs' moving meshes and numbers, as Tools/vehicle_upgrades/crane_models.py
// writes them into vehicle.json (its place's `moving`, `crane` and `legs`). vehicle.json's frame.
struct FDIUpgradeMover
{
	FName Name;           // "column", "boom", "stage1", "head", "legL", "footL"
	FString Mesh;         // its mesh ("upg_loadingCrane_boom")
	DeadIronSim::V3 Pivot;
};
struct FDIUpgradeRig
{
	FName Part;            // its place ("upg_loadingCrane")
	bool bLegs = false;    // legs, not a crane
	// (An aimed searchlight, vehicle.json `search`: its moving "yoke" turns about the upright, its "head"
	// with it and about its trunnions, tipped from TiltMin to TiltMax degrees: Vehicle/DITruckLamps.)
	bool bSearch = false;
	double TiltMin = -20, TiltMax = 15;
	DeadIronSim::V3 Pivot; // a crane's slewing ring's middle; legs' middle
	double PinHeight = 0, Drop = 0, Travel = 0, Post = 0;
	// (Her own crane, not an upgrade: the Drover's, Tools/vehicles/drover_crane.py) Its numbers (`crane.own`),
	// its rest's slew (degrees from straight back), its boom's rise toward its head (degrees), and whether its
	// meshes are drawn with the boom run out (its stages run back in from there).
	bool bOwn = false;
	FString OwnLabel;
	double OwnReach[2] = {0, 0};
	double OwnSlew = 0, OwnMomentKgm = 0, OwnMaxKg = 0, OwnNoLegs = 1;
	int32 OwnStages = 1;
	bool bOwnRigs = false;
	double Stow = 0, Pitch = 0;
	bool bModelOut = false;
	// (A boom that luffs, vehicle.json `crane.luff`: the Drover's, 15 Dec 2026) It turns up and down about its
	// foot pin LuffPin, LuffMin..LuffMax degrees from as drawn, LuffRate degrees a second; within LuffRest
	// degrees of its rest's slew it won't go below as drawn (it lies on its rest). Its ram's base pin and its
	// pin on the boom as drawn (the movers "ram" and "rod" turn about them to meet).
	// More pairs where it has them (`more`: [[base, boom], ...]; movers "ram2"/"rod2", "ram3"/"rod3", ...): the
	// Surveyor III's A-frame gantry (16 Dec 2026), its two back stays and its winch rope from the drum to the
	// head, each a pair that turns and runs out as the frame tilts.
	bool bLuff = false;
	DeadIronSim::V3 LuffPin, RamBase, RamBoom;
	TArray<DeadIronSim::V3> MoreBases, MoreBooms;
	double LuffMin = 0, LuffMax = 0, LuffRate = 6, LuffRest = 0;
	// (`crane.remote`) Where its remote stands in its holder on her, and its turn there (Unreal yaw, degrees).
	bool bRemoteAt = false;
	DeadIronSim::V3 RemoteAt;
	double RemoteYaw = 0;
	TArray<FDIUpgradeMover> Moving;
	TArray<DeadIronSim::V3> Feet;   // legs: each pad as stowed
	// (Legs of her own, `legs.own`: the Drover's four, 15 Dec 2026) Not an upgrade: worked by the UP and DOWN
	// buttons on their control boxes (LegControls, her design frame), not the crane's remote; how far each
	// beam runs out, the share of the crane's moment they give it, and how far they lift her once down.
	bool bOwnLegs = false;
	FString OwnLegsLabel;
	double LegOut = 0, OwnLegsShare = 1, Lift = 0;
	struct FLegControl
	{
		int32 Side = 1;   // +1 her left, -1 her right
		DeadIronSim::V3 Up, Down;
	};
	TArray<FLegControl> LegControls;
};

UCLASS()
class ADITruck : public APawn
{
	GENERATED_BODY()

public:
	// A kind's part mesh as imported (Title: the kind with a capital, "Ranger"; Id: the part's id in her
	// vehicle.json), or null: for showing a part that isn't on a truck (the Shed Shop's parts book).
	static UStaticMesh* PartMeshOf(const FString& Title, const FString& Id) { return PartMeshAsset(Title, Id); }
	ADITruck();

	// Which kind she is: Data/Sim/Vehicles/<Kind>.json (ranger, surveyor, carrier, drover, scout, wayfarer, colossus).
	UPROPERTY(EditAnywhere, ReplicatedUsing = OnRep_Kind, Category = "Truck")
	FName Kind = TEXT("ranger");
	// (V3, Docs/V3.md) Her research-led pilot variant ("v3", Data/V3/pilot.json), or None: her kind's own
	// truck. Set by the host as she is ordered (HostSetVariant); her meshes, sim and parts stay her kind's.
	UPROPERTY(VisibleAnywhere, Replicated, Category = "Truck")
	FName Variant = NAME_None;
	void HostSetVariant(FName InVariant);
	// (15 Dec 2026, the person: "mapped to a specific instance of a vehicle so that the vehicle doesn't sound different
	// each time but a similar vehicle could sound different") Her engine voice's own character for life
	// (Sim/TruckSound/EngineVoice's Seed, Fix/DIEngineAudio): the host's hash of her name, which is what a saved game
	// keeps her by (Vehicle/DITruckSaves), replicated so every machine hears the same truck. 0 until the host sets it.
	UPROPERTY(VisibleAnywhere, Replicated, Category = "Truck")
	int32 VoiceSeed = 0;
	// Her variant's entry (its switches: mech, audio), or null.
	const DeadIronV3::Variant* Pilot() const;
	// Every pilot variant in Data/V3/pilot.json (read once).
	static const std::vector<DeadIronV3::Variant>& Variants();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PawnClientRestart() override;
	virtual void UnPossessed() override;

	// Host: someone on foot climbs into her driving seat (their controller now drives her). False if taken.
	bool Board(APawn* Walker);
	// Whether a point (Unreal's) is near enough her driver's door to get in.
	bool NearDoor(const FVector& At) const;
	FVector DoorPoint() const;   // her driver's door on the ground, where NearDoor measures from
	// Lying on her side or her roof (leaning past OverLean from upright), as drawn. Both sides.
	bool IsOver() const;
	static constexpr float OverLean = 50.f;
	// Host: rights herself if she goes over in her first seconds (the start's truck only: UDITruckSubsystem sets it;
	// a recovery job's truck is meant to lie where it is put).
	bool bRightIfPlacedOver = false;
	// Host: stands her back on her wheels where she lies, facing the way she points (DeadIronSim::TruckSim::Right).
	// Only the game's own checks do it (a truck that goes over as she is placed, the drive and push tests): players stand
	// a rolled truck up with the lifting bag (Recovery/DILiftBag; the person, 16 Dec 2026: no key rights a truck).
	void RightHer();
	// Host (tests: the lifting bag's, Recovery/DILiftBagTest): lays her over where she stands, Roll rad about her own
	// length (+ onto her right side), as a recovery job lays its truck (DeadIronSim::SetUpJob OverTheEdge).
	void LayOver(double Roll);
	// Her drawn part by its id (vehicle.json, Dead Iron's register: doorL, wheel0, engine...), or null if
	// she has no such part or its mesh is not imported. Both sides.
	UStaticMeshComponent* PartMesh(FName Id) const;
	// Shows or hides a part (the teardown: off, it is hidden here and drawn loose elsewhere). Both sides.
	void ShowPart(FName Id, bool bShown);
	// What is drawn in her cab apart from her parts (the dash's dials and switches, the cab lamp: Vehicle/
	// DITruckCab, Dash/DIDashSubsystem) hangs here, under her root: a tilt cab turns it over with the cab
	// (Workshop/DITeardownComponent ShowHinges). Made on first asking. Both sides.
	USceneComponent* CabFrame();

	// Her wheels as drawn this frame, both sides (on a client from the host's snapshots: Slip is her
	// spin times radius less her speed, contact a spring not at full stretch).
	void DrawnWheels(TArray<FDIDrawnWheel>& Out) const { Out = Drawn; }
	const TArray<FDIDrawnWheel>& Wheels() const { return Drawn; }
	// Whether a mesh of hers is one of her wheels (the flung mud's shape of her leaves them out).
	bool IsWheelMesh(const UPrimitiveComponent* C) const;
	/** Wheel I's own mesh (turning and steering with it), as Wheels()[I]; nullptr if none. (The mud packed in its tread rides on it.) */
	UStaticMeshComponent* WheelMesh(int32 I) const { return WheelMeshes.IsValidIndex(I) ? WheelMeshes[I].Get() : nullptr; }

	// Host: her driver's player is leaving the game; puts them back on foot first, so the truck stays.
	void DriverLeavesGame() { Leave(); }

	// ---- Passengers (Docs/Passengers.md; the person, 3 Dec 2026: "We need to be able to all ride in the
	// Scout and the Kintail and have two players in all other trucks ... allowing a passenger option for
	// shortcut - or change seat option when inside") ----
	// How many passenger seats she has (her seat's Riders: 0 for a kind with none, a trailer).
	int32 RiderSeats() const;
	// Who sits in passenger seat I (null: free), every machine.
	APawn* RiderIn(int32 I) const { return Riders.IsValidIndex(I) ? Riders[I].Get() : nullptr; }
	bool HasRiders() const;
	// Which passenger seat a pawn sits in (-1: none of hers).
	int32 RiderSeatOf(const APawn* P) const;
	// Where passenger seat I's eye is in the world, now (every machine).
	FVector RiderEyeWorld(int32 I) const;
	// Host: a walker into her first free passenger seat (I < 0) or seat I. False if none is free.
	bool HostRide(APawn* Walker, int32 I = -1);
	// Host: a passenger out of her: stood at her nearer door (bOut), or only out of the seat (to sit in another).
	void HostUnride(APawn* Walker, bool bOut = true);
	// Host: her driver moved over to a free passenger seat (X in the cab). False if none is free.
	bool HostDriverToPassenger();
	// The passenger's door: her driver's door's place on her other side (both sides).
	bool NearPassengerDoor(const FVector& At) const;
	FVector PassengerDoorPoint() const;
	// Her back doors (cabs.json rearDoorZ: the Wayfarer's): the back seat (passenger seat I >= 1) whose door At
	// stands by, the nearest (-1: none, or a kind with no back doors); OutDist its distance (cm, level).
	int32 NearRearDoor(const FVector& At, double& OutDist) const;
	// Where back seat I's door is stood at (her design frame, on the ground; every machine).
	DeadIronSim::V3 RearDoorDesign(int32 I) const;

	// In water, every machine, as drawn this frame (Docs/VehicleSim.md "Water"; per wheel: Wheels()[i].WaterDepth).
	// WaterLine: how high the water stands up her body, m up her design frame (above her own ground line),
	// 0 dry. Wading: her intake under the water or her bow wave, m (> 0: her engine is drinking it).
	// BowWave: the wave she pushes, m above the surface. Flooded: her cab's water, 0..1.
	float WaterLine() const { return ShownWater.Line; }
	float Wading() const { return ShownWater.Wading; }
	float BowWave() const { return ShownWater.Bow; }
	float Flooded() const { return ShownWater.Flooded; }
	bool IsInWater() const { return ShownWater.Line > 0.f; }
	// Her design frame in the world, in Unreal's units and axes (cm; local Z is her design y, up; local
	// -Y is her nose): origin on her ground line midway between her axles. Her water line is the plane
	// local Z = WaterLine() * 100. A design point P (m) is at DesignFrame().TransformPosition(DITruckFrame::ToUnreal(P)).
	FTransform DesignFrame() const;

	// What every machine has of her latest tick (the host's own; a client's newest snapshot): for the
	// gauges, the sounds and the smoke (Fix/).
	float ShownRpm() const { return Snap.Rpm; }
	bool ShownRunning() const { return Snap.bRunning; }
	bool ShownCranking() const { return Snap.bCranking; }
	const FDITruckControls& ShownControls() const { return Snap.Controls; }
	const FDITruckSnap& ShownSnap() const { return Snap; }   // (TruckSound/DITruckSound: her springs, wheels, speed)
	// The camera's feel for her driver (Docs/Camera.md, Game/DICameraFeel): the view widened at speed
	// behind her (deg), how hard her engine and the road shake the view (0..1), her winch hauling, and
	// whether the view is from her cab.
	float CameraFovAdd() const { return FeelFov; }
	float EngineShakeLevel() const { return FeelEngine; }
	float ShaftShakeLevel() const { return FeelShaft; }   // (V3 M8) a bent propeller shaft, 0..1
	float RoadShakeLevel() const { return float(Road.Level); }
	bool WinchHauling() const { return GripWinch != 0 && Snap.bRunning; }
	bool IsCabView() const { return bCabView; }
	// Every machine: her engine's and her own events as they arrive (DeadIronSim::ETruckEvent bits).
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnTruckEvents, int32 /*Events*/);
	FOnTruckEvents OnEvents;
	// Hands-off tests (Fix/DIFixTest), on her driver's own machine: her switches and levers as the keys
	// set them, and the pedals and wheel as if held (0..1, 0..1, -1..1).
	FDITruckControls& TestControls() { return Want; }
	// (A test that sets her searchlight's aim itself: her driver's look then doesn't turn it.)
	bool bTestAim = false;
	// (Pad/DIPadTest, Dash/DIDashTest: the chase camera's look) The view, held: Settings' Driving view set
	// to match (in memory), as V does, else her next tick puts the view Settings ask for straight back.
	void TestView(bool bCab);
	// (Vehicle/DISmoothTest, host) Her drawn pose taken off her sim and sent along a straight line from
	// From at Vel (cm/s), facing Yaw, a tick at a time as her sim would; StopGlide gives her back to it.
	void TestGlide(const FVector& From, const FVector& Vel, float Yaw);
	void StopGlide();
	void TestPedals(float Throttle, float Brake, float Steer) { ThrottleIn = Throttle; BrakeIn = Brake; SteerIn = Steer; }
	// Host: after each of her 60 Hz ticks (her state is this tick's; her events not yet cleared).
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnSimTicked, ADITruck* /*Truck*/);
	FOnSimTicked OnSimTicked;
	// Host: her controls set as if her driver had sent them (a scripted test, a job left as found).
	// Her driver's next send replaces them.
	void HostSetControls(const FDITruckControls& C) { Applied = C; }
	// Host: her controls (gear, range, handbrake, switches) taken from her sim's state, as when she is stood:
	// a saved game's truck (Vehicle/DITruckSaves) once her state is back.
	void HostControlsFromState();
	// (Docs/Menus.md "Saved games") A truck the players own (ordered at the shed, or the start's): the trucks
	// section saves these, not the jobs' and wrecks' trucks their own systems stand again.
	static const FName OwnedTag;
	const FDITruckControls& AppliedControls() const { return Applied; }

	// The cab view (Docs/CabView.md), on her driver's own machine. Her seat (null: a kind with none), with
	// the controls her upgrades bring.
	const DeadIronSim::CabSeat* Seat() const;
	// Her seat's key in Data/Avatar/seats.json: her kind, or "<kind>@<look>" when her model look has a seat of
	// its own (the rebuilt Scout's "scout@rebuild": Docs/ScoutRebuild.md).
	std::string SeatId() const;
	// (V4) The lamps and cab controls her upgrade parts carry, read with her model (whether each is on her
	// is her teardown's). Every machine.
	const TArray<FDIUpgradeBeam>& UpgradeBeams() const { return UpBeams; }
	const TArray<FDIUpgradeControl>& UpgradeControls() const { return UpControls; }
	// (V5) Her cranes' and legs' moving meshes and numbers (whether each is on her is her teardown's).
	const TArray<FDIUpgradeRig>& UpgradeRigs() const { return UpRigs; }
	const FDIUpgradeRig* UpgradeRig(FName Part) const;
	// Her own crane, one she comes with (the Drover's), or null.
	const FDIUpgradeRig* OwnCraneRig() const;
	// Where a point of vehicle.json's frame is in her own (Unreal cm, about her centre of mass), and the
	// turn every part's mesh is drawn with on her: as her parts are placed.
	FVector PartLocal(const DeadIronSim::V3& Gltf) const;
	static FQuat PartTurn();
	// Her kind's meshes' folder name ("Ranger").
	FString KindTitle() const;
	const TArray<FDIUpgradeGauge>& UpgradeGauges() const { return UpGauges; }
	// (V5) Where the field press an upgrade part carries has its bed ("press" on its place, vehicle.json's
	// frame), by part: the workshop fit-out's.
	const TMap<FName, DeadIronSim::V3>& UpgradePresses() const { return UpPresses; }
	// (V5) Where the generator an upgrade part carries stands ("generator" on its place), by part.
	const TMap<FName, DeadIronSim::V3>& UpgradeGenerators() const { return UpGenerators; }
	// (V4, UDIVehicleUpgradeSubsystem) Her cab as her upgrades make it: the controls of the upgrade parts
	// on her (OnParts) added to her own, and what each control's upgrade lacks to work ("needs an onboard
	// compressor on her to work"), said on its line. Every machine.
	void SetUpgradeCab(const TArray<FName>& OnParts, const TMap<FString, FString>& Lacking);
	// Whether she has work lamps on her that work, for the work lamps switch's line (DITruckLamps sets it).
	void SetWorkLampsOn(bool bOn) { bWorkLampsOn = bOn; }
	bool InCabView() const { return bCabView; }
	// The control looked at now in the cab (null for none), and what a click on it does (bBack: the right
	// button, a lever the other way; bHeld: the button is still down, for the starter). Hands-off tests
	// press it through here, as a click does.
	const DeadIronSim::CabControl* AimedCabControl() const { return AimedCab; }
	// Her door looked at now from the seat (NAME_None: none), which a left click opens or shuts
	// (Docs/CabDoors.md). The host opens it (her teardown's HostSetOpen), so every machine sees it swing.
	FName AimedCabDoor() const { return AimedDoor; }
	// A cab control of hers as the pick sees it now (a lever's knob where it stands), for the checks.
	bool CabControlNow(const std::string& Id, DeadIronSim::CabControl& Out) const;
	bool PressCabControl(const FString& Id, bool bBack = false);
	// Her headlamps' switch thrown, on her driver's machine (the Lights key, LB + X, the LAMPS switch in the cab).
	void OnLights();
	// The mouse in the cab (Sim/Dash/CabGrip.h): what the left button holds now ("" for nothing; "wheel" for
	// the steering wheel), and the winch lever as held there (-1 pay out, 0, 1 wind in; Recovery reads it).
	const FString& CabGripped() const { return GripId; }
	int32 CabWinchLever() const { return GripWinch; }
	// Hands-off tests (Dash/DIDashTest): the mouse taking what is looked at, dragged (back and right
	// positive, the mouse's units), and let go, as the left button and the mouse do.
	void TestGrip(bool bDown, FVector2D Drag = FVector2D::ZeroVector);
	// Her cab's levers, each a mesh of its own turned as it is set (Sim/Dash/Levers.h; the person, 30 Nov 2026:
	// "the levers that I click on should move"): their ids, and how one's mesh stands turned from upright
	// now, read off the mesh (false for a lever she hasn't, or whose mesh isn't imported). Hands-off tests
	// (Dash/DIDashTest) read them; FQuat::AngularDistance between two readings is how far it swung.
	TArray<FString> LeverIds() const;
	bool LeverTurnNow(const FString& Id, FQuat& Out) const;
	// The view from behind: its zoom (a factor on her arm's length), and the seconds since it was last turned.
	float ChaseZoomNow() const { return ChaseZoom; }
	float LookIdle() const;
	void TestLooked();   // (hands-off tests: as if the view had just been turned)
	// Hands-off tests: how many times the mouse and the pad have turned the view since TestLooked (a camera
	// that won't come back behind her says why).
	int32 MouseLooks() const { return MouseLookCount; }
	int32 PadLooks() const { return PadLookCount; }
	// Hands-off tests: whether the camera is at her seat's eye now (Why says what is wrong).
	bool CheckCabView(FString& Why) const;

	// A trailer (the box trailer): no seat, no engine; towed on another's hook (Sim/Vehicle/Hitch.h).
	bool IsTrailer() const { return SimPtr && SimPtr->Spec().Trailer; }
	// How many of her model's part meshes are drawn (0: she is drawn as boxes, her meshes not found).
	int32 ModelParts() const { return Parts.Num(); }
	// Her part meshes by id (Vehicle/DITruckLamps, DITruckReach).
	const TMap<FName, TObjectPtr<UStaticMeshComponent>>& PartMeshes() const { return Parts; }
	// Her parts that should be on her as she comes (all but add-ons and what Dead Iron leaves off) but
	// aren't drawn: "roof (no mesh)", "doorL (hidden)". Empty: she is whole (Docs/NewTruck.md).
	TArray<FString> PartsNotShown() const;
	// Her roof's pillars (windscreen frame, sides, tail window, those she has) whose top falls short of her
	// roof's underside as their imported meshes are drawn: "sideL (180 mm under it)". Empty: her roof sits
	// on her cab (0.7.1's raised roofs floated over windows imported before they were stretched; Docs/NewTruck.md).
	TArray<FString> RoofGaps() const;
	// Whether a part of hers is on her and drawn: its own visible flag. Not IsVisible(): in a game world that
	// is also false for a part hidden in game because its dented twin draws it instead (Condition/DIConditionLook).
	static bool PartShown(const USceneComponent* C) { return C && C->GetVisibleFlag(); }
	// (Vehicle upgrades) How many of her wheels show an upgrade that rides them (a tread, chains, twins).
	int32 RidersShown(FName Id) const;
	// Host: her coupling as the hitches keep it (UDITruckSubsystem steps it; Trailer/ shows it).
	DeadIronSim::HitchState Hitch;

	// For UDITruckSubsystem (host).
	DeadIronSim::TruckState* SimState() { return State.Get(); }
	const DeadIronSim::TruckState* SimState() const { return State.Get(); }
	const DeadIronSim::TruckSim* Sim() const { return SimPtr; }
	// Her own sim in place of her kind's (both sides): the vehicle upgrades on her change her tuning
	// (VehicleUpgrades/DIVehicleUpgradeSubsystem, Docs/VehicleUpgrades.md). Null goes back to her kind's.
	// Its centre of mass must be her kind's (her model is hung about it), it must outlive her use of it,
	// and it is only changed on the game thread outside the trucks' step.
	void UseSim(const DeadIronSim::TruckSim* Own);
	bool HasOwnSim() const { return bOwnSim; }
	void BeginSimTick();
	void EndSimTick(int32 Tick);
	void ShowHost(float Alpha);

	// ---- her Chaos body (Vehicle/DITruckPhysics.h, Docs/TruckPhysics.md) ----
	// Whether her root is a simulating Chaos body (then the physics substeps step her, not StepAll).
	bool UsesPhysicsBody() const;
	// Host: carried on a lorry's deck (Haul/DIHaulSubsystem): her body kinematic, put where the deck says each
	// tick (as every truck was before Chaos), her weight on the lorry as the deck's loads; given back to Chaos
	// where the deck leaves her. (Simulated and teleported up the rails every tick, she shoved the Carrier
	// about, 9 Dec: its speed swung to 12 m/s with its handbrake on, and it read 88 deg of lean as she came home.)
	void HoldOnDeck(bool bHold);
	bool OnDeck() const { return bOnDeck; }
	// A Chaos truck: simulating, or held kinematic on a deck for now.
	bool InChaos() const { return UsesPhysicsBody() || bOnDeck; }
	// Her body's mass, inertia and centre of mass as her sim has them (her kind's, less what is off her):
	// again after any part is welded on or off, since Chaos works them out afresh from the shapes then.
	void ApplyMass();
	// (Physics thread, UDITruckSubsystem::StepGroup) The state as the last substep left it, to tell when the
	// game has put her somewhere (a teleport to hand to the body); the last substep's force and torque.
	struct FPhysSync
	{
		DeadIronSim::V3 Pos, Vel, AngVel;
		DeadIronSim::Quat Rot;
		bool bSet = false;
		bool bWrite = false;   // (game thread) her state goes into her body at the next substep, whatever it was
	};
	FPhysSync PhysSync;
	// (Physics thread: parked and still for RestAfter substeps, held asleep: UDITruckSubsystem::StepGroup.)
	int32 StillSubsteps = 0;
	bool bResting = false;
	// (Physics thread: her jacks and axle stands as last stepped, UDITruckSubsystem::JackSignature. A jack pumped or
	// let down under her wakes her: resting, her forces are kept off her body and the jack lifted nothing, 17 Dec.)
	double JackSig = 0;
	// (Game thread: no player within UDITruckSubsystem::FarM of her, until one comes within NearM.)
	bool bFar = false;
	bool bSaidAsleep = false;   // (logged once: her body found asleep while she was awake)
	TArray<TOptional<DeadIronSim::WheelHit>> WheelHits;
	DeadIronSim::V3 LastForce, LastTorque;
	// The parts welded into her body (each its own collision: Tools/ue_build_workshop.py part_collision).
	const TArray<TObjectPtr<UStaticMeshComponent>>& BodyParts() const { return Welded; }
	// Where ropes and chains fasten to her body (Docs/TruckPhysics.md "Attach points"), from her kind's
	// tuning: Fairlead, WinchDrum, RearFairlead, TowFront, TowFrontLeft, TowRear, Hitch and lifting eyes
	// Eye_Left, Eye_Right, Eye_RoofLeft, Eye_RoofRight. Null if she has no such point.
	USceneComponent* AttachPoint(FName Name) const;
	// The dug ground her body meets (Vehicle/DIDugGround.h), or null.
	const class ADIDugGround* DugGround() const { return Dug.Get(); }
	// The power her engine is making now (kW; 0 stopped), for a drum on her power take-off; and that drum's
	// load on her engine (N m at the crank, host), stepped with her each substep.
	float PtoPowerKw() const;
	void SetPtoLoadNm(float Nm);

private:
	// Her Chaos body's root (her centre of mass): a small box of no collision, her part meshes welded to it.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Root;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Welded;
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<USceneComponent>> AttachPoints;
	void BuildAttachPoints();
	UPROPERTY(Transient)
	TObjectPtr<class ADIDugGround> Dug;
	double AppliedMass = -1;
	void SetupBody();
	bool IsBodyPart(const UStaticMeshComponent* C) const;
	void PartBody(UStaticMeshComponent* C, bool bOn);
	void PartFilter(UPrimitiveComponent* C);   // her parts' collision channels, set once (SetupBody)
	// A part's collision from its real pieces (Data/Vehicles/<kind>/collision.json, Tools/vehicles/part_collision.py):
	// boxes welded in place of its mesh's one hull, which filled her bed (Docs/TruckPhysics.md "Collision from real
	// pieces"). Made once a part (SetupBody); the part's boxes are its attached UBoxComponents tagged PieceTag.
	void BuildPieces(UStaticMeshComponent* C, FName PartId);
public:
	// (Also the mud's: its streaks fanned from her wheels are laid on the piece there, Mud/DIMudStuck.cpp.)
	void PieceBoxes(const UStaticMeshComponent* C, TArray<UBoxComponent*>& Out) const;
private:
	static const FName PieceTag;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpringArmComponent> Arm;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> Camera;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> WheelMeshes;
	// Each wheel mesh's own turn into her frame (a cylinder's axis along the axle, a model's yaw 180).
	TArray<FQuat> WheelBase;
	TArray<FDIDrawnWheel> Drawn;
	// Her part meshes by id, and the running gear that moves.
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UStaticMeshComponent>> Parts;
	// The parts on her as she comes (vehicle.json: not add-ons, not left off), mesh or no mesh.
	TArray<FName> ComesWith;
	// Vehicle upgrades that ride her wheels (a set of tyres, chains, twin rears: vehicle.json `onWheels`,
	// Docs/VehicleUpgrades.md): the place's own mesh rides its first wheel, and these copies the others;
	// each is shown and hidden with the place. RideShown: whether each such place is on her.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> WheelRiders;
	TMap<FName, TArray<int32>> RidersOf;   // place id -> indexes into WheelRiders (its own mesh not among them)
	TMap<FName, bool> RideShown;
	void ShowRiders(FName Id, bool bShown);
	struct FAxleDraw
	{
		UStaticMeshComponent* Mesh = nullptr; // (kept alive by Parts)
		FVector Rest = FVector::ZeroVector; // relative location at rest (cm)
		int32 L = -1, R = -1;               // her wheels at its ends
	};
	TArray<FAxleDraw> Axles;
	// Running gear that rides a wheel (vehicle.json `corner`: her brake drums and shoes, wheel bearings, half
	// shafts, track rod ends; Docs/RunningGear.md): up and down and turned with its wheel, not spun.
	struct FCornerDraw
	{
		UStaticMeshComponent* Mesh = nullptr; // (kept alive by Parts)
		int32 Wheel = -1;
		DeadIronSim::V3 Offset;               // from its wheel's hub at rest (design frame, m)
	};
	TArray<FCornerDraw> Corners;
	TArray<DeadIronSim::V3> WheelRest; // each wheel's hub at rest (design frame about her centre, m)
	// A tracked vehicle's running gear (vehicle.json parts with `instances`: her road wheels and track
	// plates, one instanced mesh each): which sim wheel each road wheel copy is and its own turn (design
	// frame); each plate copy's track (0 her left) and place round it; each track's loop
	// (Sim/Vehicle/TrackRun.h), the sim wheels along it, and how far it has run (m).
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> RoadWheelCopies;
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> PlateCopies;
	TArray<int32> RoadWheelOf;
	TArray<DeadIronSim::V3> RoadWheelRest; // (about her centre, as WheelRest)
	TArray<DeadIronSim::Quat> RoadWheelTurn;
	TArray<int32> PlateSide, PlateAt;
	DeadIronSim::TrackRun Runs[2];
	TArray<int32> RunWheels[2]; // (sim wheels, in the order their rise is handed to Runs)
	TArray<FTransform> CopyScratch;
	// What rides every track plate (vehicle.json `onPlates`: wide tracks' extensions), on each track: the
	// place's own mesh on her left track, a copy (its child, shown and hidden with it) on her right.
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> PlateRiderL;
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> PlateRiderR;
	TArray<FTransform> RiderScratch[2];
	double TrackTravel[2] = {0, 0};
	// Lays her running gear's copies from her model (BuildModel), and moves them (Draw).
	void BuildTrackGear(const TSharedPtr<FJsonObject>& Part, const FString& Id, UInstancedStaticMeshComponent* C);
	void DrawTrackGear(TArrayView<const DeadIronSim::V3> Centres, TArrayView<const float> Spin, float Dt);
	UStaticMeshComponent* Fan = nullptr; // (kept alive by Parts)
	// Her levers as drawn: each one's place, its mesh, and how it stands now (eased to how it is set).
	struct FLeverDraw
	{
		DeadIronDash::CabLever Def;
		UStaticMeshComponent* Mesh = nullptr; // (kept alive by LeverMeshes)
		DeadIronDash::LeverPose Pose;
		FVector Rest = FVector::ZeroVector; // its place on her (Unreal, cm), a pull knob slid out from it
		bool bPosed = false;
	};
	TArray<FLeverDraw> LeverDraws;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> LeverMeshes;
	void BuildLevers(const FString& Title);
	void DrawLevers(float Dt);
	double LeverValue(const DeadIronDash::CabLever& L) const;
public:
	// (Tests) how far (cm) a pull knob's mesh stands slid from its rest place.
	bool LeverSlideNow(const FString& Id, float& OutCm) const;
private:
	FVector FanRest = FVector::ZeroVector;
	float FanAngle = 0.f;
	// Hangs her models (false if her kind's meshes are not imported).
	bool BuildModel();
	// (V4) An upgrade part's lamps and cab controls from its vehicle.json entry, into UpBeams / UpControls.
	void ReadUpgradeKit(const FString& Id, const TSharedPtr<FJsonObject>& P);
	// A part's mesh, SM_<Title>_<id>, at <Root>/<Title>/ or anywhere under it; null if not there.
	static UStaticMesh* PartMeshAsset(const FString& Title, const FString& Id, const TCHAR* Root = TEXT("/Game/Vehicles"));
	UStaticMesh* LookMesh(const FString& Title, const FString& Id) { return PartMeshAsset(Title, Id); }

	// Set up from her kind once it is known (both sides).
	void Build();
public:
	// (Docs/Performance.md "Spawns") How long her last Build took, and its model's and Chaos body's shares, ms.
	float BuildMs = 0.f, ModelMs = 0.f, BodyMs = 0.f;
private:
	const DeadIronSim::TruckSim* SimPtr = nullptr;
	bool bBuilt = false;
	bool bOwnSim = false;

	// Host.
	TUniquePtr<DeadIronSim::TruckState> State;
	FVector PrevPos = FVector::ZeroVector, CurPos = FVector::ZeroVector;
	FQuat PrevRot = FQuat::Identity, CurRot = FQuat::Identity;
	// Her tick before last's snapshot: her wheels drawn between it and this tick's (as her body is).
	FDITruckSnap PrevSnap;
	// (DISmoothTest) gliding.
	bool bGlide = false;
	bool bOnDeck = false;
	// Her body simulating again, her parts welded to it, her mass as before; her state written into it.
	void BackToChaos();
	FVector GlideFrom = FVector::ZeroVector, GlideVel = FVector::ZeroVector;
	FQuat GlideRot = FQuat::Identity;
	int64 GlideTicks = 0;
	TArray<float> SpinAngle;
	UPROPERTY(Transient)
	TObjectPtr<APawn> DriverOnFoot;
	FDITruckControls Applied;

	// Both: the snapshot replicated, and the client's buffer of them.
	UPROPERTY(ReplicatedUsing = OnRep_Snap)
	FDITruckSnap Snap;
	UFUNCTION()
	void OnRep_Snap();
	// Client: her kind (and look) as the host sent them. She isn't built until they've come: built before,
	// she drew as the default kind, a Ranger (a friend saw the box trailer as a truck, 3 Dec playtest).
	UFUNCTION()
	void OnRep_Kind();
	bool bKindArrived = false;
	float KindWait = 0.f;
	// Whether this machine may build her now (the host always; a client once her kind is here).
	bool KindKnown(float DeltaSeconds);
	TArray<FDITruckSnap> Buffer;
	double RenderTick = -1;
	double LastFrameTime = 0;
	void ShowClient(float DeltaSeconds);
	// Draws her between two snapshots, A of the way from Sa to Sb, at Pos and Rot.
	void DrawBetween(const FDITruckSnap& Sa, const FDITruckSnap& Sb, float A, const FVector& Pos, const FQuat& Rot, float DeltaSeconds);
	// Puts her on screen: pose (Unreal's), each wheel's spring, spin angle and steer.
	// Flat and Sag are her tyres' squash (m, per wheel; empty: round).
	void Draw(const FVector& Pos, const FQuat& Rot, TArrayView<const float> Spring, TArrayView<const float> Steer, TArrayView<const float> Spin, float Rpm, float Speed, float Dt,
			  TArrayView<const float> Flat = {}, TArrayView<const float> Sag = {});
	// Which wheel meshes are her models (their rubber squashes); a fallback cylinder doesn't.
	TArray<bool> WheelSquashes;
	// The water's numbers as drawn (the snapshot Draw is showing), and that snapshot while it draws.
	struct FShownWater
	{
		float Line = 0.f, Wading = 0.f, Bow = 0.f, Flooded = 0.f;
	} ShownWater;
	const FDITruckSnap* Drawing = nullptr;
	// Where her driver gets in and out (design frame, m): beside her cab, on her left.
	DeadIronSim::V3 DoorDesign() const;

	// (V4) Her upgrades' lamps and cab controls (from her vehicle.json), her seat with theirs added (null:
	// her kind's own), and what each added control's upgrade lacks.
	TArray<FDIUpgradeBeam> UpBeams;
	TArray<FDIUpgradeControl> UpControls;
	TArray<FDIUpgradeRig> UpRigs;
	TArray<FDIUpgradeGauge> UpGauges;
	TMap<FName, DeadIronSim::V3> UpPresses;
	TMap<FName, DeadIronSim::V3> UpGenerators;
	std::shared_ptr<DeadIronSim::CabSeat> OwnSeat;
	TMap<FString, FString> UpLacking;
	bool bWorkLampsOn = false;

	// Driving (her driver's own machine).
	FDITruckControls Want;
	FDITruckControls Sent;
	float SendWait = 0.f;
	float ThrottleIn = 0.f, BrakeIn = 0.f, SteerIn = 0.f; // what the keys or the pads ask for
	float ClutchFoot = 0.f;   // (E6) the keyboard's clutch pedal in full pedal mode, moved at a foot's pace (ClutchFrame)
	// (E6, Docs/Clutch.md) The clutch as the player's mode and keys make it, into Want (every frame she is driven).
	void ClutchFrame(float DeltaSeconds);
	bool bCabView = false;
	float ChaseLength = 900.f;
	// Puts the camera in the cab (at her seat's eye, turning with her) or behind her.
	void ApplyView(bool bCab);
	// Each frame in the cab: the look turned with her, the control looked at, the clicks.
	void CabViewFrame();
	// (Her driver's machine) A searchlight that is on turns to where they look: the spot their view's middle
	// falls on, out to 400 m, or that way.
	void SearchAimFrame(APlayerController* PC);
	const DeadIronSim::CabControl* AimedCab = nullptr;
	// Her doors from the seat (Sim/Vehicle/Cab.h CabDoorReach): what the look meets, the click on it.
	FName AimedDoor;
	void CabDoorFrame(APlayerController* PC, bool bTestPress);
	UFUNCTION(Server, Reliable)
	void ServerCabDoor(FName Part);
	// Her seat with her levers where they stand now (each lever's knob and shaft, Sim/Dash/Levers
	// LiveLever), for the pick: AimedCab points into it.
	DeadIronSim::CabSeat LiveSeat;
	bool bCabStarterHeld = false;
	// The mouse's hand in the cab: what it holds, the lever's grip, the drag waiting to be worked in.
	FString GripId;
	DeadIronDash::LeverGrip Lever;
	DeadIronDash::GripTuning GripTune;
	FVector2D GripDrag = FVector2D::ZeroVector;
	int32 GripWinch = 0;
	bool bGripBack = false;   // taken with the back (right) button
	bool bTestGrip = false, bTestGripDown = false, bTestPressNow = false;
	void GripFrame(APlayerController* PC);
	void TakeGrip(const FString& Id, bool bBack);
	void LetGo();
	int32 NotchOf(const FString& Id, int32& Last, int32& Home) const;
	void SetNotch(const FString& Id, int32 Notch);
	void LeverWords(const FString& Id, FString& Fwd, FString& Bk) const;
	// The view from behind: zoomed, and eased back round behind her once left alone (Sim/Dash/CabGrip.h).
	float ChaseZoom = 1.f;
	double LastLookAt = -1e9;
	// Her yaw at the last chase frame, so the look outside turns with her and stays where it was left.
	float ChaseYawWas = 0.f;
	bool bChaseYawKnown = false;
	// The mouse's movement in the last half second: a look only once it adds up to a real turn (a mouse
	// that twitches a count now and then, or a desk knocked, mustn't keep the camera from coming back:
	// build 9's dash test left it 110 degrees round after 10 s).
	double LookWindowAt = -1e9;
	float LookWindow = 0.f;
	int32 MouseLookCount = 0, PadLookCount = 0;
	void MouseLooked(float Amount);
	DeadIronDash::ChaseTuning ChaseTune;
	void ChaseFrame(APlayerController* PC, float Dt);
	// The chase camera's arm stood where it trails her, after she is drawn this frame (Sim/Smooth ChaseLag:
	// the same lag at every frame rate, so she holds still in front of it at speed).
	DeadIronSmooth::ChaseLag ChaseTrail;
	// The camera's feel (Docs/Camera.md): the head on its neck in her cab, the chase view's speed feel, the
	// road's buzz from her springs (their lengths when they last changed, and the time since).
	DeadIronCamera::CabHead CabHead;
	DeadIronCamera::ChaseFeel ChaseFeel;
	DeadIronCamera::RoadBuzz Road;
	TArray<float> FeelSprings;
	float FeelSpringAge = 0.f;
	float FeelSpringSpeed = 0.f;
	float FeelFov = 0.f, FeelEngine = 0.f, FeelShaft = 0.f;
	void CameraFeelFrame(float Dt);
	void FollowChase(float Dt);
	UFUNCTION(Server, Unreliable)
	void ServerSetControls(const FDITruckControls& Controls);
	UFUNCTION(Server, Reliable)
	void ServerLeave();
	void Leave();
	// Her passengers, a slot a seat (null: free). Host-owned, replicated.
	UPROPERTY(Replicated)
	TArray<TObjectPtr<APawn>> Riders;
	// (CabFrame: made on first asking.)
	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> CabFrameComp;
	UFUNCTION(Server, Reliable)
	void ServerChangeSeat();
	void OnChangeSeat();
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastEvents(int32 Events);

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> Mapping;
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UInputAction>> Actions;
	bool bMappingAdded = false;
	TWeakObjectPtr<class ULocalPlayer> MappedFor;
	void MakeInput();
	void MapKeys();   // [front end] the keys, look speeds and stick from Settings (again whenever they change)
	void AddMapping();
	void RemoveMapping();
	UInputAction* Action(const TCHAR* Name) const;

	void OnThrottle(const FInputActionValue& V);
	void OnThrottleOff() { ThrottleIn = 0.f; }
	void OnBrake(const FInputActionValue& V);
	void OnBrakeOff() { BrakeIn = 0.f; }
	void OnSteer(const FInputActionValue& V);
	void OnSteerOff() { SteerIn = 0.f; }
	void OnLook(const FInputActionValue& V);
	void OnPadLook(const FInputActionValue& V);
	void PadControls();   // the controller's buttons and triggers, each frame while driven here
	bool bPadStarterHeld = false;
	void OnHandbrake();
	void OnGearUp();
	void OnGearDown();
	void OnRange();
	void OnFourWD();
	void OnDiffLock();
	void OnMaster();
	void OnStarterOn() { Want.bStarter = true; }
	void OnStarterOff() { Want.bStarter = false; }
	void OnStop();
	void OnHandThrottleUp();
	void OnHandThrottleDown();
	void OnView();
	void OnLeave();
	// (A truck that lands on her side in her first seconds was stood on something: she rights herself.)
	float SpawnAge = 0.f;
	bool bSpawnChecked = false;
	FVector PlacedAt = FVector::ZeroVector;   // (where she first stood, for the log if she goes over)
};
