// A truck in water: Dead Iron's (src/sim/vehicle.ts hullOf and stepTruck "IN WATER", W2), ported line
// by line, and Dead Iron UE's fuller model (Wading.h says what each adds and why).
//
// Included at the end of Truck.cpp (not built on its own), so every test and module that builds the
// truck sim from Truck.cpp gets it without listing another file.
#pragma once

#include <algorithm>
#include <cmath>

#include "SimJson.h"
#include "Truck.h"
#include "Wading.h"

namespace DeadIronSim
{
namespace WadingDetail
{
constexpr double WaterG = 9.81;
const char* const WheelSlotW[6] = {"wheel0", "wheel1", "wheel2", "wheel3", "wheel4", "wheel5"};

V3 VecW(const Json* J) { return J && J->IsArray() ? V3(J->At(0), J->At(1), J->At(2)) : V3(); }

// (Dead Iron's chassis sums: a force at a world point.)
struct Sums
{
	const V3& Pos;
	V3& Force;
	V3& Torque;
	void Push(const V3& F, const V3& At)
	{
		Force += F;
		Torque += (At - Pos).Cross(F);
	}
};
} // namespace WadingDetail
using namespace WadingDetail;

// ---- tuning ----

const WaterTuning::Kind& WaterTuning::KindOf(const std::string& Id) const
{
	static const Kind Default;
	const auto It = Kinds.find(Id);
	return It != Kinds.end() ? It->second : Default;
}

bool WaterTuning::FromJson(const Json& J, std::string* Error)
{
	if (!J.IsObject())
	{
		if (Error) *Error = "not an object";
		return false;
	}
	Rho = J.Num("rho", Rho);
	if (const Json* Cd = J.Get("cd"))
	{
		CdFront = Cd->Num("front", CdFront);
		CdSide = Cd->Num("side", CdSide);
		CdUp = Cd->Num("up", CdUp);
	}
	if (const Json* Ty = J.Get("tyre"))
	{
		TyreCd = Ty->Num("cd", TyreCd);
		FlatTyreAir = Ty->Num("flatAir", FlatTyreAir);
	}
	if (const Json* B = J.Get("brakes")) Brakes = {B->Num("from", Brakes.From), B->Num("soak", Brakes.Soak), B->Num("fade", Brakes.Fade), B->Num("dryTime", Brakes.DryTime), B->Num("dryBrake", Brakes.DryBrake)};
	if (const Json* E = J.Get("electrics"))
		Electrics = {E->Num("soak", Electrics.Soak), E->Num("full", Electrics.Full), E->Num("dryTime", Electrics.DryTime), E->Num("dryRunning", Electrics.DryRunning), E->Num("leak", Electrics.Leak)};
	if (const Json* F = J.Get("fuel")) Fuel.Ingest = F->Num("ingest", Fuel.Ingest);
	if (const Json* X = J.Get("exhaust")) Exhaust.Seep = X->Num("seep", Exhaust.Seep);
	WadeShare = J.Num("wadeShare", WadeShare);
	Kinds.clear();
	if (const Json* Ks = J.Get("kinds"))
		for (const auto& KV : Ks->O)
		{
			if (!KV.second.IsObject()) continue;
			const Json& O = KV.second;
			Kind K;
			K.Bottom = O.Num("bottom", -1);
			K.Top = O.Num("top", -1);
			K.Sealed = O.Num("sealed", K.Sealed);
			K.FloodRate = O.Num("floodRate", K.FloodRate);
			K.DrainRate = O.Num("drainRate", K.DrainRate);
			K.Electrics = O.Num("electrics", -1);
			const Json* Fi = O.Get("filler");
			K.HasFiller = Fi && Fi->IsArray();
			K.Filler = VecW(Fi);
			Kinds[KV.first] = K;
		}
	return true;
}

bool WaterTuning::LoadFile(const std::string& Path, WaterTuning& Out, std::string* Error)
{
	Json J;
	if (!Json::ParseFile(Path, J, Error)) return false;
	return Out.FromJson(J, Error);
}

double SafeWadeDepth(const VehicleSpec& T, bool Snorkel, double WadeShare)
{
	return (Snorkel && T.HasSnorkel ? T.SnorkelHead.y : T.Intake.y) * WadeShare;
}

double CircleSegment(double R, double H)
{
	if (H <= 0) return 0;
	if (H >= 2 * R) return Pi * R * R;
	const double d = R - H;
	return R * R * std::acos(d / R) - d * std::sqrt(std::fmax(0.0, 2 * R * H - H * H));
}

// ---- her kit (Dead Iron hullOf; and her own) ----

void TruckSim::SetWater(const WaterTuning* Tuning)
{
	WT = Tuning;
	WK = Tuning ? &Tuning->KindOf(T.Id) : nullptr;
	K.HullOwn.clear();
	if (!WK) return;
	const auto& Wa = T.Water;
	const double Bottom = WK->Bottom >= 0 ? WK->Bottom : Wa.Bottom;
	const double Top = WK->Top > Bottom ? WK->Top : Wa.Top;
	const double Slab = (Top - Bottom) / 3;
	const double Half = T.Body.RubHalf;
	const double Length = T.Body.RubEnds1 - T.Body.RubEnds0;
	for (int l = 0; l < 3; l++)
		for (int a = 0; a < 3; a++)
			for (double x : {-Half * 0.8, Half * 0.8}) K.HullOwn.push_back(V3(x, Bottom + Slab * (l + 0.5), T.Body.RubEnds0 + (Length * (a + 0.5)) / 3) - K.Com);
	const double n = double(K.HullOwn.size());
	K.HullOwnSlab = Slab;
	K.OwnBottom = Bottom;
	K.PointVolume = (2 * Half * Length * (Top - Bottom)) / n;
	K.PointFront = (2 * Half * (Top - Bottom)) / n;
	K.PointSide = (Length * (Top - Bottom)) / n;
	K.PointUp = (2 * Half * Length) / n;
	const double ElecY = WK->Electrics >= 0 ? WK->Electrics : 0.55 * T.Intake.y;
	K.Electrics = V3(T.Intake.x, ElecY, T.Intake.z) - K.Com;
	K.HasFiller = WK->HasFiller;
	// (Her tank's vent stands T.Water.Vent above her filler: raised breathers lift it.)
	K.Filler = WK->Filler + V3(0, T.Water.Vent, 0) - K.Com;
}

// ---- in a step ----

void TruckSim::DryOut(TruckState& t, double dt) const
{
	t.Wading = 0;
	t.WaterLine = 0;
	t.Bow = 0;
	t.InWater = false;
	for (WheelState& w : t.Wheels) w.WaterDepth = 0;
	if (!WT) return;
	// Her cab drains, her brakes dry as she drives and brakes, her electrics dry out.
	if (t.Flooded > 0) t.Flooded = std::fmax(0.0, t.Flooded - WK->DrainRate * dt);
	const auto& BR = WT->Brakes;
	for (size_t i = 0; i < t.Wheels.size(); i++)
	{
		WheelState& w = t.Wheels[i];
		if (w.BrakeWet <= 0) continue;
		const double Turning = std::fmin(1.0, std::fabs(w.Omega) * K.R / 2);
		const double Braking = std::fmin(1.0, t.Brake + (t.Handbrake && i >= 2 ? 1 : 0));
		w.BrakeWet = std::fmax(0.0, w.BrakeWet - dt * (1 / BR.DryTime + BR.DryBrake * Braking * Turning));
	}
	const double Damp = t.FaultIn("starter", "damp");
	if (Damp > 0)
	{
		const auto& EL = WT->Electrics;
		const double Rate = 1 / EL.DryTime + (t.Engine.Running ? t.Engine.Warm / EL.DryRunning : 0);
		t.SetFault("starter", "damp", std::fmax(0.0, Damp - Rate * dt));
		// (Damp leaks her batteries down.)
		t.Systems.Charge = std::fmax(0.0, t.Systems.Charge - EL.Leak * Damp * dt);
	}
}

void TruckSim::InWater(TruckState& t, double dt, const IWater& Water, const V3& Pos, const Quat& Rot, const V3& Vel, const V3& AngVel, V3& Force, V3& Torque) const
{
	Sums B{Pos, Force, Torque};
	auto PointVelocity = [&](const V3& At) { return -((At - Pos).Cross(AngVel)) + Vel; };
	WaterHere w;
	// (A quick look round her first: most of the time she is nowhere near water.)
	const bool Near = Water.At(Pos.x, Pos.z, w) || Water.At(Pos.x + 4, Pos.z, w) || Water.At(Pos.x - 4, Pos.z, w) || Water.At(Pos.x, Pos.z + 4, w) || Water.At(Pos.x, Pos.z - 4, w);
	if (!Near)
	{
		DryOut(t, dt);
		return;
	}
	t.Wading = 0;
	t.WaterLine = 0;
	t.Bow = 0;
	t.InWater = false;
	const V3 Up = V3(0, 1, 0).Rotated(Rot);
	const V3 Right = V3(1, 0, 0).Rotated(Rot);
	const V3 Fwd = V3(0, 0, -1).Rotated(Rot);

	if (!WT && K.HullSlab > 0)
	{
		// IN WATER (Dead Iron W2; CONFIG truck.water, sim/water.ts). Each point of her body under the
		// water's surface is buoyed up by its share (by how much of its slab is under), and dragged
		// against the water's own motion (the current): so deep water takes her weight off her wheels,
		// and with it her grip, and a current pushes her downstream.
		const double k = T.Water.Drag / double(K.Hull.size());
		for (const V3& P : K.Hull)
		{
			const V3 Hp = P.Rotated(Rot) + Pos;
			if (!Water.At(Hp.x, Hp.z, w)) continue;
			const double Under = Clamp((w.Surface - Hp.y) / K.HullSlab + 0.5, 0, 1);
			if (Under <= 0) continue;
			const V3 VPoint = PointVelocity(Hp);
			const V3 Rel(VPoint.x - w.CurrentX, VPoint.y, VPoint.z - w.CurrentZ);
			const double v = Rel.Length();
			V3 F(0, K.HullLift * Under, 0);
			F.AddScaled(Rel, -k * Under * v);
			B.Push(F, Hp);
			t.InWater = true;
			t.WaterLine = std::fmax(t.WaterLine, P.y + K.Com.y + (w.Surface - Hp.y));
		}
	}
	else if (WT && K.HullOwnSlab > 0)
	{
		// Dead Iron UE: her own body. Buoyancy from the volume of her that keeps water out (less as her
		// cab floods); drag from her own areas, along her, across her and up and down, against the
		// water's motion, so it builds with depth (more of her under) and speed (as its square).
		const double Rho = WT->Rho;
		const double Keep = WK->Sealed * (1 - t.Flooded);
		double UnderSum = 0;
		for (const V3& P : K.HullOwn)
		{
			const V3 Hp = P.Rotated(Rot) + Pos;
			if (!Water.At(Hp.x, Hp.z, w)) continue;
			const double Under = Clamp((w.Surface - Hp.y) / K.HullOwnSlab + 0.5, 0, 1);
			if (Under <= 0) continue;
			UnderSum += Under;
			const V3 VPoint = PointVelocity(Hp);
			const V3 Rel(VPoint.x - w.CurrentX, VPoint.y, VPoint.z - w.CurrentZ);
			const double v = Rel.Length();
			const double q = 0.5 * Rho * Under * v;
			V3 F(0, Rho * WaterG * K.PointVolume * Keep * Under, 0);
			F.AddScaled(Right, -q * WT->CdSide * K.PointSide * Rel.Dot(Right));
			F.AddScaled(Fwd, -q * WT->CdFront * K.PointFront * Rel.Dot(Fwd));
			F.AddScaled(Up, -q * WT->CdUp * K.PointUp * Rel.Dot(Up));
			B.Push(F, Hp);
			t.InWater = true;
			t.WaterLine = std::fmax(t.WaterLine, P.y + K.Com.y + (w.Surface - Hp.y));
		}
		// Her cab and body fill toward the water outside (never fuller than it stands), and drain on land.
		const double Outside = UnderSum / double(K.HullOwn.size());
		if (Outside > t.Flooded) t.Flooded = std::fmin(Outside, t.Flooded + WK->FloodRate * dt);
		else t.Flooded = std::fmax(Outside, t.Flooded - WK->DrainRate * dt);
	}

	// Her wheels: the water over each tyre's foot (for everyone's looks); in Dead Iron UE's model the
	// air in the tyre floats it and the water drags on it, and her brakes wet.
	const double R = K.R;
	for (size_t i = 0; i < t.Wheels.size(); i++)
	{
		WheelState& Wh = t.Wheels[i];
		Wh.WaterDepth = 0;
		const TruckKit::Mount& m = K.Mounts[i];
		const V3 Hub = m.P.Rotated(Rot) + Pos - Up * Wh.Length;
		if (!Water.At(Hub.x, Hub.z, w)) continue;
		const double RWheel = R - T.Tyre.FlatDrop * (1 - Wh.Pressure);
		const double Foot = Hub.y - RWheel;
		const double Over = w.Surface - Foot;
		if (Over <= 0) continue;
		Wh.WaterDepth = Over;
		Wh.WaterSurface = w.Surface;
		t.InWater = true;
		t.WaterLine = std::fmax(t.WaterLine, std::fmin(Over, 2 * R));
		// (A tracked vehicle's road wheels have no tyres to float: her hull and her tracks are her body's.)
		if (!WT || T.Tracked || i >= 6 || t.IsGone(WheelSlotW[i])) continue;
		const double h = std::fmin(Over, 2 * RWheel);
		const double Seg = CircleSegment(RWheel, h);
		const double Air = Wh.Pressure > 0.05 ? 1 : WT->FlatTyreAir;
		const double Width = T.Wheel.Width;
		const V3 VHub = PointVelocity(Hub);
		const double Rx = VHub.x - w.CurrentX, Rz = VHub.z - w.CurrentZ;
		const double v = Len2(Rx, Rz);
		const V3 Rel(Rx, 0, Rz);
		V3 F(0, WT->Rho * WaterG * Seg * Width * Air, 0);
		const double q = 0.5 * WT->Rho * WT->TyreCd * v;
		F.AddScaled(Fwd, -q * Width * h * Rel.Dot(Fwd));
		F.AddScaled(Right, -q * Seg * Rel.Dot(Right));
		B.Push(F, Hub);
		// Her brake's drum, under water, wets.
		const auto& BR = WT->Brakes;
		const double Drum = Clamp((Over / RWheel - BR.From) / (1 - BR.From), 0, 1);
		if (Drum > Wh.BrakeWet) Wh.BrakeWet = std::fmin(Drum, Wh.BrakeWet + BR.Soak * dt);
	}

	// Where her engine takes its air: her snorkel's head with one bolted on, else her own intake under
	// the bonnet. How far it is under the surface, or under the bow wave she pushes through it.
	// (A trailer has no engine and no intake.)
	if (T.HasIntake)
	{
		const V3 Hp = (K.HasSnorkel && !t.IsGone("snorkel") ? K.Snorkel : K.Intake).Rotated(Rot) + Pos;
		if (Water.At(Hp.x, Hp.z, w))
		{
			const double vx = Vel.x - w.CurrentX;
			const double vz = Vel.z - w.CurrentZ;
			// (The bow wave a truck pushes up is at most `bowDepth` times the water's depth: it cannot
			// heap up higher than the water there is to heap.)
			const double Bow = std::fmin(T.Water.Bow * (vx * vx + vz * vz) * std::fmin(1.0, w.Depth / 0.4), T.Water.BowDepth * w.Depth);
			t.Wading = std::fmax(0.0, w.Surface + Bow - Hp.y);
			t.Bow = t.InWater ? Bow : 0;
		}
	}

	if (!WT || !T.HasIntake) return;
	// Her starter and dynamo under water (or under her bow wave's splash): damp, a fault on her starter.
	{
		const V3 Hp = K.Electrics.Rotated(Rot) + Pos;
		const auto& EL = WT->Electrics;
		double Damp = t.FaultIn("starter", "damp");
		const double Over = Water.At(Hp.x, Hp.z, w) ? w.Surface + 0.5 * t.Bow - Hp.y : 0;
		if (Over > 0) Damp = std::fmin(1.0, Damp + EL.Soak * Clamp(Over / EL.Full, 0, 1) * dt);
		else if (Damp > 0) Damp = std::fmax(0.0, Damp - (1 / EL.DryTime + (t.Engine.Running ? t.Engine.Warm / EL.DryRunning : 0)) * dt);
		if (Damp > 0 || t.FaultIn("starter", "damp") > 0) t.SetFault("starter", "damp", Damp);
		if (Damp > 0) t.Systems.Charge = std::fmax(0.0, t.Systems.Charge - EL.Leak * Damp * dt);
	}
	// Her fuel filler and its vent under water: water into her fuel (Dead Iron's fault on her filter).
	if (K.HasFiller)
	{
		const V3 Hp = K.Filler.Rotated(Rot) + Pos;
		if (Water.At(Hp.x, Hp.z, w) && w.Surface > Hp.y && !t.IsGone("fuelFilter"))
		{
			const double In = WT->Fuel.Ingest * std::fmin(0.5, w.Surface - Hp.y) * dt;
			t.SetFault("fuelFilter", "water", std::fmin(1.0, t.FaultIn("fuelFilter", "water") + In));
		}
	}
	// Her exhaust's outlet under water with her engine stopped (not turning, not on the starter): water runs back up the pipe into her
	// cylinders (the same water as drawn in at her intake: locked solid past drown.lockAt). Running, her
	// exhaust blows it clear. A stack exhaust lifts the outlet clear of all but the deepest water.
	if (T.Water.HasExhaust && !t.Engine.Running && !t.Starter && std::fabs(t.Engine.Rpm) < 20 && !t.IsGone("engine"))
	{
		const V3 Hp = (V3(0, T.Water.Exhaust, 0) - V3(0, K.Com.y, 0) + V3(K.Intake.x, 0, K.Intake.z)).Rotated(Rot) + Pos;
		if (Water.At(Hp.x, Hp.z, w) && w.Surface > Hp.y)
		{
			const double In = WT->Exhaust.Seep * std::fmin(1.0, w.Surface - Hp.y) * dt;
			t.SetFault("engine", "water", std::fmin(1.0, t.FaultIn("engine", "water") + In));
		}
	}
	// Her brakes out of the water dry (DryOut does it for the whole truck out of the water).
	const auto& BR = WT->Brakes;
	for (size_t i = 0; i < t.Wheels.size(); i++)
	{
		WheelState& Wh = t.Wheels[i];
		if (Wh.WaterDepth > 0 || Wh.BrakeWet <= 0) continue;
		const double Turning = std::fmin(1.0, std::fabs(Wh.Omega) * K.R / 2);
		const double Braking = std::fmin(1.0, t.Brake + (t.Handbrake && i >= 2 ? 1 : 0));
		Wh.BrakeWet = std::fmax(0.0, Wh.BrakeWet - dt * (1 / BR.DryTime + BR.DryBrake * Braking * Turning));
	}
}
} // namespace DeadIronSim
