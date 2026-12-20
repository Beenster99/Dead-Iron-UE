// The ridden motorbike: one rigid body with ray-cast wheels, the slip-based tyre model, an
// engine and gearbox, and a rider who balances it by steering.
//
// [Dead Iron] Brought across from torque-shed-ue (Source/TorqueShedProto/Sim, 18 Dec 2026) for the
// motorbikes plan (Docs/Bikes.md). Changes here are marked [Dead Iron]: the outside body (Chaos does the
// integrating, ExternalBody) and the ground's own grip (RayHit::Grip). Torque Shed's notes follow.
//
// A port of the riding core of the Godot game's scripts/bike.gd (Bike), keeping its names, its
// order of work each tick and its comments' reasoning, so the two can be compared line by line.
// Left out for the prototype: the clutch lever, neutral, Direct bars, heat, weather, fuel,
// burnouts, feet down, towing, stability control and the ghost. The rigid body is integrated
// here (as Godot's Jolt body was) rather than by Chaos, so the riding is the same on any
// machine and can be tested without the engine; the world is seen only through ray casts.
#pragma once

#include "BikeContacts.h"
#include "BikeHeat.h"
#include "BikeSpec.h"
#include <functional>
#include <string>
#include <vector>

namespace TorqueSim
{
struct RayHit
{
	bool Hit = false;
	V3 Position;
	V3 Normal{0, 1, 0};
	int Surface = SURF_GRASS;
	double Lift = 0.0;   // how far the surface there stands proud of what the ray hit (m; - sunk): a patch, a cover
	// [Dead Iron] The ground's own grip there, times the tyre's (Sim/Vehicle/Ground.h ITerrain::GripScale: wet
	// pasture and bracken greasy, heather and rock grippy). 1: as the surface alone says.
	double Grip = 1.0;
};

// [Dead Iron, M1 off-road] What soft ground does to one tyre this step (the game's Bike/DIBikeGround answers it
// from the trucks' own wheel-in-the-mud model, Sim/Ground/MudContact.h, with the knobbly tyre's own bite on each
// ground type, Data/Bikes/dirt.json). In: where and how the tyre meets the ground. Out: what it changes.
struct SoilIn
{
	int Wheel = 0;               // 0 front, 1 rear
	V3 Point;                    // where it touches (world)
	V3 Forward, Side;            // its heading and its side, unit, in the ground's plane
	double VLong = 0, VLat = 0;  // ground speed along and across (m/s)
	double Load = 0;             // what it carries (N)
	double Radius = 0.3, Omega = 0, HalfWidth = 0.05;
	double StaticLoad = 1000;    // what it carries standing (N): the load at which it settles fully into soft ground
	double KappaPeak = 0.1, AlphaPeak = 0.1;   // the tyre's own slip and slip angle at peak grip
	double Dt = 0;
};
struct SoilOut
{
	double Grip = 1.0;           // times the tyre's grip
	double PeakSlip = 1.0;       // times the slip at which grip peaks (loose ground peaks later and holds on)
	double PeakAngle = 1.0;      // and the slip angle
	double Drag = 0.0;           // the mud against the tyre moving: the most it can hold it back (N, along; half across)
	double Churn = 0.0;          // the work of turning the wheel in mud (N m, against its spin)
	double Hold = 0.0;           // a rut's walls pushing it toward the deeper side (N, along Side)
	double Sink = 0.0;           // how far it stands down in the ground now (m)
	double Soft = 0.0;           // how soft the ground is under it, 0 firm .. 1 bog (its mud's throw: the roost)
};
using SoilFn = std::function<void(const SoilIn& In, SoilOut& Out)>;

// [Dead Iron, M1] The water at (x, z) (Sim/Water/Water.h IWater): false where there is none.
struct WaterHit
{
	double Surface = 0.0, Depth = 0.0;
	V3 Current;                  // m/s, world
};
using WaterFn = std::function<bool(double X, double Z, WaterHit& Out)>;

// Casts a ray in the simulation's world frame: from, to. Set by the game (Unreal line traces) or a test.
using RayFn = std::function<RayHit(const V3& From, const V3& To)>;

// A cattle grid across the road: steel bars standing a little proud of the tarmac. The wheels ride
// up onto it (a jolt) and over the bars (a fine ripple), on less grip than tarmac.
struct CattleGrid
{
	V3 Centre;                  // on the road's centre line, sim frame
	V3 Along{0, 0, -1};         // the road's direction there, level
	double HalfLength = 1.15;   // along the road
	double HalfWidth = 2.65;    // across it
	double Pitch = 0.16;        // bar spacing
	double Proud = 0.025;       // how far the bar tops stand above the road
};

struct Wheel
{
	bool IsFront = false;
	V3 Mount;
	double Radius = 0.3, Travel = 0.12, Spring = 30000, Bump = 2000, Rebound = 3000, Inertia = 0.7;
	double Prog = 0.2, Preload = 0.008, Knee = 1.0;
	double Omega = 0.0, Spin = 0.0, Compression = 0.0, Load = 0.0, Raw = 0.0;
	bool Contact = false, HasContact = false;
	double DriveTorque = 0.0, BrakeTorque = 0.0, BrakeUsed = 0.0, Slip = 0.0;
	int Surf = SURF_TARMAC;
	double Kappa = 0.0, Alpha = 0.0, Sy = 0.0, Camber = 0.0, GripUsed = 0.0, Mu = 0.0, FSide = 0.0, REff = 0.3;
	double SlipShare = 1.0;
	double GroundGrip = 1.0;   // [Dead Iron] the ground's own grip under it (RayHit::Grip)
	double Sink = 0.0;         // [Dead Iron, M1] how far it is down in soft ground (SoilOut::Sink)
	double PeakNow = 0.0;      // [Dead Iron, M1] the slip at which it grips best on this ground (0: the tyre's own)
	double Wading = 0.0;       // [Dead Iron, M1] water over its foot (m)
	double Soft = 0.0;         // [Dead Iron, M1] the ground's softness under it (SoilOut::Soft), for its thrown mud
	double PSlip = 0.0, PRoll = 0.0;   // W: the tyre's work sliding over the road, and flexing as it rolls (heat)
	bool Eased = false;
	V3 Force, FLat, LongDir{0, 0, -1}, ContactLocal, NormalLocal{0, 1, 0}, ContactPos, Normal{0, 1, 0};
	V3 Axle;
	V3 Centre;                  // the axle now, body space (for drawing the wheel)
	double Rx = 0.0, Ry = 0.0, FSusp = 0.0;
	bool Bottomed = false;
};

class BikeSim
{
public:
	static constexpr double G = 9.81;

