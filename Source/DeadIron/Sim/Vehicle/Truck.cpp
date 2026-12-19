// The truck as a vehicle: Dead Iron src/sim/vehicle.ts (kitOf, wheelMounts, newTruck, stepTruck),
// ported line by line. The comments keep Dead Iron's: they say what is modelled and why. Where a
// piece of stepTruck is not ported yet the place is marked "(Not ported: ...)" and the code is
// what Dead Iron does when that piece is absent.
#include "Truck.h"

#include "Ground/MudContact.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#include "EngineModel.h"
#include "RunningGear.h"
#include "Bench/Tyres.h"

namespace DeadIronSim
{
// (Named, not anonymous: Unreal builds several .cpp files as one, and anonymous namespaces would meet.)
namespace TruckDetail
{
// Dead Iron's Infinity, as a finite number: the game may be built with fast floating point, which may assume no infinities.
constexpr double Unbounded = 1e300;
constexpr double G = 9.81;
// How long a tyre's patch on the ground is, as a share of its radius (for comparing bearings).
constexpr double TyrePatch = 0.7;
// (Six on a truck; a tracked vehicle's road wheels, up to sixteen.)
constexpr int MaxWheels = 16;

const char* const WheelSlots[6] = {"wheel0", "wheel1", "wheel2", "wheel3", "wheel4", "wheel5"};
// A wheel's slot in the catalogue (a tracked vehicle's road wheels are no slots: an empty name, never gone).
const char* WheelSlot(const VehicleSpec& T, int i) { return !T.Tracked && i < 6 ? WheelSlots[i] : ""; }
// How much of a track's share of ground a bare road wheel bears on (its own narrow rim against the track's plates under it).
constexpr double BareWheel = 0.25;

// JavaScript's Math.round for the positive numbers it is used on here.
double JsRound(double V) { return std::floor(V + 0.5); }

// What the step works out for a wheel on the ground (Dead Iron's Contact).
struct Contact
{
	bool On = false;
	V3 Point, N, F, S;
	double Vx = 0, Vy = 0, Load = 0, Mu = 0, SlipPeak = 0, AnglePeak = 0;
	Coupling* Tyre = nullptr;
	double Rut = 0, Plough = 0, Pit = 0, Soft = 0;
	int Board = -1; // the plank this wheel stands on (IBoards), or -1
	double Gap = 0; // and how far the ground is below that plank's underside there
	// (A physics engine's wheel probe, ExternalBody: the face it found, and whether that is a made
	// thing (a deck, a ramp, another truck: hard, never dug) rather than the ground.)
	bool Probed = false, Made = false;
	V3 HitN;
};

// The road wheels' angles for a steering position (-1..1): the inner wheel turns more, so both roll round one centre.
void SteerAngles(const VehicleSpec& T, double Wheelbase, double Steer, double& L, double& R)
{
	const double Max = (T.Steering.MaxDeg * Pi) / 180;
	const double Inner = std::fabs(Steer) * Max;
	if (Inner < 1e-4)
	{
		L = R = 0;
		return;
	}
	const double Half = T.Front.HalfTrack;
	// The turn's centre is `radius` from the inner front wheel, measured along the rear axle's line.
	const double Radius = Wheelbase / std::tan(Inner);
	const double Outer = std::atan(Wheelbase / (Radius + 2 * Half));
	// Positive is to her right: turning right, the right wheel is the inner one.
	if (Steer > 0)
	{
		L = Outer;
		R = Inner;
	}
	else
	{
		L = -Inner;
		R = -Outer;
	}
}

// The share of the handbrake's hold at a pull: none over the first of its travel, full from `brakes.bite[1]`.
double HandBite(double Pull, double A, double B) { return Clamp((Pull - A) / (B - A), 0, 1); }

// The step's running sums (Dead Iron's module scratch: force and torque on the chassis).
struct Body
{
	V3 Pos, Vel, AngVel;
	Quat Rot;
	V3 Force, Torque;
	// Adds a force at a world point to the totals on the chassis.
	void Push(const V3& F, const V3& At)
	{
		Force += F;
		Torque += (At - Pos).Cross(F);
	}
	// The velocity of a point fixed to the chassis (world).
	V3 PointVelocity(const V3& At) const { return -((At - Pos).Cross(AngVel)) + Vel; }
};
} // namespace TruckDetail
using namespace TruckDetail;

// ---- a tracked vehicle's levers (Dead Iron simulation.ts, the `steer`, `leverL`, `leverR` intents) ----

void SteerTracked(TruckState& t, double Steer)
{
	t.Steer = Clamp(Steer, -1, 1);
	if (t.Spec && t.Spec->Tracked)
	{
		t.Levers[0] = std::fmax(0.0, -t.Steer);
		t.Levers[1] = std::fmax(0.0, t.Steer);
	}
}

void PullLever(TruckState& t, int Side, double Pull)
{
	if (!t.Spec || !t.Spec->Tracked || Side < 0 || Side > 1) return;
	t.Levers[Side] = Clamp(Pull, 0, 1);
	t.Steer = t.Levers[1] - t.Levers[0];
}

void SteerFromControls(TruckState& t, double Steer, double LeverL, double LeverR)
{
	if (t.Spec && t.Spec->Tracked && (LeverL > 0 || LeverR > 0))
	{
		PullLever(t, 0, LeverL);
		PullLever(t, 1, LeverR);
	}
	else SteerTracked(t, Steer);
}

// ---- parts and faults (Dead Iron sim/catalogue.ts) ----

bool TruckState::IsGone(const char* Slot) const
{
	for (const std::string& G0 : Gone)
		if (G0 == Slot) return true;
	return false;
}

const FittedPart* TruckState::FitIn(const char* Slot) const
{
	for (const FittedPart& P : Fit)
		if (P.Slot == Slot) return &P;
	return nullptr;
}

double TruckState::FaultIn(const char* Slot, const char* Fault) const
{
	// (Her own parts, not listed in `Fit`, have nothing wrong with them.)
	if (Fit.empty() || IsGone(Slot)) return 0;
	const FittedPart* P = FitIn(Slot);
	if (!P) return 0;
	for (const FittedPart::Fault& F : P->Faults)
		if (F.Name == Fault) return F.Amount;
	return 0;
}

void TruckState::SetFault(const char* Slot, const char* Fault, double Amount)
{
	if (IsGone(Slot)) return;
	FittedPart* P = const_cast<FittedPart*>(FitIn(Slot));
	if (!P)
	{
		Fit.push_back({Slot, OwnWear, {}});
		P = &Fit.back();
	}
	for (FittedPart::Fault& F : P->Faults)
		if (F.Name == Fault)
		{
			F.Amount = Amount;
			return;
		}
	P->Faults.push_back({Fault, Amount});
}

double TruckState::PartWear(const char* Slot) const
{
	const FittedPart* P = FitIn(Slot);
	return P ? P->Wear : OwnWear;
}

bool TruckState::IsLoosened(const char* Place) const
{
	for (const std::string& L : Loosened)
		if (L == Place) return true;
	return false;
}

FittedPart TruckState::TakePart(const char* Slot)
{
	for (size_t i = 0; i < Fit.size(); i++)
		if (Fit[i].Slot == Slot)
		{
			FittedPart P = Fit[i];
			Fit.erase(Fit.begin() + long(i));
			return P;
		}
	return {Slot, OwnWear, {}};
}

void TruckState::PutPart(const FittedPart& P)
{
	for (size_t i = 0; i < Fit.size(); i++)
		if (Fit[i].Slot == P.Slot)
		{
			Fit[i] = P;
			return;
		}
	Fit.push_back(P);
}

// ---- the kind's kit (kitOf, wheelMounts) ----

TruckSim::TruckSim(const VehicleSpec& Spec, const SimWorld& World) : T(Spec), W(World)
{
	K.R = T.Wheel.Radius;
	K.Wheelbase = T.Rear.Z - T.Front.Z;
	K.Com = T.Com;
	const auto& TR = T.Track;
	K.Quarter = (T.Mass * G) / (T.Tracked ? double(TR.Stations.size() * 2) : T.HasRear2 ? 6 : 4);
	// Ground pressure: load over the tyre's footprint, which goes as its width times its radius.
	// (A track bears along its whole run: a road wheel's share of ground is the track's width times
	// the wheels' pitch, against a tyre's patch about `TyrePatch` of its radius long.)
	const double Pitch = T.Tracked ? (TR.Stations.back() - TR.Stations.front()) / double(TR.Stations.size() - 1) : 0;
	K.Bearing = ((W.BearingRefMass * G) / 4) * ((T.Tracked ? TR.Width * Pitch : T.Wheel.Width * T.Wheel.Radius * TyrePatch) / (W.BearingRefWheelWidth * W.BearingRefWheelRadius * TyrePatch));

	if (T.Tracked)
	{
		// Where a tracked vehicle's road wheels' springs are mounted (Dead Iron trackMounts): one for
		// each road wheel, left then right, from the front one back, every spring the same (her rear
		// one); the heights worked out so that she stands level: her weight shared equally among the
		// stations, tilted by just enough along her to balance about her centre of mass.
		const auto& Su = T.Suspension;
		const double n = double(TR.Stations.size());
		double Mid = 0;
		for (double Z : TR.Stations) Mid = Mid + Z;
		Mid = Mid / n;
		double Spread = 0;
		for (double Z : TR.Stations) Spread = Spread + (Z - Mid) * (Z - Mid);
		// load(z) = W/2n x (1 + a (z - mid)), with the moment about the centre of mass nothing.
		const double a = (-n * (Mid - T.Com.z)) / Spread;
		for (double Z : TR.Stations)
		{
			const double Load = ((T.Mass * G) / (2 * n)) * (1 + a * (Z - Mid));
			const double Length = Su.MaxLength - Su.Lift - Load / Su.Rear.Stiffness;
			for (int Side : {-1, 1}) K.Mounts.push_back({V3(Side * TR.HalfTrack, T.Wheel.Radius + Length, Z) - K.Com, false, Su.Rear.Stiffness, Su.Rear.Damping});
		}
	}
	else
	// Where the springs are mounted: at rest on firm level ground she sits level with each axle
	// one wheel radius up, each spring squashed by its share of her weight. The rear of a
	// six-wheeler is a bogie of two axles sharing its load equally.
	{
		const auto& Su = T.Suspension;
		std::vector<const AxleSpec*> Rears{&T.Rear};
		if (T.HasRear2) Rears.push_back(&T.Rear2);
		double Bogie = 0;
		for (const AxleSpec* A : Rears) Bogie = Bogie + A->Z;
		Bogie = Bogie / double(Rears.size());
		const double FrontShare = (Bogie - T.Com.z) / (Bogie - T.Front.Z);
		std::vector<const AxleSpec*> All{&T.Front};
		for (const AxleSpec* A : Rears) All.push_back(A);
		for (const AxleSpec* A : All)
		{
			const bool Front = A == &T.Front;
			const SpringSpec& Spring = Front ? Su.Front : Su.Rear;
			const double Load = (T.Mass * G * (Front ? FrontShare : (1 - FrontShare) / double(Rears.size()))) / 2;
			// (Lift blocks leave her mounts where they were: she stands higher on them.)
			const double Length = Su.MaxLength - Su.Lift - Load / Spring.Stiffness;
			for (int Side : {-1, 1})
				K.Mounts.push_back({V3(Side * A->HalfTrack, K.R + Length, A->Z) - K.Com, Front, Spring.Stiffness, Spring.Damping, Length - Spring.SecondFrom, Spring.Second, Spring.AntiRoll, Spring.AntiRollDamping});
		}
	}

	// Her body's touching points, and the rub points round her bumpers and sides that posts and trees stop.
	// (Her soft shell is not ported: these are her rigid points, as Dead Iron uses while it sleeps.)
	for (const V3& P : T.Body.Points) K.BodyPoints.push_back(P - K.Com);
	for (double Z : {T.Body.RubEnds0, T.Body.RubEnds1})
		for (double X : {-1.0, -0.5, 0.0, 0.5, 1.0}) K.BumperPoints.push_back(V3(X * T.Body.RubHalf, T.Body.RubY, Z) - K.Com);
	const int Along = int(std::fmax(2.0, JsRound(T.Body.RubLength / 1.1)));
	for (double X : {-T.Body.RubSides, T.Body.RubSides})
		for (int i = -Along; i <= Along; i++) K.BumperPoints.push_back(V3(X, T.Body.RubY, T.Body.RubMid + (double(i) / Along) * T.Body.RubLength) - K.Com);

	// (W2) Her body's points for the water: 2 across x 3 along x 3 up, between her bumpers' ends
	// (Dead Iron hullOf, CONFIG truck.water); her engine's air intake and her snorkel's head.
	{
		const auto& Wa = T.Water;
		const double Slab = (Wa.Top - Wa.Bottom) / 3;
		for (int l = 0; l < 3; l++)
			for (int a = 0; a < 3; a++)
				for (double X : {-T.Body.RubHalf * 0.8, T.Body.RubHalf * 0.8})
					K.Hull.push_back(V3(X, Wa.Bottom + Slab * (l + 0.5), T.Body.RubEnds0 + ((T.Body.RubEnds1 - T.Body.RubEnds0) * (a + 0.5)) / 3) - K.Com);
		K.HullLift = (Wa.Float * T.Mass * G) / double(K.Hull.size());
		K.HullSlab = Slab;
		K.Intake = T.Intake - K.Com;
		K.HasSnorkel = T.HasSnorkel;
		K.Snorkel = T.SnorkelHead - K.Com;
	}
}

double TruckSim::RestLengthOf(size_t i) const
{
	// (A road wheel under a track: its own spring's length at rest, Dead Iron newTruck.)
	if (T.Tracked && i < K.Mounts.size()) return K.Mounts[i].P.y + K.Com.y - K.R + T.Suspension.Lift;
	return RestLength(i < K.Mounts.size() ? K.Mounts[i].Front : false);
}

double TruckSim::RestLength(bool Front) const
{
	const TruckKit::Mount& M = K.Mounts[Front ? 0 : 2];
	return M.P.y + K.Com.y - K.R + T.Suspension.Lift;
}

double TruckSim::OverallRatio(int Gear, int Range) const
{
	const auto& Gb = T.Gearbox;
	const int i = Gear + 1;
	const double g = i >= 0 && i < int(Gb.Gears.size()) ? Gb.Gears[size_t(i)] : 0;
	return g * (Range >= 1 ? 1 : Gb.LowRange) * Gb.Axle;
}

double TruckSim::FullTorque(double Rpm) const { return FullTorqueOf(T, Rpm); }

V3 TruckSim::DesignToWorld(const TruckState& S, const V3& P) const { return (P - K.Com).Rotated(S.Rot) + S.Pos; }

void TruckSim::AsPosts(const TruckState& S, std::vector<Obstacle>& Out) const
{
	for (double Z : T.Body.Posts)
	{
		const V3 p = DesignToWorld(S, V3(0, 1, Z));
		Out.push_back({p.x, p.z, T.Body.PostRadius});
	}
}

TruckState TruckSim::NewTruck(const std::string& Id, double X, double Z, double Yaw, const ITerrain& Ground) const
{
	TruckState t;
	t.Spec = &T;
	t.Id = Id;
	// Her heading (a roll about her own length is for a truck found on her side: not here).
	const Quat Q = Quat::Mul(Quat::FromAxisAngle(V3(0, 1, 0), Yaw), Quat::FromAxisAngle(V3(0, 0, 1), -0.0));
	t.Rot = Q;
	t.Pos = V3(X, Ground.Height(X, Z) + K.Com.y + std::fabs(std::sin(0.0)) * 0.25, Z);
	// What she runs on, sound (Dead Iron newSystems 'healthy').
	SystemsState& s = t.Systems;
	s.Charge = 1;
	s.Health = 1;
	s.Volts = T.Electrics.RestVolts1;
	s.Tank = T.FuelSystem.Start;
	s.Primed = 1;
	s.OilLevel = 0.9;
	s.Coolant = 1;
	s.Temp = T.Cooling.Ambient;
	s.OilTemp = s.Temp;
	s.Volts = RestVolts(T, s);
	t.OwnWear = W.OwnWear;
	for (size_t i = 0; i < K.Mounts.size(); i++)
	{
		WheelState Wh;
		Wh.Length = RestLengthOf(i);
		Wh.Load = K.Quarter;
		t.Wheels.push_back(Wh);
	}
	t.Scrape.resize(K.BodyPoints.size() + 2 * K.Mounts.size());
	// (Her snorkel is an add-on: no truck has one as she comes, Dead Iron goneAtStart. Bolted on, it is taken off this list.)
	if (T.HasSnorkel) t.Gone.push_back("snorkel");
	return t;
}

void TruckSim::Right(TruckState& t, const ITerrain& Ground) const
{
	// Her heading from her nose (design -z), or from her right side when she stands on her nose or tail.
	const V3 F = V3(0, 0, -1).Rotated(t.Rot), Rt = V3(1, 0, 0).Rotated(t.Rot);
	const double Yaw = (F.x * F.x + F.z * F.z > 0.04) ? std::atan2(-F.x, -F.z) : std::atan2(-Rt.z, Rt.x);
	const Quat Level = Quat::FromAxisAngle(V3(0, 1, 0), Yaw);
	// Stood with the ground's slope under her wheels, not level: on a hillside a long truck stood level has its
	// uphill end in the ground, and a physics engine throws her out of it (8 Dec: the Carrier, righted on a 20
	// degree bank, went straight back over). The slope is a plane fitted to the ground under her wheels.
	double Sx = 0, Sz = 0, Sh = 0, Sxx = 0, Szz = 0, Sxz = 0, Sxh = 0, Szh = 0;
	int Np = 0;
	for (const TruckKit::Mount& m : K.Mounts)
	{
		const V3 Wp = m.P.Rotated(Level);
		const double h = Ground.Height(t.Pos.x + Wp.x, t.Pos.z + Wp.z);
		Sx += Wp.x; Sz += Wp.z; Sh += h; Sxx += Wp.x * Wp.x; Szz += Wp.z * Wp.z; Sxz += Wp.x * Wp.z; Sxh += Wp.x * h; Szh += Wp.z * h;
		Np++;
	}
	V3 Normal(0, 1, 0);
	if (Np >= 3)
	{
		// Least squares h = a + b x + c z, about her centre.
		const double Mx = Sx / Np, Mz = Sz / Np, Mh = Sh / Np;
		const double Cxx = Sxx / Np - Mx * Mx, Czz = Szz / Np - Mz * Mz, Cxz = Sxz / Np - Mx * Mz;
		const double Cxh = Sxh / Np - Mx * Mh, Czh = Szh / Np - Mz * Mh;
		const double Det = Cxx * Czz - Cxz * Cxz;
		if (std::fabs(Det) > 1e-9)
		{
			const double b = (Cxh * Czz - Czh * Cxz) / Det, c = (Czh * Cxx - Cxh * Cxz) / Det;
			Normal = V3(-b, 1, -c).Normalized();
		}
	}
	// (No steeper than 30 degrees: past that she would only roll off again, and slides down it instead.)
	const double MaxTilt = 30.0 * 3.14159265358979 / 180.0;
	double Tilt = std::acos(std::max(-1.0, std::min(1.0, Normal.y)));
	V3 Axis = V3(0, 1, 0).Cross(Normal);
	const Quat Slope = (Axis.Length() > 1e-6) ? Quat::FromAxisAngle(Axis.Normalized(), std::min(Tilt, MaxTilt)) : Quat();
	t.Rot = Quat::Mul(Slope, Level).Normalized();
	// High enough that no wheel at its rest length and no point of her body is in the ground (10 cm clear).
	t.Pos.y = Ground.Height(t.Pos.x, t.Pos.z) + K.Com.y + 0.1;
	const V3 Up = V3(0, 1, 0).Rotated(t.Rot);
	double Lift = 0;
	for (size_t i = 0; i < K.Mounts.size(); i++)
	{
		const V3 Foot = K.Mounts[i].P.Rotated(t.Rot) + t.Pos - Up * (RestLengthOf(i) + K.R);
		Lift = std::max(Lift, Ground.Height(Foot.x, Foot.z) + 0.1 - Foot.y);
	}
	for (const V3& P : K.BodyPoints)
	{
		const V3 Wp = P.Rotated(t.Rot) + t.Pos;
		Lift = std::max(Lift, Ground.Height(Wp.x, Wp.z) + 0.1 - Wp.y);
	}
	t.Pos.y += Lift;
	t.Vel = V3();
	t.AngVel = V3();
	t.Speed = 0;
	t.SteerActual = 0;
	for (size_t i = 0; i < t.Wheels.size() && i < K.Mounts.size(); i++)
	{
		t.Wheels[i].Length = RestLengthOf(i);
		t.Wheels[i].Omega = 0;
	}
	for (TruckState::Spot& Sp : t.Scrape) Sp.Set = false;
}

double TruckSim::Lean(const TruckState& t)
{
	const double Up = V3(0, 1, 0).Rotated(t.Rot).y;
	return std::acos(std::max(-1.0, std::min(1.0, Up)));
}

// A tracked vehicle's tracks coming off and going back on (Dead Iron stepTracks, run 4, H2):
//  - a track left SLACK and scrubbed sideways (a turn on the spot, a hard turn) for `ThrowTime` is
//    THROWN: it rides off its sprocket;
//  - a thrown track with its tensioner slack goes back on as her sprocket turns slowly with the
//    steering near the middle: its teeth take the track up, `WalkOn` m of it.
// `SprocketL`, `SprocketR`: each sprocket's speed (rad/s).
void TruckSim::StepTracks(TruckState& t, double SprocketL, double SprocketR, double dt) const
{
	const auto& TR = T.Track;
	const double Sprocket[2] = {SprocketL, SprocketR};
	for (int s = 0; s < 2; s++)
	{
		const char* Slot = s ? "trackR" : "trackL";
		if (!t.Slack[s])
		{
			t.SlackScrub[s] = 0;
			continue;
		}
		const double Thrown = t.FaultIn(Slot, "thrown");
		const double v = std::fabs(Sprocket[s]) * K.R;
		if (Thrown > 0)
		{
			if (t.FaultIn(Slot, "broken") > 0) continue;
			if (v > 0.02 && v < TR.WalkSpeed && std::fabs(t.SteerActual) < TR.WalkSteer)
			{
				const double Left = std::fmax(0.0, Thrown - (v * dt) / TR.WalkOn);
				t.SetFault(Slot, "thrown", Left);
				if (Left == 0) t.Events |= EvClunk;
			}
			continue;
		}
		// On, but slack: how hard is it scrubbing? (Her ends' sideways speed, as she turns.)
		const double Scrub = std::fabs(t.AngVel.y) * std::fabs(TR.Stations[0]);
		t.SlackScrub[s] = Scrub > TR.ThrowScrub && v > 0.05 ? t.SlackScrub[s] + dt : std::fmax(0.0, t.SlackScrub[s] - dt);
		// (A worn sprocket's hooked teeth let a slack track ride off sooner: Sim/Fix/MachineRules.h.)
		const double ThrowTime = TR.ThrowTime * (t.FaultIn(s ? "sprocketR" : "sprocketL", "worn") > 0 ? 0.5 : 1.0);
		if (t.SlackScrub[s] > ThrowTime)
		{
			t.SetFault(Slot, "thrown", 1);
			t.SlackScrub[s] = 0;
			t.Events |= EvClunk;
		}
	}
}

// ---- one small step (stepTruck) ----

void TruckSim::Step(TruckState& t, double dt, const ITerrain& Ground, IDig* Dig, const std::vector<Obstacle>* Others, IBoards* Boards, IWinch* Winch, const IWater* Water, ExternalBody* Ext) const
{
	// (A physics engine's body, Docs/TruckPhysics.md: it has her pose and velocities already in `t`, and
	// gravity and her body's touches are its own. The step sums the rest and leaves her where she is.)
	const IWheelProbe* Probe = Ext ? Ext->Probe : nullptr;
	const double R = K.R;
	const V3& COM = K.Com;
	const auto& Su = T.Suspension;
	const auto& TY = T.Tyre;
	const auto& M = W.Mud; // (the mud is the ground's, not the vehicle's)
	const auto& RG = T.Running;
	const int N = int(t.Wheels.size());
	if (N > MaxWheels) return;
	/** Her tracks' numbers, if she is on tracks (Dead Iron CONFIG.truck.track). */
	const bool Tracked = T.Tracked;
	const auto& TR = T.Track;
	// Which of her tracks are off her, thrown or parted (run 4, H2): those road wheels stand on the ground itself.
	const bool TrackOff[2] = {Tracked && (t.FaultIn("trackL", "thrown") > 0 || t.FaultIn("trackL", "broken") > 0), Tracked && (t.FaultIn("trackR", "thrown") > 0 || t.FaultIn("trackR", "broken") > 0)};

	Body B;
	B.Pos = t.Pos;
	B.Vel = t.Vel;
	B.AngVel = t.AngVel;
	B.Rot = t.Rot;
	const V3 Right = V3(1, 0, 0).Rotated(B.Rot);
	const V3 Up = V3(0, 1, 0).Rotated(B.Rot);
	const V3 Fwd = V3(0, 0, -1).Rotated(B.Rot);
	// Her mass, less the parts that have come off her.
	const double Own = T.Mass - t.MassOff;
	B.Force = Ext ? V3(0, 0, 0) : V3(0, -Own * G, 0);
	B.Torque = V3(0, 0, 0);
	// The parts she carries: their weight where they lie on her floor, their mass added for getting going, stopping and turning.
	const double Cargo = t.Cargo;
	if (Cargo > 0) B.Push(V3(0, -Cargo * G, 0), (t.CargoAt - COM).Rotated(B.Rot) + B.Pos);
	// Pulls from outside: another truck's winch cable, a kinetic rope, hand winches.
	for (const OutsideForce& P : t.Pulls) B.Push(P.F, P.At);
	// (Not ported: a trailer's drawbar, trucks on her deck.)
	const double Laden = Own + Cargo;

	// The road wheels follow the steering wheel at their own pace.
	const double SteerStep = T.Steering.Rate * dt;
	t.SteerActual += Clamp(t.Steer - t.SteerActual, -SteerStep, SteerStep);
	double SteerL, SteerR;
	// (A bent track rod pulls her road wheels off where the steering wheel has them: Sim/Repair
	// SteerPull, Docs/Repair.md. 0.12 of full lock to her left at a fully bent rod; none on a straight one.)
	const double RodPull = -0.12 * std::min(1.0, std::max(0.0, t.FaultIn("trackRod", "bent")));
	// (D4, RunningGear.h: worn track rod ends or steering box: the road wheels follow through the free play.)
	SteerAngles(T, K.Wheelbase, Clamp((Tracked ? t.SteerActual : RunningGear::SteerThroughPlay(t, dt)) + RodPull, -1.0, 1.0), SteerL, SteerR);

	// ---- 1. suspension: each wheel's ray, spring and load ----
	std::array<Contact, MaxWheels> Cs;
	// (What the mud module was told of each wheel and found: MudContact.h.)
	std::array<MudContact::FWheel, MaxWheels> Ins;
	std::array<MudContact::FContact, MaxWheels> Mcs;
	// (Each spring's length as the step began, less what its wheel has sunk, for her anti-roll bars: each wheel's bar
	// reads the one beside it as it was, left and right alike, not one already moved this step and one not.)
	std::array<double, MaxWheels> Was{};
	for (int i = 0; i < N; i++) Was[size_t(i)] = t.Wheels[size_t(i)].Length - t.Wheels[size_t(i)].Sink;
	for (int i = 0; i < N; i++)
	{
		WheelState& w = t.Wheels[size_t(i)];
		const TruckKit::Mount& m = K.Mounts[size_t(i)];
		Contact& c = Cs[size_t(i)];
		// Her wheel as a part: off her altogether (her corner on its brake drum); its tyre perished
		// (it leaks down), gone, or the wheel broken (it holds no air).
		const char* Slot = WheelSlot(T, i);
		const bool Off = *Slot && t.IsGone(Slot);
		if (!Off && *Slot)
		{
			const double Perished = t.FaultIn(Slot, "perished");
			if (Perished > 0) w.Pressure = std::fmax(0.0, w.Pressure - Perished * RG.PerishedLeak * dt);
			if (t.FaultIn(Slot, "noTyre") > 0.5 || t.FaultIn(Slot, "broken") > 0.5) w.Pressure = 0;
			// (Its tread wears as it rolls on the ground and spins: Sim/Bench/Tyres.h.)
			else if (w.Contact && (std::fabs(w.Omega) > 0.5 || std::fabs(w.Slip) > 0.5))
			{
				const double TreadWas = t.FaultIn(Slot, "tread");
				if (TreadWas < 1) t.SetFault(Slot, "tread", std::fmin(1.0, TreadWas + DeadIronBench::Tyres::Wear(std::fabs(w.Omega) * R * dt, std::fabs(w.Slip) * dt)));
			}
		}
		const double Tread = !Off && *Slot ? t.FaultIn(Slot, "tread") : 0.0;
		c.On = false;
		c.Tyre = nullptr;
		w.Steer = m.Front ? (i == 0 ? SteerL : SteerR) : 0;
		// (A steering dolly: her last axle turned the other way, Steering.Rear of her front's.)
		if (!m.Front && T.Steering.Rear > 0 && i >= N - 2) w.Steer = -T.Steering.Rear * (i % 2 == 0 ? SteerL : SteerR);
		const V3 Hp = m.P.Rotated(B.Rot) + B.Pos;
		// The ray points along her own "down". On her side or roof the wheels touch nothing.
		const double Down = -Up.y;
		double Len = Unbounded;
		c.Board = -1;
		c.Probed = c.Made = false;
		if (Down < -Su.Sideways)
		{
			// What is under the wheel at (x, z): the ground less the wheel's own sinkage, or a plank's
			// top if one lies there higher (Dead Iron underWheel; the last reading says which plank).
			int OnBoard = -1;
			double BoardGap = 0;
			// (Deep mud: on the dug ground itself, its ruts and berms felt as a round tyre meets them:
			// MudContact::StandsAt. Dead Iron's own ground, as it was.)
			const bool bDugUnder = Dig && Dig->Deep();
			V3 UF = Fwd * std::cos(w.Steer);
			UF.AddScaled(Right, std::sin(w.Steer));
			UF.y = 0;
			UF = UF.Length() > 1e-6 ? UF.Normalized() : V3(0, 0, -1);
			const V3 US(-UF.z, 0, UF.x);
			auto Under = [&](double X, double Z) {
				double H = bDugUnder ? Ground.Height(X, Z) + MudContact::StandsAt(*Dig, X, Z, UF, US, R, T.Wheel.Width * 0.5, w.Sink) : Ground.Height(X, Z) - w.Sink;
				// (Ground types, Docs/GroundTypes.md: the lumps it rides over. A tussock gives under a wheel, a stone or a
				// stump doesn't; a wheel sunk in pressed ground has flattened what was there.)
				{
					bool bHardLump = false;
					const double Lump = Ground.Lumps(X, Z, &bHardLump);
					if (Lump > 0) H += Lump * (bHardLump ? 1.0 : 0.6) * Clamp(1 - w.Sink / std::max(0.05, Lump), 0, 1);
				}
				// (Rocks and dead wood, Docs/RocksAndDeadWood.md: the map's rocks, stumps and logs, hard. A round tyre
				// meets one before its contact point reaches it: the highest of what lies within 0.8 of its radius ahead
				// and behind, less how far the tyre's curve stands above its contact point there.)
				{
					double Best = 0;
					bool bAny = false;
					for (int Ahead = -2; Ahead <= 2; ++Ahead)
					{
						const double D = 0.4 * Ahead * R;
						double Top;
						if (Ground.ClutterTop(X + UF.x * D, Z + UF.z * D, Top))
						{
							Top -= R - std::sqrt(std::max(0.0, R * R - D * D));
							if (!bAny || Top > Best) Best = Top, bAny = true;
						}
					}
					if (bAny && Best > H) H = Best;
				}
				OnBoard = -1;
				double Top, Gap;
				int Which;
				if (Boards && Boards->Above(X, Z, H, Top, Gap, Which))
				{
					H = Top;
					OnBoard = Which;
					BoardGap = Gap;
				}
				return H;
			};
			// Where the ray meets the ground (lowered by how far this wheel has sunk): two rounds of
			// "how far down is the ground under where I think I land" are plenty on ground this gentle.
			double Ray = (Hp.y - Under(Hp.x, Hp.z)) / -Down;
			for (int k = 0; k < 2; k++)
			{
				c.Point = Hp;
				c.Point.AddScaled(Up, -Ray);
				Ray += (c.Point.y - Under(c.Point.x, c.Point.z)) / -Down;
			}
			c.Point = Hp;
			c.Point.AddScaled(Up, -Ray);
			c.Board = OnBoard;
			c.Gap = BoardGap;
			// (A tyre down on pressure stands that much lower on its rim; a wheel off her, on its drum.)
			const double RWheel = Off ? R * RG.Drum : R - TY.FlatDrop * (1 - w.Pressure);
			// (Not ported: drive-up ramps' edges, bridges' decks, a transporter's ramps.)
			Len = Ray - RWheel;
			// (A physics engine's body, ExternalBody: the wheel itself cast down her "down" against made
			// things (another truck, a deck, a ramp, cargo). Higher than the ground, it stands on that.)
			WheelHit H;
			// (A tyre on the ground meeting a made thing's top well above both the ground and where the
			// wheel is now, higher than a kerb it could climb (a third of its height, 20 cm at most),
			// can't jump onto it: it is a side to push against,
			// which the wheel's own hull does through the physics engine. Taken as ground, her springs threw
			// a Gunner's nose up onto a parked Ranger, 14 Dec. Already on a made thing, or meeting it at
			// about where the wheel is, a deck or a ramp carries on carrying it.)
			const double KerbMost = std::fmin(0.3 * RWheel, 0.2);
			if (Probe && Probe->Probe(i, Hp, Up * -1.0, std::fmin(Len, Su.HangLength()) + RWheel, RWheel, T.Wheel.Width, H) && !H.Ground && H.Dist < Len &&
				(w.OnMade || Len - H.Dist <= KerbMost || w.Length - H.Dist <= KerbMost))
			{
				Len = H.Dist;
				c.Point = H.Point;
				c.Probed = c.Made = true;
				c.HitN = H.Normal;
				c.Board = -1;
			}
		}
		if (Len >= Su.HangLength())
		{
			// Hanging in the air at full droop.
			w.Length = Su.HangLength();
			w.Contact = false;
			w.Load = 0;
			// (What the ground remembers under it: a wheel hanging over its own hole has not climbed out of it.)
			if (Dig && Len < Unbounded) w.Dug = Dig->DepthAt(c.Point.x, c.Point.z);
			else if (Len == Unbounded) w.Dug = 0;
			w.OnMade = false;
			continue;
		}
		w.Length = std::fmax(Su.MinLength, Len);
		// How fast the mounting point is coming down the ray (the spring closing).
		const double Closing = -B.PointVelocity(Hp).Dot(Up);
		// (D4, RunningGear.h: a broken leaf, a damper that has lost its oil.)
		double Load = m.Stiffness * RunningGear::SpringShare(t, i) * (Su.MaxLength - w.Length) + m.Damping * RunningGear::DamperShare(t, i) * Closing;
		// Her leaf pack's second stage, closed past where she rests empty: a load's weight on it too.
		if (m.Second > 0 && w.Length < m.SecondAt) Load += m.Second * RunningGear::SpringShare(t, i) * (m.SecondAt - w.Length);
		// Her anti-roll bar: the wheel beside it on the axle (the mounts go in pairs, left then right) longer than this
		// one, the bar twists and pushes this one down harder (the other's wheel, hanging, at full droop, the bar
		// still lifts it). Leaning, not pitching or bouncing. (Less what each wheel has sunk into the ground: a wheel
		// spinning down into its own hole in the mud isn't lifted out of it by the bar, leaving all the drive to it
		// through her open differential and none to the wheel beside it. Taken as it is, the bar stalled every big
		// truck flat out in deep mud in its first metre, 16 Dec.)
		if ((m.AntiRoll > 0 || m.AntiRollDamping > 0) && (i ^ 1) < N)
		{
			const auto& m2 = K.Mounts[size_t(i ^ 1)];
			const double Other = Was[size_t(i ^ 1)] + w.Sink;
			const double OtherClosing = -B.PointVelocity(m2.P.Rotated(B.Rot) + B.Pos).Dot(Up);
			Load += m.AntiRoll * (Other - w.Length) + m.AntiRollDamping * (Closing - OtherClosing);
		}
		// Past the bump stop: the tyre and the rubber, much stiffer.
		if (Len < Su.MinLength) Load += Su.BumpStiffness * (Su.MinLength - Len) + Su.BumpDamping * std::fmax(0.0, Closing);
		Load = std::fmax(0.0, Load);
		w.Contact = Load > 0;
		w.Load = Load;
		w.OnMade = w.Contact && c.Made;
		if (!w.Contact) continue;

		c.N = c.Probed ? c.HitN : Ground.Normal(c.Point.x, c.Point.z);
		// The wheel's heading on the ground: her forward, turned by the steering, laid in the ground's plane.
		c.F = Fwd * std::cos(w.Steer);
		c.F.AddScaled(Right, std::sin(w.Steer));
		c.F.AddScaled(c.N, -c.F.Dot(c.N));
		c.F = c.F.Normalized();
		c.S = c.F.Cross(c.N);
		const V3 VPoint = B.PointVelocity(c.Point);
		c.Vx = VPoint.Dot(c.F);
		c.Vy = VPoint.Dot(c.S);
		c.Load = Load;
		c.On = true;
		// The ground under it, its ruts and the mud: Sim/Ground/MudContact.h (shared with the trucks on Unreal's physics).
		const bool BareHere = Tracked && TrackOff[i & 1];
		MudContact::FWheel& In = Ins[size_t(i)];
		In.Point = c.Point;
		In.F = c.F;
		In.S = c.S;
		In.Vx = c.Vx;
		In.Vy = c.Vy;
		In.Load = Load;
		In.Radius = R;
		In.Omega = w.Omega;
		In.Slip = w.Slip;
		In.Spread = Tracked ? (BareHere ? 1.0 : TR.Spread) : (1 + TY.Footprint * (1 - std::fmax(w.Pressure, TY.Rim))) * (m.Front ? 1.0 : TY.RearSpread);
		In.Bearing = BareHere ? K.Bearing * BareWheel : K.Bearing;
		In.HalfWidth = T.Wheel.Width * 0.5;
		In.Tracked = Tracked;
		In.Bare = BareHere;
		In.Grass = Ground.Surface(c.Point.x, c.Point.z) == SurfaceGrass;
		MudContact::FState St{w.Sink, w.Dug, w.Soft};
		MudContact::FContact& Mc = Mcs[size_t(i)];
		MudContact::Read(W, Ground, Dig, In, St, Mc);
		w.Soft = St.Soft;
		w.Dug = St.Dug;
		c.Rut = Mc.Rut;
		c.Plough = Mc.Plough;
		c.Soft = Mc.Soft;
		// The ground here: softer means less grip, and grip that needs more slip to build. (A tyre let
		// down spreads over more ground: soft ground costs it less grip. Down on its rim, it has little.)
		// (Vehicle upgrades, Docs/VehicleUpgrades.md: twin rears spread a rear wheel's load wider; a tread
		// for mud loses less grip in it (SoftLoss) and may hold less, or more, on tarmac (HardGrip). Her
		// own tyres are 1, 1, 1, and change nothing.)
		// (A road wheel whose track is off stands on the ground itself: no spread at all.)
		const double OnRim = 1 - TY.FlatGripLoss * Clamp((TY.Rim - w.Pressure) / TY.Rim, 0, 1);
		const double Hard = (Ground.Surface(c.Point.x, c.Point.z) == SurfaceHard ? TY.HardGrip * DeadIronBench::Tyres::HardGrip(Tread) : 1.0);
		c.Mu = Off ? RG.DrumGrip : MudContact::Grip(W, TY.Mu * Hard, TY.SoftLoss, DeadIronBench::Tyres::SoftLossMul(Tread), In.Spread, OnRim, c.Soft);
		// (Ground types, Docs/GroundTypes.md: wet pasture and bracken greasy, heather and rock grippy. 1 without them.)
		if (!Off && !c.Made) c.Mu *= Ground.GripScale(c.Point.x, c.Point.z);
		// (Deep bog: a tyre sunk in it bites the mud round it. None off deep mud.)
		if (!Off && !c.Made && !Tracked) c.Mu += MudContact::Bite(W, Mc.Deep, c.Soft, w.Sink, R) * OnRim;
		// (Snow, Docs/Weather.md "Snow": less grip, worse packed or on ice, set by the difficulty; a mud
		// tread or tracks lose less. Deep snow drags like soft ground. None where no snow lies: Dead Iron's own.)
		{
			SnowPatch Sn;
			if (!c.Made && Ground.SnowAt(c.Point.x, c.Point.z, Sn))
			{
				// (Packed by the ground's work, this wheel's own rut, or the wheels and boots before it.)
				const double Packed = std::fmax(Sn.Packed, Dig ? Clamp(std::fmax(Dig->Worked(c.Point.x, c.Point.z), w.Dug / 0.04), 0, 1) : 0.0);
				const double Help = Tracked ? 0.5 : Clamp(0.6 + 0.4 * TY.SoftLoss, 0.4, 1.2);
				c.Mu = std::fmax(0.05, c.Mu * SnowMu(Sn, Packed, Help));
				const double Drag = SnowSoft(Sn, Packed);
				c.Soft += (1 - c.Soft) * Drag;
				w.Soft += (1 - w.Soft) * Drag;
				// Its track in the snow: the tyre's patch pressed down (more under a heavier load), drawn out over
				// the ground it rolled across this step so a fast wheel leaves no gaps.
				if (Sn.Depth > 0.005)
				{
					const double Roll = std::fabs(c.Vx) * dt;
					const double Pressed = Clamp(0.55 + 0.35 * Clamp(Load / 20000.0, 0, 1), 0, 0.95);
					Ground.PressSnow(c.Point.x - c.F.x * Roll * 0.5, c.Point.z - c.F.z * Roll * 0.5, 0.16 + Roll * 0.5,
						Tracked ? 0.25 : 0.14, std::atan2(c.F.z, c.F.x), Pressed, false);
				}
			}
		}
		// (Snow may have changed how soft and how gripping it is: the peaks and the hole from what it is now.)
		Mc.Soft = c.Soft;
		St.Soft = w.Soft;
		MudContact::Peaks(W, Dig, In, TY.SlipPeak, TY.AnglePeak, St, Mc);
		c.SlipPeak = Mc.SlipPeak;
		c.AnglePeak = Mc.AnglePeak;
		c.Pit = Mc.Pit;
		if (c.Board >= 0)
		{
			// On a plank: firm wood under the tyre, nothing to plough, no rut's walls; and the plank
			// feels the wheel's load (the most any wheel puts on it this tick; across a gap or not).
			w.Soft = c.Soft = Boards->TopSoftness();
			c.Rut = 0;
			c.Plough = 0;
			c.Pit = 0;
			c.Mu = std::fmin(TY.Mu, Boards->TopGrip()) * OnRim;
			c.SlipPeak = TY.SlipPeak;
			c.AnglePeak = TY.AnglePeak;
			Boards->Bear(c.Board, Load, c.Gap);
		}
		else if (c.Made)
		{
			// On a made thing (a deck, a ramp, another truck): hard, nothing to plough or rut, no pit.
			w.Soft = c.Soft = 0;
			c.Rut = 0;
			c.Plough = 0;
			c.Pit = 0;
			w.Dug = 0;
			c.Mu = TY.Mu * TY.HardGrip * DeadIronBench::Tyres::HardGrip(Tread) * OnRim;
			c.SlipPeak = TY.SlipPeak;
			c.AnglePeak = TY.AnglePeak;
		}
		// (What the mud module's later steps work from: as the snow and planks have left it.)
		Mcs[size_t(i)].Soft = c.Soft;
		Mcs[size_t(i)].Rut = c.Rut;
		Mcs[size_t(i)].Plough = c.Plough;
		Mcs[size_t(i)].Pit = c.Pit;
		// The ground holds the wheel up.
		B.Push(c.N * Load, c.Point);
	}
	// JACKS under her axle ends (Dead Iron run 2, P5; WheelState::Jack, truck.running.jack): each a
	// stiff prop from the ground to the axle's underside, which sits at its spring's full droop
	// below her (a wheel jacked clear hangs there). Pumped up, it lifts her corner until the wheel
	// carries nothing and can come off; its foot holds her from sliding off it.
	for (int i = 0; i < N; i++)
	{
		const double Lift = t.Wheels[size_t(i)].Jack;
		if (Lift < 0) continue;
		const auto& J = RG.Jack;
		const TruckKit::Mount& m = K.Mounts[size_t(i)];
		// (The axle's underside at full droop, her design frame relative to her centre of mass.)
		const V3 Hp = V3(m.P.x, m.P.y - Su.HangLength() - J.Foot, m.P.z).Rotated(B.Rot) + B.Pos;
		// Its head stands where that point is when she rests on her wheels, and `Lift` higher.
		const double Head = Ground.Height(Hp.x, Hp.z) + (m.P.y + COM.y - Su.HangLength() - J.Foot) + Lift;
		const double d = Head - Hp.y;
		if (d <= 0) continue;
		const V3 VPoint = B.PointVelocity(Hp);
		const double Up0 = std::fmax(0.0, J.Stiffness * Own * G * d - J.Damping * Own * VPoint.y);
		B.Push(V3(0, Up0, 0), Hp);
		// Its foot's grip: no sliding off it sideways or along.
		V3 Grip = V3(-VPoint.x, 0, -VPoint.z) * (J.Damping * Own);
		const double Most = 0.8 * Up0;
		if (Grip.Length() > Most) Grip = Grip.Normalized() * Most;
		B.Push(Grip, Hp);
	}
	// JACKS under her frame (Dead Iron UE: a sill, an axle's middle): the same stiff prop, from the ground
	// to the point, its head set where the point stood when it went under her. An axle stand is the same
	// prop with its head fixed: she rests on it when let down, it never lifts her.
	for (FrameJack& fj : t.FrameJacks)
	{
		if (fj.Lift < 0 && !fj.IsStand()) continue;
		const auto& J = RG.Jack;
		const V3 Hp = fj.P.Rotated(B.Rot) + B.Pos;
		double Top = fj.Head;
		if (!fj.IsStand())
		{
			const double Floor = Ground.Height(Hp.x, Hp.z);
			if (fj.Base < 0) fj.Base = std::fmax(0.0, Hp.y - Floor);
			Top = Floor + fj.Base + fj.Lift;
		}
		const double d = Top - Hp.y;
		if (d <= 0) continue;
		const V3 VPoint = B.PointVelocity(Hp);
		const double Up0 = std::fmax(0.0, J.Stiffness * Own * G * d - J.Damping * Own * VPoint.y);
		B.Push(V3(0, Up0, 0), Hp);
		V3 Grip = V3(-VPoint.x, 0, -VPoint.z) * (J.Damping * Own);
		const double Most = 0.8 * Up0;
		if (Grip.Length() > Most) Grip = Grip.Normalized() * Most;
		B.Push(Grip, Hp);
	}

	// ---- 2. the driveline: engine, clutch, gears, differentials, brakes and the tyres' drive ----
	EngineState& e = t.Engine;
	const double EngineOmega = RadPerSec(e.Rpm);
	// (Nothing to the wheels with her gearbox stripped, or her engine or her gearbox out of her.)
	// A propeller shaft off her (Workshop: shaft0 to her front axle, shaft1 to her rear) drives nothing at its end.
	const bool FrontShaft = !t.IsGone("shaft0"), RearShaft = Tracked || !t.IsGone("shaft1");
	// (V3 M7: a bent range linkage keeps her in high range with the front drive out, whatever the levers say.)
	const bool FrontDrive = !Tracked && RunningGear::FrontDriveIn(t) && FrontShaft;
	// (Engine plan E4/E6, Shift.inl) Her gearbox follows her lever as her clutch lets it: the driveline turns the gear
	// really in mesh. An automatic change lifts her foot while it is made (the engine sees ShiftThrottle's).
	StepShift(T, t, dt);
	const double Ratio = t.FaultIn("gearbox", "stripped") > 0 || t.IsGone("engine") || t.IsGone("gearbox") || (!FrontDrive && !RearShaft) ? 0 : OverallRatio(t.Shift.InMesh, RunningGear::RangeIn(t));
	// (Her winch's drum winding against its cable's pull: IWinch, Sim/Recovery.)
	const double FootDown = t.Throttle;
	t.Throttle = ShiftThrottle(t, t.Throttle);
	const EngineTorques Torques = StepEngine(T, W, t, dt, (Winch ? Winch->EngineDrag(t) : 0) + std::fmax(0.0, t.PtoLoad));
	t.Throttle = FootDown;
	// (Every rear wheel is driven; the front pair with the front axle engaged.)
	std::array<int, MaxWheels> Driven{};
	int ND = 0;
	if (FrontDrive) Driven[size_t(ND++)] = 0, Driven[size_t(ND++)] = 1;
	// (On tracks, every road wheel turns with its track, and both tracks are driven.)
	if (Tracked)
		for (int i = 0; i < N; i++) Driven[size_t(ND++)] = i;
	else if (RearShaft)
		for (int i = 2; i < N; i++)
			if (RunningGear::WheelDriven(t, i)) Driven[size_t(ND++)] = i;   // (D4: a broken half shaft)
	const int NRear = N - 2;
	double Shaft = 0;
	for (int k = 0; k < ND; k++) Shaft += t.Wheels[size_t(Driven[size_t(k)])].Omega / ND;
	const double ClutchCapacity = StepClutch(T, t, e.Rpm - ToRpm(Shaft * Ratio), dt);

	// The things that turn: the crank, then each wheel. On tracks: the crank, the left track and the
	// right, each with all its road wheels; `Spin` is which of them a wheel turns with. (A track that is
	// OFF, thrown or broken: that side's road wheels roll free on the ground, two more spinning things,
	// and its sprocket turns nothing. Run 4, H2.)
	auto SpinOf = [&](int i) -> size_t { return Tracked ? size_t(TrackOff[i & 1] ? 3 + (i & 1) : 1 + (i & 1)) : size_t(i + 1); };
	DrivelineProblem P;
	P.N = Tracked ? 5 : N + 1;
	P.Inertia[0] = T.Engine.Inertia;
	P.Omega[0] = EngineOmega;
	P.Torque[0] = Torques.Drive;
	if (Tracked)
	{
		const double Loose = (T.Wheel.Inertia * N) / 2;
		P.Inertia[1] = P.Inertia[2] = TR.Inertia;
		P.Inertia[3] = P.Inertia[4] = Loose;
		P.Omega[1] = TrackOff[0] ? (t.HasSprockets ? t.Sprockets[0] : 0) : t.Wheels[0].Omega;
		P.Omega[2] = TrackOff[1] ? (t.HasSprockets ? t.Sprockets[1] : 0) : t.Wheels[1].Omega;
		P.Omega[3] = t.Wheels[0].Omega;
		P.Omega[4] = t.Wheels[1].Omega;
		for (int i = 1; i < 5; i++) P.Torque[size_t(i)] = 0;
	}
	else
		for (int i = 0; i < N; i++)
		{
			P.Inertia[size_t(i + 1)] = T.Wheel.Inertia;
			P.Omega[size_t(i + 1)] = t.Wheels[size_t(i)].Omega;
			P.Torque[size_t(i + 1)] = 0;
		}
	// Engine friction (and compression when she isn't firing): the crank against standing still.
	P.Add(0, 5000, Torques.Drag)->A[0] = 1;
	Coupling* Clutch = nullptr;
	if (Ratio != 0 && ClutchCapacity > 0 && ND > 0)
	{
		// The clutch: the crank against the gearbox input. Its torque reaches the driven wheels
		// multiplied by the gearing and shared equally (open differentials).
		Clutch = P.Add(0, 5000, ClutchCapacity);
		Clutch->A[0] = 1;
		// (On tracks the gearbox drives the two SPROCKETS, which drive the tracks: a track that is off
		// leaves its sprocket turning nothing, and its bare road wheels are not driven.)
		if (Tracked) Clutch->A[1] = Clutch->A[2] = -Ratio / 2;
		else
			for (int k = 0; k < ND; k++) Clutch->A[size_t(Driven[size_t(k)] + 1)] -= Ratio / ND;
	}
	if (Tracked)
	{
		// THE STEERING LEVERS (Dead Iron change set 220; CONFIG.truck.track). In gear, a lever pulled back
		// SLOWS ITS OWN TRACK against the other: pulled by p, that track is held to (1 - p^`LeverCurve`) of
		// the other's speed (the outer track drives on, the inner one is held back, the power it gives up
		// passed across to the outer, up to `SteerTorque` N m at the sprockets). So she turns to the side of
		// the lever pulled, tighter the further it comes, pivoting on the inner track when it is right back;
		// and backing she swings as a car does. With neither pulled the same gear holds the tracks
		// together: she runs straight. (`SteerActual` is right less left as the levers have got there.)
		// In NEUTRAL there is no drive to cut: the steering gear turns the tracks against each other from
		// the engine instead, by the pull x engine speed / `SteerRatio`, so she turns on the spot, faster
		// with more revs (as the regenerative gearboxes of the later British tanks did).
		{
			const double Sa = t.SteerActual;
			Coupling* C = P.Add(0, 400000, TR.SteerTorque);
			if (Ratio == 0)
			{
				C->A[1] = 1;
				C->A[2] = -1;
				C->A[0] = -Sa / TR.SteerRatio;
			}
			else
			{
				// (Right pulled: the right track held to (1 - s^curve) of the left's; left pulled, the other way.)
				const int Inner = Sa >= 0 ? 2 : 1;
				C->A[size_t(Inner)] = 1;
				C->A[size_t(3 - Inner)] = -(1 - std::pow(std::fmin(1.0, std::fabs(Sa)), TR.LeverCurve));
			}
		}
		// A SEIZED ROAD WHEEL does not turn: its track is dragged over it.
		for (int Side = 0; Side < 2; Side++)
		{
			const double Seized = TrackOff[Side] ? 0 : t.FaultIn(Side ? "trackR" : "trackL", "seized");
			if (Seized > 0) P.Add(0, 1e8, Seized * TR.WheelSeized)->A[size_t(1 + Side)] = 1;
		}
		// Her final drives and gear train, turning in their oil: a drag on the tracks' mean speed.
		{
			Coupling* C = P.Add(0, TR.TrainDrag / 0.05, TR.TrainDrag);
			C->A[1] = C->A[2] = 0.5;
		}
		// Her brakes are on the two tracks. (Both steering levers pulled together brake her too, by as
		// far as the less pulled one has come.)
		for (int k = 1; k <= 2; k++)
		{
			const double Pulled = std::fmin(t.Levers[0], t.Levers[1]);
			const double Brake = std::fmax(t.Brake, Pulled) * TR.Brake + (t.Handbrake ? TR.Hand : 0);
			if (Brake > 0) P.Add(0, 1e8, Brake)->A[size_t(k)] = 1;
		}
	}
	// Four-wheel drive: the transfer box locks the front and rear prop shafts together.
	if (FrontDrive && RearShaft)
	{
		Coupling* C = P.Add(0, 400000, Unbounded);
		C->A[1] = C->A[2] = 0.5;
		for (int i = 2; i < N; i++) C->A[size_t(i + 1)] = -1.0 / NRear;
	}
	// A six-wheeler's two rear axles are geared together (no differential between them).
	if (!Tracked && N == 6)
	{
		Coupling* C = P.Add(0, 400000, Unbounded);
		C->A[3] = 0.5, C->A[4] = 0.5, C->A[5] = -0.5, C->A[6] = -0.5;
	}
	// The differential lock: the two wheels of each rear axle turn together (and the front's, on a kind whose lock is both).
	// (Gunner N2b: or its lock stuck in, whatever the switch says.)
	if (!Tracked && RunningGear::DiffLockIn(t))
	{
		for (int i = T.DiffLockFront ? 0 : 2; i < N; i += 2)
		{
			Coupling* C = P.Add(0, 400000, Unbounded);
			C->A[size_t(i + 1)] = 1;
			C->A[size_t(i + 2)] = -1;
		}
	}
	const double HandPull = t.Handbrake ? (t.HandPull >= 0 ? t.HandPull : 1) : 0;
	const double HandHold = t.Handbrake ? (1 - t.FaultIn("axleRear", "slack")) * HandBite(HandPull, T.Brakes.Bite0, T.Brakes.Bite1) : 0;
	for (int i = 0; i < N; i++)
	{
		WheelState& w = t.Wheels[size_t(i)];
		Contact& c = Cs[size_t(i)];
		// Brakes: the foot brake on all, the handbrake on the rear. A brake rusted on holds its
		// wheel too, and wears free as the wheel is dragged round.
		if (w.Seized > 0) w.Seized = std::fmax(0.0, w.Seized - (std::fabs(w.Omega) * R * dt) / T.Brakes.FreeAfter);
		// (A wheel off her: her corner is on its brake drum, which does not turn.)
		// (D4, RunningGear.h: worn, oily or seized shoes, air in the system, the fluid run low; V3 M7b: the air
		// help of an air-assisted kit, 1 on a truck without one.)
		double Brake = *WheelSlot(T, i) && t.IsGone(WheelSlot(T, i)) ? 1e7 : t.Brake * (i < 2 ? T.Brakes.Front : T.Brakes.Rear) * RunningGear::BrakeShare(t, i) * RunningGear::AirAssist(T, t) + (t.Handbrake && i >= 2 ? T.Brakes.Hand * HandHold : 0) + w.Seized * T.Brakes.Seized + RunningGear::SeizedShoeDrag(T, t, i);
		// (W2, Dead Iron UE) A wet drum loses most of its bite until it dries (Wading.h).
		if (WT && w.BrakeWet > 0 && Brake < 1e7) Brake *= 1 - WT->Brakes.Fade * w.BrakeWet;
		// (Very stiff: a brake that can hold the wheel holds it still, it doesn't let it creep.)
		// (On tracks her brakes are the tracks', above.)
		if (Brake > 0 && !Tracked) P.Add(0, 1e8, Brake)->A[size_t(i + 1)] = 1;
		// (D4) A worn hub bearing drags on its wheel.
		if (const double Bd = Tracked ? 0.0 : RunningGear::BearingDrag(T, t, i)) P.Add(0, Bd / 0.3, Bd)->A[SpinOf(i)] = 1;
		// (V3 M7) A bent propeller shaft drags on the wheels it drives.
		if (const double Sd = Tracked ? 0.0 : RunningGear::ShaftDrag(T, t, i)) P.Add(0, Sd / 0.3, Sd)->A[SpinOf(i)] = 1;
		if (!c.On) continue;
		// Rolling resistance, and the work of turning a wheel in mud. (A track presses the ground far less
		// hard than a tyre, so soft ground costs it less to cross: by the root of its spread. A road wheel
		// whose track is off rolls `OffRolling` times as hard.)
		const double Churn = MudContact::Churn(W, Ins[size_t(i)], TY.Rolling * (Tracked && TrackOff[i & 1] ? TR.OffRolling : 1) * (1 + TY.FlatDrag * (1 - w.Pressure) * (1 - w.Pressure)), TR.Spread, Mcs[size_t(i)]);
		P.Add(0, Churn / 0.3, Churn)->A[SpinOf(i)] = 1;
		// The tyre: tread speed against ground speed, up to its grip. At a standstill the tread's
		// "brush" (bx) adds a spring, so she can stand on a slope.
		const double Grip = c.Mu * c.Load;
		const double k = Grip / (c.SlipPeak * std::fmax(std::fabs(c.Vx), TY.LowSpeed));
		const double Brush = (TY.BristleStiffness * c.Load) / K.Quarter;
		c.Tyre = P.Add(-c.Vx + (Brush * w.Bx) / k, k, Grip);
		c.Tyre->A[SpinOf(i)] = R;
	}
	std::array<double, MaxSpin> Next{};
	P.Solve(dt, Next);
	e.Rpm = ToRpm(Next[0]);
	e.Torque = Clutch ? Clutch->Out : 0;
	for (int i = 0; i < N; i++) t.Wheels[size_t(i)].Omega = Next[SpinOf(i)];
	if (Tracked)
	{
		// (A track that is off: its sprocket's own speed is kept apart from its road wheels'.)
		t.HasSprockets = TrackOff[0] || TrackOff[1];
		if (t.HasSprockets) t.Sprockets[0] = Next[1], t.Sprockets[1] = Next[2];
		else t.Sprockets[0] = t.Sprockets[1] = 0;
		StepTracks(t, Next[1], Next[2], dt);
	}

	// ---- 3. the tyres' forces on the chassis, and the mud's drag ----
	for (int i = 0; i < N; i++)
	{
		WheelState& w = t.Wheels[size_t(i)];
		Contact& c = Cs[size_t(i)];
		if (!c.On || !c.Tyre)
		{
			w.Slip = 0;
			w.Bx = w.By = 0;
			continue;
		}
		const double Grip = c.Mu * c.Load;
		const double Brush = (TY.BristleStiffness * c.Load) / K.Quarter;
		const double Tread = w.Omega * R;
		w.Slip = Tread - c.Vx;
		// Along: what the driveline solve found.
		const double Fx = c.Tyre->Out;
		// Across: the same law, with whatever grip the drive has left (a spinning wheel slides sideways).
		// (A track slides sideways more easily than it slips along: its plates have no edge that way.)
		const double SideGrip = std::sqrt(std::fmax(Grip * Grip - Fx * Fx, std::pow(TY.MinSide * Grip, 2))) * (Tracked ? TR.SideMu : 1);
		const double Ky = Grip / (c.AnglePeak * std::fmax(std::fabs(c.Vx), TY.LowSpeed));
		const double Fy = Clamp(-Ky * c.Vy + Brush * w.By, -SideGrip, SideGrip);
		// The brush: it stretches with the slip and lets go as the wheel rolls on. (Stepped for its
		// value at the END of the step: a plain step went unstable above 52 km/h and every kind wove.)
		const double Roll = (std::fabs(c.Vx) + std::fabs(Tread)) / TY.BristleRelax;
		const double Ease = 1 / (1 + Roll * dt);
		w.Bx = (w.Bx + w.Slip * dt) * Ease;
		w.By = (w.By - c.Vy * dt) * Ease;
		const double MaxStretch = Grip / std::fmax(1.0, Brush);
		w.Bx = Clamp(w.Bx, -MaxStretch, MaxStretch);
		w.By = Clamp(w.By, -MaxStretch, MaxStretch);
		V3 F = c.F * Fx;
		F.AddScaled(c.S, Fy);
		// The mud piled against a sunk wheel resists her moving, along and (half as much) across; and a hole of its own to climb out of.
		const double Drag = MudContact::Drag(W, Ins[size_t(i)], TR.Spread, Mcs[size_t(i)]);
		if (Drag > 0)
		{
			// (Full strength by 5 cm/s: once she is beaten she all but stops, rather than creeping on.)
			const double Kd = Drag / 0.05;
			F.AddScaled(c.F, -Clamp(Kd * c.Vx, -Drag, Drag));
			F.AddScaled(c.S, -Clamp(Kd * c.Vy, -Drag * 0.5, Drag * 0.5));
		}
		// The rut's walls push the wheel toward the deeper side.
		if (c.Rut) F.AddScaled(c.S, MudContact::Hold(W, Ins[size_t(i)], Mcs[size_t(i)]));
		B.Push(F, c.Point);
	}

	// The chassis itself on the ground (rolled over, or grounded on a crest). Each touching point
	// grips where it landed (`Scrape`): a stiff spring back to that spot and a drag, together no
	// more than `mu` of what it presses with; past that it slides, its spot dragged along behind.
	// And, while she is over too far for her wheels' springs, each tyre's outer face; and upright,
	// each axle's end just inside its wheel, where it rides with the hub (grounded out on her axles).
	// (Not with a physics engine's body: her real shape meets the ground, the posts and the trucks there.)
	const int Nb = Ext ? 0 : int(K.BodyPoints.size());
	if (Ext) t.Scrape.clear();
	else if (int(t.Scrape.size()) < Nb + 2 * N) t.Scrape.resize(size_t(Nb + 2 * N));
	const double GripK = T.Mass * T.Body.Grip;
	// (Never a track's: her hull lies on the ground over them.)
	const int Faces = Tracked || Up.y > Su.Sideways ? 0 : N;
	const int Axles = Tracked || Faces || !T.Body.HasAxleEnd ? 0 : N;
	for (int i = Nb + Faces; i < int(t.Scrape.size()); i++)
		if (!Axles || i < Nb + N || i >= Nb + 2 * N) t.Scrape[size_t(i)].Set = false;
	for (int i = 0; i < (Ext ? 0 : Nb + N + Axles); i++)
	{
		if (i >= Nb + Faces && i < Nb + N) continue;
		V3 Hp;
		if (i < Nb) Hp = K.BodyPoints[size_t(i)].Rotated(B.Rot) + B.Pos;
		else if (i >= Nb + N)
		{
			// The axle's end: the hub, `inboard` m in from the tyre's inner face, `tube` m below the hub's middle.
			const int j = i - Nb - N;
			const TruckKit::Mount& m = K.Mounts[size_t(j)];
			const double Out = Sign(m.P.x + COM.x) != 0 ? Sign(m.P.x + COM.x) : 1;
			Hp = m.P.Rotated(B.Rot) + B.Pos;
			Hp.AddScaled(Up, -t.Wheels[size_t(j)].Length - T.Body.AxleEndTube);
			Hp.AddScaled(Right, -Out * (T.Wheel.Width * 0.5 + T.Body.AxleEndInboard));
		}
		else
		{
			const int j = i - Nb;
			const TruckKit::Mount& m = K.Mounts[size_t(j)];
			const double Out = Sign(m.P.x + COM.x) != 0 ? Sign(m.P.x + COM.x) : 1;
			Hp = m.P.Rotated(B.Rot) + B.Pos;
			Hp.AddScaled(Up, -t.Wheels[size_t(j)].Length);
			Hp.AddScaled(Right, Out * (T.Wheel.Width * 0.5 + 0));
			// (Down, less what of it lies along the axle: the way to the rim's lowest point.)
			V3 D(0, -1, 0);
			D.AddScaled(Right, Right.y);
			const double l = D.Length();
			if (l > 1e-3) Hp.AddScaled(D, (T.Wheel.Radius * std::fmin(1.0, l * 3)) / l);
		}
		// (The ground as the wheels have left it: between two deep ruts the ridge is still at its old height.)
		const double Depth = Ground.Height(Hp.x, Hp.z) + (Dig ? Dig->HeightAt(Hp.x, Hp.z) : 0) - Hp.y;
		TruckState::Spot& Spot = t.Scrape[size_t(i)];
		if (Depth <= 0)
		{
			Spot.Set = false;
			continue;
		}
		const V3 VPoint = B.PointVelocity(Hp);
		const double PushUp = std::fmax(0.0, T.Body.Stiffness * Depth - T.Body.Damping * VPoint.y);
		V3 F(0, PushUp, 0);
		if (!Spot.Set) Spot = {true, Hp.x, Hp.z};
		const double Ex = Hp.x - Spot.X;
		const double Ez = Hp.z - Spot.Z;
		double Fx = -GripK * Ex - 20000 * VPoint.x;
		double Fz = -GripK * Ez - 20000 * VPoint.z;
		const double Most = T.Body.Mu * PushUp;
		const double Fl = Len2(Fx, Fz);
		if (Fl > Most)
		{
			// Sliding: the friction at its most, against the way it goes; the spot drawn after it.
			Fx *= Most / Fl;
			Fz *= Most / Fl;
			const double El = Len2(Ex, Ez);
			const double Hold = Most / GripK;
			if (El > Hold)
			{
				Spot.X = Hp.x - (Ex / El) * Hold;
				Spot.Z = Hp.z - (Ez / El) * Hold;
			}
		}
		F.x += Fx;
		F.z += Fz;
		B.Push(F, Hp);
	}
	// (Not ported: her soft shell, a wrecker's stabiliser legs.)

	// Posts and trees: solid. Her bumpers and sides are pushed back out of them. (A physics engine's
	// body meets them by its real shape.)
	if (!Ext)
	{
		thread_local std::vector<Obstacle> Near;
		Ground.ObstaclesNear(B.Pos.x, B.Pos.z, 6, Near);
		const size_t NO = Others ? Others->size() : 0;
		for (size_t k = 0; k < Near.size() + NO; k++)
		{
			const Obstacle& o = k < Near.size() ? Near[k] : (*Others)[k - Near.size()];
			if (std::fabs(o.X - B.Pos.x) > 6 || std::fabs(o.Z - B.Pos.z) > 6) continue;
			for (const V3& Bp : K.BumperPoints)
			{
				const V3 Hp = Bp.Rotated(B.Rot) + B.Pos;
				const double dx = Hp.x - o.X;
				const double dz = Hp.z - o.Z;
				const double d = Len2(dx, dz);
				if (d >= o.R || d < 1e-6) continue;
				const V3 VPoint = B.PointVelocity(Hp);
				const double Closing = -(VPoint.x * dx + VPoint.z * dz) / d;
				const double f = std::fmax(0.0, T.Body.Stiffness * 2 * (o.R - d) + T.Body.Damping * Closing);
				B.Push(V3((dx / d) * f, 0, (dz / d) * f), Hp);
			}
		}
	}

	// IN WATER (W2; Wading.cpp): her body buoyed and dragged by the water and its current, her tyres,
	// her intake under the surface or her bow wave; and in Dead Iron UE's model her brakes, electrics and fuel.
	if (Water) InWater(t, dt, *Water, B.Pos, B.Rot, B.Vel, B.AngVel, B.Force, B.Torque);
	else DryOut(t, dt);

	// Air drag (small at her speeds).
	const double Speed = B.Vel.Length();
	if (Speed > 0.1) B.Force.AddScaled(B.Vel, -T.Drag * Speed);
	// The winch cable (IWinch, Sim/Recovery: Dead Iron stepWinch): its pull on her where it leaves
	// her, and where its hook is on her own tow hook. (Its pull on another truck reaches her as one of
	// her `Pulls` in her own step.)
	if (Winch)
	{
		thread_local std::vector<OutsideForce> WinchOut;
		WinchOut.clear();
		Winch->Pull(t, dt, B.Pos, B.Rot, B.Vel, B.AngVel, WinchOut);
		for (const OutsideForce& Wp : WinchOut) B.Push(Wp.F, Wp.At);
	}

	// ---- 4. move the chassis ----
	// (A physics engine's body: hand it the sums; it moves her over this step.)
	if (Ext)
	{
		Ext->Force = B.Force;
		Ext->Torque = B.Torque;
	}
	else
	{
	B.Vel.AddScaled(B.Force, dt / Laden);
	// Turning: in her own frame, where the moments of inertia are fixed numbers.
	const Quat QInv = B.Rot.Conjugate();
	const V3 Tq = B.Torque.Rotated(QInv) * (Own / Laden);
	V3 Wb = B.AngVel.Rotated(QInv);
	// Euler's equations: I dw/dt = torque - w x (I w).
	const double gx = (T.InertiaRoll - T.InertiaYaw) * Wb.y * Wb.z;
	const double gy = (T.InertiaPitch - T.InertiaRoll) * Wb.z * Wb.x;
	const double gz = (T.InertiaYaw - T.InertiaPitch) * Wb.x * Wb.y;
	Wb.x += ((Tq.x - gx) / T.InertiaPitch) * dt;
	Wb.y += ((Tq.y - gy) / T.InertiaYaw) * dt;
	Wb.z += ((Tq.z - gz) / T.InertiaRoll) * dt;
	B.AngVel = Wb.Rotated(B.Rot);
	B.Pos.AddScaled(B.Vel, dt);
	const double Turn = B.AngVel.Length();
	if (Turn > 1e-9)
	{
		const Quat Dq = Quat::FromAxisAngle(B.AngVel * (1 / Turn), Turn * dt);
		B.Rot = Quat::Mul(Dq, B.Rot).Normalized();
	}
	}

	// ---- 5. sinking, digging in and climbing out ----
	for (int i = 0; i < N; i++)
	{
		WheelState& w = t.Wheels[size_t(i)];
		const Contact& c = Cs[size_t(i)];
		if (!c.On)
		{
			// In the air: it comes free, but no higher than the bottom of the hole it hangs over.
			w.Sink = std::fmax(std::fmax(std::fmin(w.Sink, w.Dug), w.Sink - 0.5 * dt), 0.0);
			continue;
		}
		if (c.Board >= 0 || c.Made)
		{
			// On a plank (or a made thing) it neither digs nor marks the ground; rolling, its old sinkage is left behind.
			w.Sink += (w.Dug - w.Sink) * std::fmin(1.0, (std::fabs(c.Vx) * dt) / M.RecoverLength);
			continue;
		}
		MudContact::FWheel& In = Ins[size_t(i)];
		In.Omega = w.Omega;
		In.Slip = w.Slip;
		MudContact::FState St{w.Sink, w.Dug, w.Soft};
		MudContact::Sink(W, TR, Dig, In, Mcs[size_t(i)], dt, St);
		w.Sink = St.Sink;
	}

	t.Pos = B.Pos;
	t.Vel = B.Vel;
	t.AngVel = B.AngVel;
	t.Rot = B.Rot;
	t.Speed = B.Vel.Dot(V3(0, 0, -1).Rotated(B.Rot));
	// (D4) Her running gear's faults between steps: heat, leaks, a synchro, a stuck clutch, a joint's clunk.
	RunningGear::Step(T, t, t.Engine.Torque, dt);
}
} // namespace DeadIronSim

// (W2) A truck in water: Dead Iron's wading and Dead Iron UE's fuller model.
#include "Wading.inl"

// (D4) Her running gear's faults: charging and lamps, clutch and gearbox, axles, brakes, steering and suspension.
#include "RunningGear.inl"