	BikeSpec Build;
	RayFn Ray;
	// [Dead Iron, M1] Soft ground and water; none, firm dry ground as Torque Shed's.
	SoilFn Soil;
	WaterFn Water;
	// [Dead Iron, M1] Standing on the pegs (the rider's toggle): the rider's weight goes through the pegs, low,
	// and their legs soak the bumps (the rider's mass rides on them as a spring), at the cost of a little reach.
	bool Standing = false;
	double RiderBob = 0.0, RiderBobVel = 0.0;   // the rider's body up and down on its legs, m (0: settled)
	// [Dead Iron, M1] Water in the airbox: the engine has drowned (stops; won't start until the bike is fetched
	// home, Place). IntakeHeight: the airbox's mouth, m above the axles' line in the body frame (ride.json).
	bool Drowned = false;
	double IntakeHeight = 0.55;
	V3 WaterForce;   // the water's push on the bike this step (N, world: tests)
	std::vector<CattleGrid> Grids;
	// Walls, props and other riders' bikes (BikeContacts.h), set by the game; none, the bike only meets
	// the ground. The bike's probe spheres (frame, wheel bumpers, rider) are kept out of them.
	const ContactWorld* Contacts = nullptr;

	// Rider inputs.
	double Throttle = 0.0;
	double FrontBrake = 0.0, RearBrake = 0.0;
	double LeanInput = 0.0;     // -1 lean left .. 1 lean right
	double BodyShift = 0.0;     // -1 weight back .. 1 forward
	double Assist = 0.5;        // Riding realism: 0 full sim .. 1 easy
	bool AutoShift = true;

	// The air the bike rides through: the wind's velocity, m/s in world axes (the game sets it from
	// the weather, gusts and all; still air by default). The drag works on the bike's speed through
	// that air, so a headwind holds it back and a tailwind helps, and a crosswind leans on the bike
	// and rider's side, which catches about half as much again as their front (SIDE_AREA).
	V3 Wind;
	static constexpr double SIDE_AREA = 1.5;
	V3 WindForce;   // the crosswind's extra push on the side this step, N (tests, telemetry)

	// The engine and the clutch. Gear 0 is neutral (NEUTRAL). ClutchIn: the rider holding the lever
	// (the engine spins free of the box in any gear); Clutch how far it's in now, 0..1. EngineOn off
	// lets it roll with no drive and the revs fall to nothing. FuelLitres: the petrol in the tank
	// (the game keeps it; at 0 the engine can't start). EngineKw: the power it's making now, and
	// Overrun the throttle shut in gear above tickover (for the fuel it burns).
	static constexpr int NEUTRAL = 0;
	bool ClutchIn = false;
	double Clutch = 0.0;
	bool EngineOn = true;
	double FuelLitres = 15.0;
	double EngineKw = 0.0;
	bool Overrun = false;
	// The tyres', brakes' and engine's temperatures and what they do (BikeHeat). Setup warms it
	// through; the game cools it to the shed's temperature as a ride starts (Heat.Soak) and sets its
	// air, road and wetness.
	BikeHeat Heat;
	// 0..1, how hard the back tyre's spinning on the spot (a burnout); seconds of full burnout since
	// the game last took them (they wear the back tyre); how far it has spun the bike round (rad,
	// + left). Paddling: walking the bike backwards with the rider's feet.
	double Burnout = 0.0, BurnoutTime = 0.0, DonutTurn = 0.0;
	bool Paddling = false;
	// [build 167] Stopped with the rider's feet planted, holding the bike still (FEET_HOLD_SPEED); and how
	// many times the engine has stalled (pulling away or stopping in too tall a gear, the clutch out).
	bool FeetHeld = false;
	int Stalls = 0;

	// Rigid body state (world: +Y up). Position is the body origin (axle height, mid wheelbase).
	V3 Position;
	M3 Basis;
	V3 LinearVelocity, AngularVelocity;
	V3 CenterOfMass;            // body space

	// Read by the camera, sound and HUD.
	int Gear = 1;
	double Rpm = 1000.0;
	double Steer = 0.0, SteerVel = 0.0, BarTorque = 0.0;
	double Speed = 0.0, LeanAngle = 0.0, LeanRate = 0.0, PitchAngle = 0.0, RoadPitch = 0.0;
	double TrailNow = 0.1, TrailSeen = 0.1, RakeNow = 0.4, Dive = 0.0, TrailSprings = 0.1, Wobble = 0.0;
	bool IsCrashed = false;
	// The last knock (for sound, the HUD and the tests): how hard (m/s into what was hit), whether it
	// was another bike, and a count that goes up with each new one. KnockedOff: the last crash was a
	// hit (the rider struck something, or the bike went into something hard), not a fall.
	double LastHitSpeed = 0.0;
	bool LastHitBike = false, KnockedOff = false;
	// [Dead Iron, M2] Jumps: how long both wheels have been off the ground (s), and the last landing's speed into the
	// ground (m/s along its normal) and slip (rad between where the bike points and where it's going). LandedOff: the
	// last crash was a landing too hard or too sideways to ride out.
	double AirTime = 0.0, LastLandInto = 0.0, LastLandSlip = 0.0;
	bool LandedOff = false;
	int HitCount = 0;
	// How far the bike's lowest part (tyres, bars, pegs, covers...) is above the ground, m; negative
	// is into it. For tests and checks.
	double GroundGap();
	// How much of the throttle the rider's wrist or traction control lets through (1 all of it), and
	// the throttle as the wrist has rolled it: for the HUD's traction light and the tests.
	double TractionNow() const { return Traction; }
	double ThrottleNow() const { return ThrottleEff; }
	double CrashTimer = 0.0;
	// Respawn protection (Torque Shed's BikeGhost): for GHOST_TIME seconds after a respawn the bike
	// passes through other bikes and nothing it touches throws the rider off (it still rides the ground
	// and stops at walls). Coming off by itself ends it.
	static constexpr double GHOST_TIME = 5.0;
	static constexpr double GHOST_FADE = 1.5;   // the look fades back to solid over the ghost's last 1.5 s
	double GhostLeft = 0.0;
	void StartGhost(double Seconds = GHOST_TIME) { GhostLeft = Seconds; }
	bool IsGhost() const { return GhostLeft > 0.0; }
	// How strongly the ghost's "matrix" look shows now (0 solid, 1 full): full for the ghost's first
	// GHOST_TIME - GHOST_FADE seconds, then fading smoothly back to solid. Never flickers.
	double GhostLook() const;
	Wheel Wheels[2];

	// [Dead Iron] An outside body (Unreal's Chaos: Bike/DIBikePhysics). The game owns the rigid body: before each
	// Step it gives the body's pose and velocities (SetBody); Step works everything out as before (wheels, tyres,
	// engine, steering, the rider's balance, the crash check) but leaves the integrating to the body, putting the
	// step's push in BodyForce (N, world; gravity left out, the body has its own) and BodyTorque (N m, world, about
	// BodyCom). Walls, trucks and other bikes are the body's own collisions then (ResolveContacts is skipped), and
	// once the rider is off (IsCrashed) Step pushes nothing: the body falls, slides and tumbles by itself.
	bool ExternalBody = false;
	V3 BodyForce, BodyTorque;
	// Where the outside body's centre of mass sits, body space (fixed: the rider's shifts are worked in as torque).
	V3 BodyCom() const { return BaseCom; }
	// The body's centre of mass (world), its turn (the bike's axes in the world), the velocity of that centre and
	// the body's angular velocity (rad/s, world).
	void SetBody(const V3& ComPos, const M3& Rot, const V3& ComVel, const V3& AngVel);

	void Setup(const BikeSpec& Spec);
	// Upright on the ground at `Pos` (world), heading `Heading` radians (0 = -Z, + turning left as Godot's yaw).
	void Place(const V3& Pos, double Heading);
	void Step(double Delta);
	// The rider's foot on the lever (with AutoShift off): one gear up or down. False at the end of the box.
	// One click: up from first finds neutral at a walking pace or slower (as down from second does),
	// neutral goes to second (up) or first (down). False at the end of the box.
	bool ShiftUp();
	bool ShiftDown();
	// The key: the starter cranks for a moment (longer the harder it struggles, 0..1: worn plugs, a
	// tired engine, frost), then it fires. Says why it won't ("" when it's cranking). And off.
	std::string StartEngine(double Struggle = 0.0);
	void StopEngine();
	bool IsStarting() const { return Starting > 0.0; }

	V3 BodyToWorld(const V3& P) const { return Position + Basis * P; }
	// This bike as other riders' bikes meet it (ContactWorld::Capsules): the bike low, rear tyre to
	// front, and the rider from the saddle to the shoulders, moving with it. A fallen bike lies along
	// the ground, so the same capsules follow it down.
	void AsCapsules(std::vector<ContactCapsule>& Out) const;
	V3 WorldToBody(const V3& P) const { return Basis.Transposed() * (P - Position); }

private:
	// Accumulated for the step, as RigidBody3D.apply_force / apply_torque.
	V3 Force, Torque;
	void ApplyForce(const V3& F, const V3& Offset);   // offset from the body origin, world
	void ApplyTorque(const V3& T) { Torque += T; }
	void ApplyCentralForce(const V3& F) { Force += F; }
	void Integrate(double Delta);
	V3 InvInertiaWorld(const V3& T) const;

	void MeasureAttitude();
	void MeasureGeometry(double Delta);
	double TargetLean() const;
	double TightTurn(double V) const;
	double LockTurn(double V) const;
	double LeanForInput(double X) const;
	double GripLean() const;
	double TyreLean() const;
	double Crown() const;
	double BalanceLean(double Lean) const;
	double MaxSteer() const;
	void UpdateSteering(double Delta);
	double BarStrength(double V) const;
	static double Fast(double V);
	double FrontCarriedTorque(double Delta);
	double FrontSelfTorque();
	V3 FrontGyro() const;
	void ApplyWheelGyro();
	double FrontStiffness(double V, bool Live = true) const;
	void UpdateEngine(double Delta);
	double AutoUpRpm(double Load) const;
	double AutoFloorRpm(double Load) const;
	void Select(int NewGear);
	int GearForSpeed() const;
	double WheelieTarget() const;
	void WheelForces(Wheel& W, double Delta);
	static double SolveSpin(double Omega0, double VLong, double Vden, double R, double Kp, double Sy, double FPeak,
		double IDt, const TyreParams& Tp);
	double BrakeCare(bool IsFront) const;
	void ApplyAero();
	void ApplyWater(double Delta);
	void ApplyStance(double Delta);
	void ApplyRiderBalance(double Delta);
	void UpdateFeet(double Delta);
	void ApplyDonut(double Delta);
	void ApplyFeet();
	void CheckCrash();
	void CheckLanding(double Delta);
	void StepCrashed(double Delta);   // off: falls, slides and tumbles on the ground
	struct Probe
	{
		V3 Local;
		double Radius = 0.2;
		bool Rider = false;
	};
	std::vector<Probe> Probes;
	std::vector<ContactHit> Hits;
	double SinceHit = 1.0;
	void ResolveContacts(double Delta);
	std::vector<V3> CrashPts;
	std::vector<RayHit> CrashGround;
	double Steadiness() const { return Lerp(0.45, 1.0, Assist); }

	V3 BaseCom;
	V3 SteerAxis{0, 1, 0}, SteerPivot, OffsetArm;
	double SteerAim = 0.0, SteerSlow = 0.0, LeanI = 0.0, Hang = 0.0, RateSlow = 0.0, RateQuick = 0.0, Trim = 0.0;
	V3 PrevW, PrevV;
	bool HavePrev = false;
	double Seen[4] = {0, 0, 0, 0};
	double Starting = 0.0, StoppedBrake = 0.0;
	double CrankShare = 1.0;   // (M8) of CRANK_RPM this start turns at
	V3 BurnoutAt, FeetAt;
	double StandUpV = 0.0, StandAccel = 0.0;   // [Dead Iron, M1] the bike's speed up its own axis last step, and its rise (ApplyStance)
	bool StandHave = false;
	double ClutchKick = 0.0;   // engine N m from the flywheel as the clutch bites on high revs (a clutch-up)
	double ShiftTimer = 0.0, SinceShift = 0.0, Traction = 1.0, ShiftFromRpm = 0.0, ThrottleEff = 0.0, ShiftLoad = 0.0;
};
} // namespace TorqueSim
