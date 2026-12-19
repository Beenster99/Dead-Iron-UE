// The engine and what she runs on: Dead Iron src/sim/engine.ts (stepEngine, stepClutch),
// systems.ts (the batteries and starter, the fuel, the stop lever, oil, cooling) and turbo.ts.
// A small simulation, not a script: the click of flat batteries, the dead crank of air in the line,
// the hunting, the overheating all come from these few quantities. Comments keep Dead Iron's.
//
// A petrol engine's ignition and carburettor are Dead Iron's sim/ignition.ts, with a plug per cylinder
// as a part of its own (Docs/SparkPlugs.md).
#include "EngineModel.h"
#include "OilLeaks.h"
#include "RunningGear.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace DeadIronSim
{
// (Named, not anonymous: Unreal builds several .cpp files as one, and anonymous namespaces would meet.)
namespace EngineDetail
{
constexpr double RPM = 30 / Pi;

// A repeatable "random" number 0..1 for the nth of something (the state stays plain numbers).
double Chance(double n)
{
	const double x = std::sin(n * 12.9898 + 78.233) * 43758.5453;
	return x - std::floor(x);
}

// A slowly wandering 0..1, changing over about `span` counts of n.
double Wander(double n, double span)
{
	const double i = std::floor(n / span);
	const double f = n / span - i;
	const double u = f * f * (3 - 2 * f);
	return Chance(i + 1000) * (1 - u) + Chance(i + 1001) * u;
}

// ---- electrical ----
double Supply(const SystemsState& s) { return s.Boost ? 1 : Clamp(s.Charge, 0.01, 1); }

double Internal(const VehicleSpec& T, const SystemsState& s) { return T.Electrics.Internal / std::pow(Supply(s), T.Electrics.InternalPower); }

// ---- turbo ----
double SteadyBoost(const VehicleSpec& T, double rpm, double burnt)
{
	const auto& B = T.Engine.Turbo;
	if (!(B.Gain > 0)) return 0;
	const double x = Clamp((std::fmax(0.0, rpm) * Clamp(burnt, 0, 1) - B.SpoolRpm) / (B.FullRpm - B.SpoolRpm), 0, 1);
	return x * x * (3 - 2 * x);
}
double BoostOf(const EngineState& e) { return e.Turbo * e.Turbo; }
double AirLimit(const VehicleSpec& T, double rpm, double boost)
{
	const double g = T.Engine.Turbo.Gain;
	if (!(g > 0)) return 1;
	return std::fmin(1.0, (1 + g * boost) / (1 + g * SteadyBoost(T, rpm, 1)));
}
void StepTurbo(const VehicleSpec& T, EngineState& e, double rpm, double burnt, double dt)
{
	const auto& B = T.Engine.Turbo;
	if (!(B.Gain > 0))
	{
		e.Turbo = 0;
		return;
	}
	// (Dead Iron UE, 15 Dec 2026) Her exhaust spins it by the fuel she burns as a share of what her cylinders can burn
	// with no boost at all, not of what they could burn fully boosted. Before, with the turbo run down (a gear change,
	// foot off) and her revs low, the smoke limit held her burnt fuel so low that the turbo ran down further at full
	// throttle and never came back: the next gear faded away below about 1,300 rpm (Docs/Clutch.md).
	const double target = std::sqrt(SteadyBoost(T, rpm, B.DeadIronSpool ? burnt : burnt / AirLimit(T, rpm, 0)));
	const double s = e.Turbo;
	e.Turbo = s + (target - s) * std::fmin(1.0, dt / (target > s ? B.Rise : B.Fall));
}
} // namespace EngineDetail
using namespace EngineDetail;

double RadPerSec(double Rpm) { return Rpm / RPM; }
double ToRpm(double Omega) { return Omega * RPM; }

double RestVolts(const VehicleSpec& T, const SystemsState& s)
{
	const auto& EL = T.Electrics;
	return EL.RestVolts0 + (EL.RestVolts1 - EL.RestVolts0) * Supply(s);
}

StarterOut StarterOn(const VehicleSpec& T, const SimWorld& W, const SystemsState& s, double rpm, const StarterPart& st)
{
	const auto& EL = T.Electrics;
	const double v0 = RestVolts(T, s);
	const double full = EL.RestVolts1;
	const double rb = Internal(T, s);
	const double rw = W.StarterWorn * st.Weak;
	const double free = T.Engine.Starter.FreeRpm * (v0 / full);
	const double slip = st.Seized ? 1 : st.Loose ? 0.05 : Clamp(1 - std::fmax(0.0, rpm) / free, 0, 1);
	const double current = ((v0 / full) * slip * (1 + EL.Internal)) / (1 + rb + rw);
	return {st.Seized || st.Loose ? 0 : T.Engine.Starter.Torque * current, v0 * (1 - (rb / (1 + rb + rw)) * slip), current};
}

bool StarterOf(const VehicleSpec& T, const TruckState& t, StarterPart& Out)
{
	if (t.IsGone("starter") || (!t.FitIn("starter") && !T.HasSlot("starter"))) return false;
	// (W2, Dead Iron UE: damp from wading, Wading.h, makes her starter weak until it dries.)
	const double Damp = t.FaultIn("starter", "damp");
	Out.Weak = Clamp(t.FaultIn("starter", "weak") + (Damp > 0 ? 0.8 * Damp : 0), 0, 1);
	// (D4, RunningGear.h) A corroded earth strap is resistance in the starter's circuit too.
	Out.Weak = Clamp(Out.Weak + RunningGear::EarthDrag(t), 0, 1);
	Out.Seized = t.FaultIn("starter", "seized") > 0.5;
	// (Dead Iron: put on with its bolts not yet in. Here the parts system says so as the fault `loose`.)
	Out.Loose = t.FaultIn("starter", "loose") > 0.5;
	return true;
}

bool FuelArrives(const VehicleSpec& T, const SystemsState& s) { return (T.Engine.Petrol || s.StopLever < 0.5) && s.Primed >= T.FuelSystem.FireAt; }

double WaterInFuel(const VehicleSpec& T, const TruckState& t)
{
	const auto& Wa = T.FuelSystem.Water;
	return Clamp((t.FaultIn("fuelFilter", "water") - Wa.Reach) / (Wa.Drowned - Wa.Reach), 0, 1);
}

double AirInLine(const VehicleSpec& T, const SystemsState& s)
{
	if (T.Engine.Petrol) return 0;
	return s.Primed >= T.FuelSystem.SolidAt ? 0 : 1 - s.Primed;
}

// ---- a petrol engine's ignition (Dead Iron sim/ignition.ts) ----
bool IsPetrol(const VehicleSpec& T) { return T.Engine.Petrol; }

std::string PlugPlace(int Cyl) { return "plug" + std::to_string(Cyl); }

double SparkAtLead(const VehicleSpec& T, const TruckState& t, double Volts)
{
	// (D3: the coil, its condenser and points make it, Docs/EngineFaults.md; the rotor arm sends it round.)
	if (t.IsGone("rotor") || t.FaultIn("rotor", "cracked") > 0.5) return 0;
	return SparkAtCoil(T, t, Volts);
}

bool PlugFires(const VehicleSpec& T, const TruckState& t, int Cyl)
{
	if (!T.Engine.Petrol) return false;
	const std::string P = PlugPlace(Cyl);
	if (t.IsGone(P.c_str()) || t.IsLoosened(P.c_str())) return false;
	return t.FaultIn(P.c_str(), "fouled") < 0.5;
}

double SparkShare(const VehicleSpec& T, const TruckState& t, double Volts)
{
	if (SparkAtLead(T, t, Volts) < T.Engine.Ignition.Spark.Fires) return 0;
	const int N = std::max(1, T.Engine.Cylinders);
	int Plugs = 0;
	for (int c = 0; c < N; c++)
		if (PlugFires(T, t, c) && LeadSparks(T, t, c)) Plugs++;
	return (double(Plugs) / N) * Clamp(1 - CapTracks(t), 0, 1);
}

double CapTracks(const TruckState& t) { return std::fmax(t.FaultIn("distributor", "cap"), t.FaultIn("distCap", "cracked")); }

bool PlugsOpen(const VehicleSpec& T, const TruckState& t)
{
	if (!T.Engine.Petrol) return false;
	for (int c = 0; c < T.Engine.Cylinders; c++)
	{
		const std::string P = PlugPlace(c);
		if (t.IsGone(P.c_str()) || t.IsLoosened(P.c_str())) return true;
	}
	return false;
}

// ---- a diesel's glow plugs (Dead Iron UE) ----
std::string GlowPlace(int Cyl) { return "glow" + std::to_string(Cyl); }

bool GlowSealed(const VehicleSpec& T, const TruckState& t, int Cyl)
{
	if (!T.Engine.Glow.On) return true;
	const std::string P = GlowPlace(Cyl);
	return !t.IsGone(P.c_str()) && !t.IsLoosened(P.c_str());
}

bool GlowWorks(const VehicleSpec& T, const TruckState& t, int Cyl)
{
	if (!T.Engine.Glow.On) return true;
	const std::string P = GlowPlace(Cyl);
	return GlowSealed(T, t, Cyl) && t.FaultIn(P.c_str(), "burnt") < 0.5;
}

double GlowDead(const VehicleSpec& T, const TruckState& t)
{
	if (!T.Engine.Glow.On) return 0;
	const int N = std::max(1, T.Engine.Cylinders);
	int Dead = 0;
	for (int c = 0; c < N; c++)
		if (!GlowWorks(T, t, c)) Dead++;
	return double(Dead) / N;
}

bool GlowOpen(const VehicleSpec& T, const TruckState& t)
{
	if (!T.Engine.Glow.On) return false;
	for (int c = 0; c < T.Engine.Cylinders; c++)
		if (!GlowSealed(T, t, c)) return true;
	return false;
}

bool ChokeWanted(const VehicleSpec& T, const TruckState& t) { return T.Engine.Petrol && t.Engine.Warm < T.Engine.Ignition.Choke.ColdBelow && !t.Stop; }

bool TooRich(const VehicleSpec& T, const TruckState& t) { return T.Engine.Petrol && t.Engine.Warm >= T.Engine.Ignition.Choke.ColdBelow && t.Stop; }

double HeatDerate(const VehicleSpec& T, const SystemsState& s)
{
	const auto& Kc = T.Cooling;
	return 1 - (1 - Kc.DerateTo) * Clamp((s.Temp - Kc.Derate0) / (Kc.Derate1 - Kc.Derate0), 0, 1);
}

// Her own curve (Dead Iron's), as she comes.
double CurveTorque(const VehicleSpec& T, double rpm)
{
	const auto& c = T.Engine.TorqueCurve;
	if (rpm <= c[0][0]) return c[0][1];
	for (size_t i = 1; i < c.size(); i++)
	{
		if (rpm <= c[i][0])
		{
			const double t = (rpm - c[i - 1][0]) / (c[i][0] - c[i - 1][0]);
			return c[i - 1][1] + (c[i][1] - c[i - 1][1]) * t;
		}
	}
	// Past the end of the curve it falls away quickly (the injection pump runs out).
	const auto& last = c.back();
	return std::fmax(0.0, last[1] * (1 - (rpm - last[0]) / 400));
}

// (Dead Iron UE: times her power, 1 as she comes; a pump tune or a turbo kit raises it.)
double FullTorqueOf(const VehicleSpec& T, double rpm) { return CurveTorque(T, rpm) * T.Engine.Power; }

double GovernedRpm(const VehicleSpec& T, const TruckState& t)
{
	const double throttle = std::fmax(t.Throttle, t.HandThrottle);
	return T.Engine.IdleRpm + (T.Engine.MaxRpm - T.Engine.IdleRpm) * Clamp(throttle, 0, 1);
}

void StepSystems(const VehicleSpec& T, const SimWorld& Wd, TruckState& t, double dt, double shaftPower, double starterCurrent, const double* starterVolts)
{
	const auto& EL = T.Electrics;
	const auto& F = T.FuelSystem;
	const auto& Kc = T.Cooling;
	const auto& O = T.Oil;
	SystemsState& s = t.Systems;
	const EngineState& e = t.Engine;
	const double rpm = std::fabs(e.Rpm);
	// CENTRAL TYRE INFLATION (a big truck's), as the AIR lever is set: air out through the wheels'
	// valves down to the system's floor; air in from the engine's compressor up to road pressure.
	if (T.Ctis.On && t.CtisLever)
	{
		for (WheelState& w : t.Wheels)
		{
			if (t.CtisLever < 0 && w.Pressure > T.Ctis.Floor) w.Pressure = std::fmax(T.Ctis.Floor, w.Pressure - T.Ctis.Deflate * dt);
			else if (t.CtisLever > 0 && e.Running) w.Pressure = std::fmin(1.0, w.Pressure + T.Ctis.Inflate * Clamp(rpm / T.Ctis.RatedRpm, 0, 1) * dt);
		}
	}

	// The stop lever follows the cab's knob through its cable, unless it is seized.
	if (!s.StopSeized) s.StopLever += Clamp((t.Stop ? 1 : 0) - s.StopLever, -dt * 6, dt * 6);

	// Batteries: the starter drains them; the dynamo charges them once she is running fast
	// enough, but only up to what a worn pair can still hold.
	s.Charge = std::fmax(0.0, s.Charge - starterCurrent * EL.CrankDrain * dt);
	// Her lamps, with her master switch on (V4: lamp upgrades add to her own headlamps' load).
	if (t.Master)
	{
		const double Load = (t.Lights ? T.Lamps.Head + T.Lamps.Extra : 0.0) + (t.WorkLights ? T.Lamps.Work : 0.0) +
			(t.Searchlight ? T.Lamps.Search : 0.0) + (t.Beacons ? T.Lamps.Beacons : 0.0);
		s.Charge = std::fmax(0.0, s.Charge - Load * T.Lamps.Drain * dt);
	}
	// (Her dynamo or alternator off her: nothing charges.)
	// (D3: driven by her fan belt; a slack one slips, a snapped one drives nothing.)
	const double belt = BeltDrive(T, t, rpm);
	const bool charging = e.Running && rpm > EL.ChargeRpm && !t.IsGone("charging") && belt > 0.25;
	if (charging) s.Charge = std::fmin(s.Health, s.Charge + EL.ChargeRate * belt * dt);
	s.Volts = charging ? EL.ChargeVolts : (starterVolts ? *starterVolts : RestVolts(T, s));
	// (D4) A worn dynamo, a dead or stuck regulator, a corroded earth strap: RunningGear.h.
	RunningGear::AfterCharging(T, t, charging, dt);

	// Fuel burnt: by the work done, plus a little just to turn over. From the tank; with the
	// tank dry, from the line, which then fills with air and she dies.
	if (e.Running)
	{
		const double burn = (((shaftPower / 1000) * F.Bsfc) / 0.84 / 3600 + ((F.IdleBurn / 3600) * rpm) / T.Engine.IdleRpm) * dt;
		if (s.Tank > 0) s.Tank = std::fmax(0.0, s.Tank - burn);
		else s.Primed = std::fmax(0.0, s.Primed - burn / F.Line);
	}
	// Her lift pump, fuel filter or injection pump off her (Workshop: the engine's fittings come off): the line is
	// open to the air, and she gets no fuel. Put back, the line is bled and primed as after running dry.
	if (t.IsGone("fuelPump") || t.IsGone("fuelFilter") || t.IsGone("injection") || t.IsGone("carburettor")) s.Primed = 0;
	// (Gunner, N2b) Her electric fuel pump dead: nothing reaches her line or her carburettor's bowl.
	if (FuelPumpDead(t)) s.Primed = 0;
	// Tank dry and the engine turning: the lift pump is pumping air into the line.
	if (s.Tank <= 0 && rpm > 40) s.Primed = std::fmax(0.0, s.Primed - F.DryDraw * dt);
	// A petrol engine's mechanical pump fills her carburettor's bowl as she turns (no bleeding a petrol
	// engine: crank her). A gummed carburettor's jets let it fill only slowly.
	else if (T.Engine.Petrol && s.Tank > 0 && rpm > 40 && s.Primed < 1 && !t.IsGone("fuelPump") && !FuelPumpDead(t) && !t.IsGone("fuelFilter") && !t.IsGone("carburettor"))
	{
		const auto& K = T.Engine.Ignition.Carb;
		const double gum = t.FaultIn("carburettor", "gummed");
		const double fill = std::fmin(1 - s.Primed, K.Refill * (1 - gum * (1 - K.GumFill)) * (rpm / 150) * dt);
		s.Primed += fill;
		s.Tank = std::fmax(0.0, s.Tank - fill * F.Line);
	}
	if (e.Running)
	{
		if (s.BleedOpen) s.Primed = std::fmax(0.0, s.Primed - dt * 0.15); // drawing air in at the open screw
		else if (s.Primed >= F.SolidAt && s.Tank > 0) s.Primed = std::fmin(1.0, s.Primed + F.SelfPurge * dt);
	}
	// The DRAIN TAP under the filter's glass bowl, open: the water runs out first, then fuel; air comes in.
	if (s.DrainOpen && !t.IsGone("fuelFilter") && (t.FitIn("fuelFilter") || T.HasSlot("fuelFilter")))
	{
		const double water = t.FaultIn("fuelFilter", "water");
		if (water > 0) t.SetFault("fuelFilter", "water", std::fmax(0.0, water - F.Water.Drain * dt));
		else s.Tank = std::fmax(0.0, s.Tank - F.Water.DrainFuel * dt);
		s.Primed = std::fmax(0.0, s.Primed - F.Water.DrainAir * dt);
	}

	// Starting spray in the intake blows away on its own.
	if (s.Ether) s.Ether = std::fmax(0.0, s.Ether - T.Engine.Ether.Evaporate * dt);
	// A worn engine burns oil that gets past her rings, more the faster she turns.
	const double worn = t.FaultIn("engine", "compression");
	if (worn > 0 && e.Running) s.OilLevel = std::fmax(0.0, s.OilLevel - worn * T.Engine.Worn.OilUse * (rpm / T.Engine.IdleRpm) * dt);

	// Oil pressure: the pump is driven by the engine.
	double bar = std::fmin(O.ReliefBar, (rpm / T.Engine.IdleRpm) * O.BarAtIdle);
	bar *= Clamp(s.OilLevel / O.LowLevel, 0, 1);
	bar *= 1 - O.HotThin * Clamp((s.Temp - 90) / 30, 0, 1);
	// Worn oil and a clogged filter thin it; with the filter off the pump pushes it out there.
	bar *= Clamp(1 - Wd.OilSludge * std::pow(s.OilAge, 2) - Wd.OilClog * std::pow(s.FilterAge, 2), 0, 1);
	// (D3: her oil pump, relief valve, oil filter and big ends.)
	bar = OilPressureFaults(T, t, bar, rpm);
	if (s.FilterOff) bar *= 0.1;
	s.OilPressure += (bar - s.OilPressure) * std::fmin(1.0, dt / O.BuildTime);
	// OIL LEAKS (Docs/OilLeaks.md: six of them, each by its own rule): the level falls; the rear seal's oil
	// soaks her clutch, the head gasket's goes into her water.
	OilLeaks::Step(T, t, dt);
	if (s.OilLevel > 0) s.OilLevel = std::fmax(0.0, s.OilLevel - OilLeakShare(T, t) * dt);
	// OIL STARVATION: running with her oil pressure far down: she heats, her bearings scuff.
	const double starved = e.Running ? Clamp(1 - s.OilPressure / (O.BarAtIdle * O.StarveBelow), 0, 1) : 0;
	if (starved > 0 && !t.IsGone("engine"))
		t.SetFault("engine", "scuff", std::fmin(1.0, t.FaultIn("engine", "scuff") + starved * O.ScuffRate * Clamp(rpm / T.Engine.IdleRpm, 0.3, 3) * dt));

	// COOLING (change set 260): heat into her water from the work, out through her radiator once
	// the thermostat opens. Her radiator is sized for HER engine (VehicleSpec::Cool).
	const auto& KC = T.Cool;
	// (Her fan off her: only the road's air goes through her core.)
	// (D3: her fan is on her fan belt.)
	const double ra = t.IsGone("fan") ? 0 : Clamp(rpm / KC.RatedRpm, 0, 1.3) * belt;
	const double sludge = 1 + Kc.OldOilFriction * std::fmax(s.OilAge, s.FilterAge);
	const double frictionPower = (T.Engine.Friction + T.Engine.FrictionPerRpm * rpm) * (1 + O.ScuffFriction * t.FaultIn("engine", "scuff")) * sludge * (rpm * Pi / 30);
	const double labour = std::fmin(Kc.LabourMost, std::pow(1 / std::fmax(ra, 0.2), Kc.LabourPower));
	const double wearHeat = std::fmax(worn, t.PartWear("engine") * Kc.WornShare);
	const double oilShort = Kc.OilShare * Clamp(1 - s.OilLevel, 0, 1);
	// (D3: a retarded timing and a blown head gasket put more of her work into her water.)
	const double extraHeat = 1 + EngineFaultTuning::TimingHeat * TimingRetard(T, t) / EngineFaultTuning::TimingMost + (GasketBetween(T, t) >= 0 ? EngineFaultTuning::GasketHeat : 0);
	const double heatIn = e.Running ? (Kc.ShaftToCoolant * std::fmax(0.0, shaftPower) * labour * extraHeat + Kc.FrictionToCoolant * frictionPower) * (1 + Kc.Worn * wearHeat + oilShort) +
										  (KC.IdleHeat * rpm) / T.Engine.IdleRpm + (O.StarveHeat * KC.Scale * starved * rpm) / T.Engine.IdleRpm
									: 0;
	const double open = ThermostatOpen(T, t, Clamp((s.Temp - Kc.Thermostat0) / (Kc.Thermostat1 - Kc.Thermostat0), 0, 1));
	// Air through her core: the engine's fan (with her revs) and the road's (with her speed).
	const double ram = std::fabs(t.Speed) / Kc.AirRamFull;
	const double air = std::pow(std::sqrt(ra * ra + ram * ram), Kc.AirPower);
	const double core = (1 - Kc.Clogged * t.PartWear("radiator")) * FinsShare(t);
	// (D3: her water pump moves her water through it.)
	const double ua = e.Running ? KC.Ua * air * core * open * WaterFlow(T, t, rpm) * std::pow(Clamp(s.Coolant, 0, 1), Kc.LevelPower) + KC.StoppedUa * 0.5 : KC.StoppedUa;
	// (V4) A cab heater, switched on: her hot water goes through its matrix too (thermostat or not), its
	// fan blowing her heat into the cab; standing, only what drifts through it.
	const double heater = t.Heater && Kc.Heater > 0 ? KC.Ua * Kc.Heater * (e.Running ? 1.0 : 0.15) : 0.0;
	s.Temp += ((heatIn - (ua + heater) * (s.Temp - Kc.Ambient)) / KC.Capacity) * Kc.SpeedUp * dt;
	s.HeatIn = heatIn;
	s.HeatOut = (ua + heater) * (s.Temp - Kc.Ambient);
	s.CoolUa = ua;
	s.ShaftW = shaftPower;
	s.ThermoOpen = open;
	// (V4) Her oil follows her water, hotter the harder she works (only a gauge reads it).
	{
		// (Her work: her shaft's power over the most her engine makes, from her torque curve.)
		double peak = 0;
		for (const auto& P : T.Engine.TorqueCurve) peak = std::fmax(peak, P[0] * P[1] * 2 * 3.14159265358979 / 60);
		const double work = e.Running && peak > 0 ? Clamp(std::fmax(0.0, shaftPower) / peak, 0, 1) : 0;
		const double want = s.Temp + O.TempRise * work;
		s.OilTemp += (want - s.OilTemp) * std::fmin(1.0, dt / std::fmax(1.0, O.TempLag));
	}
	// (15 Dec: her pressure cap holds her water in until it lifts at VentAt; past it she blows it out of her overflow.)
	if (s.Temp > Kc.VentAt) s.Coolant = std::fmax(0.0, s.Coolant - ((Kc.BoilOff * (s.Temp - Kc.VentAt)) / 10) * dt);
	// A LEAKING RADIATOR: it weeps standing cold, and runs once the water is hot and under pressure.
	if (s.Coolant > 0) s.Coolant = std::fmax(0.0, s.Coolant - CoolantLeakShare(T, t) * dt);
	// (D3: her hoses, water pump and head gasket.)
	if (s.Coolant > 0) s.Coolant = std::fmax(0.0, s.Coolant - HoseLeakShare(T, t) * dt);
	StepEngineParts(T, t, dt, rpm);
}

double OilLeakShare(const VehicleSpec& T, const TruckState& t)
{
	const auto& O = T.Oil;
	// (Dead Iron's single engine leak: kept for a kind whose engine is not in pieces, and for an old save's
	// truck until OilLeaks::Step has made it her sump gasket's.)
	const double leak = t.IsGone("engine") ? 0 : t.FaultIn("engine", "leak");
	double Old = 0;
	if (leak > 0 && t.Systems.OilLevel > 0)
	{
		const double rpm = std::fabs(t.Engine.Rpm);
		Old = leak * (O.LeakStanding + (t.Engine.Running ? (O.LeakRunning - O.LeakStanding) * Clamp(rpm / T.Engine.IdleRpm, 0.5, 2) : 0));
	}
	// The six leaks of an engine in pieces (Docs/OilLeaks.md).
	return Old + OilLeaks::Total(T, t);
}

double CoolantLeakShare(const VehicleSpec& T, const TruckState& t)
{
	const auto& Kc = T.Cooling;
	const double leak = t.FaultIn("radiator", "leak");
	if (leak <= 0 || t.Systems.Coolant <= 0) return 0;
	const double hot = t.Engine.Running ? Clamp((t.Systems.Temp - Kc.Thermostat0) / (Kc.BoilAt - Kc.Thermostat0), 0, 1) : 0;
	return leak * (Kc.LeakCold + (Kc.LeakHot - Kc.LeakCold) * hot);
}

EngineTorques StepEngine(const VehicleSpec& T, const SimWorld& Wd, TruckState& t, double dt, double extraDrag)
{
	const auto& E = T.Engine;
	EngineState& e = t.Engine;
	SystemsState& s = t.Systems;
	const double rpm = e.Rpm;
	double drive = 0;

	// A trailer has no engine.
	if (T.Trailer) return {0, 0};
	// No engine in her (lifted out by crane): nothing turns, nothing fires.
	if (t.IsGone("engine"))
	{
		e.Rpm = 0;
		e.Running = e.Cranking = e.Engaged = false;
		e.Catching = e.Fuel = e.Torque = 0;
		e.Injecting = false;
		e.Firing = 0;
		e.Turbo = 0;
		StepSystems(T, Wd, t, dt, 0, 0, nullptr);
		return {0, 0};
	}

	// The starter: needs the master switch, and batteries that can hold their volts up under its
	// load. If they can't, the solenoid pulls in, the volts collapse, it drops out again: a click.
	double starterCurrent = 0;
	double starterVoltsV = 0;
	bool haveStarterVolts = false;
	StarterPart motor;
	const bool hasMotor = StarterOf(T, t, motor);
	const bool was = e.Engaged;
	e.Cranking = false;
	e.Engaged = false;
	e.SolenoidWait = std::fmax(0.0, e.SolenoidWait - dt);
	if (hasMotor && t.Master && t.Starter && !e.Running && rpm < E.Starter.FreeRpm * 1.5 && e.SolenoidWait <= 0)
	{
		const StarterOut st = StarterOn(T, Wd, s, rpm, motor);
		if (st.Volts < T.Electrics.DropOutVolts)
		{
			e.SolenoidWait = T.Electrics.ClickPeriod;
			starterVoltsV = st.Volts;
			haveStarterVolts = true;
			t.Events |= EvClick;
		}
		else
		{
			e.Engaged = true;
			if (!was) t.Events |= EvClunk;
			e.Cranking = !motor.Seized;
			// (Snow: a cold engine's thick oil drags on the starter, up to a third at -10 C, less as she warms.)
			drive += st.Torque * (1 - 0.33 * Clamp((5 - t.Air) / 15, 0, 1) * (1 - e.Warm));
			starterCurrent = st.Current;
			starterVoltsV = st.Volts;
			haveStarterVolts = true;
		}
	}
	else if (hasMotor && e.SolenoidWait > 0 && t.Master && t.Starter)
	{
		starterVoltsV = StarterOn(T, Wd, s, 0, motor).Volts;
		haveStarterVolts = true;
	}

	// A PETROL engine's spark (Dead Iron sim/ignition.ts): what reaches her plugs at the volts the
	// batteries hold now (the starter drags them down while it cranks). 1 for a diesel: she needs none.
	const bool petrol = T.Engine.Petrol;
	const double volts = haveStarterVolts ? starterVoltsV : s.Volts;
	const double spark = petrol ? SparkShare(T, t, volts) : 1;
	const auto& IG = E.Ignition;

	// Fuel reaches the cylinders only with the pump's stop lever at run and fuel, not air, in the line.
	// (V3: a failed injection pump passes none of the fuel that reaches it.)
	const bool fuelOn = FuelArrives(T, s) && !e.Seized && !InjectionFailed(T, t);
	e.Injecting = fuelOn && rpm > 40;

	// Catching: turned fast enough for long enough, with fuel, she fires (the starter, or a bump start).
	const double water = WaterInFuel(T, t);
	const auto& Wn = E.Worn;
	const double comp = t.FaultIn("engine", "compression");
	const auto& ET = E.Ether;
	const double ether = s.Ether;
	const bool etherFires = ether > 0.02 && rpm > ET.FireRpm;
	// WATER IN HER CYLINDERS (W2): drawn in while she turns with her intake under water; locked
	// solid past `lockAt`; opened up (injectors cracked), each turn blows it out.
	const auto& DR = E.Drown;
	// (A petrol engine has no injectors to crack: a plug out, or screwed out, opens her up. Dead Iron UE.)
	// (A diesel: her injectors cracked, or a glow plug out.)
	const bool open = petrol ? PlugsOpen(T, t) : (s.Cracked || GlowOpen(T, t));
	double drowned = t.FaultIn("engine", "water");
	if (t.Wading > 0 && std::fabs(rpm) > 20)
	{
		const double wasD = drowned;
		drowned = std::fmin(1.0, drowned + DR.Ingest * (std::fabs(rpm) / 1000) * (0.4 + 8 * t.Wading) * dt);
		if (wasD < DR.LockAt && drowned >= DR.LockAt && !open)
		{
			t.Events |= EvKnock;
			if (std::fabs(rpm) > DR.BendRpm) t.SetFault("engine", "compression", std::fmin(1.0, t.FaultIn("engine", "compression") + DR.Bend * std::fmin(2.0, std::fabs(rpm) / DR.BendRpm)));
			if (e.Running)
			{
				e.Running = false;
				e.Catching = 0;
			}
		}
		t.SetFault("engine", "water", drowned);
	}
	if (drowned > 0 && open && std::fabs(rpm) > 5)
	{
		drowned = std::fmax(0.0, drowned - DR.Expel * (std::fabs(rpm) / 60) * dt);
		t.SetFault("engine", "water", drowned);
	}
	const bool locked = drowned >= DR.LockAt && !open;
	// How fast she must turn to fire: worn, faster (less so warm); with the spray, slower.
	// (A petrol engine cold, choke in: her mixture too thin to catch unless she turns far faster.)
	// (E5, Starting.inl: with pumping on, a petrol engine's mixture decides, not her choke alone: too thin, she must
	// turn far faster, as before cold with the choke in; flooded, she will not fire at all, below.)
	StepMixture(T, t, dt);
	const EMixture mix = MixtureOf(T, t);
	// (Her choke out, she starts as she always did: the choke is the old way, and the pedal the new one.)
	const bool thin = IG.Pump.On && petrol ? mix == EMixture::Lean && !t.Stop : ChokeWanted(T, t);
	const bool flooded = petrol && mix == EMixture::Flooded;
	const double fireRpm = E.Starter.FireRpm * (1 + Wn.FireRise * comp * (1 - 0.6 * e.Warm)) * (etherFires ? 1 - ET.FireLess : 1) * (thin && !etherFires ? IG.Choke.ColdFire : 1)
		// (E5: a cold diesel cranked with her pedal partly down fires sooner.)
		* (etherFires ? 1 : ColdThrottleFire(T, t))
		// (A diesel cold with her glow plugs dead: far faster, more so the more are dead.)
		* (etherFires ? 1 : 1 + (E.Glow.ColdFire - 1) * GlowDead(T, t) * (1 - e.Warm))
		// (D3: a petrol engine's timing out, a flooding carburettor hot.)
		* FireRise(T, t)
		// (Snow: cold air, a cold engine: up to a quarter faster at -10 C.)
		* (1 + 0.25 * Clamp((5 - t.Air) / 15, 0, 1) * (1 - e.Warm));
	// (With a plug out she still fires on the others: each cylinder's own plug says, below. A diesel's
	// injectors cracked open her every cylinder.)
	const bool openAll = petrol ? spark <= 0 : s.Cracked;
	if (!e.Running)
	{
		// (Nothing catches a petrol engine with no spark: not her fuel, not the spray.)
		if (rpm > fireRpm && spark > 0 && !openAll && !locked && !(flooded && !etherFires) && ((fuelOn && water < 1) || etherFires)) e.Catching += dt;
		else e.Catching = std::fmax(0.0, e.Catching - dt * 2);
		if (e.Catching >= E.Starter.FireTime)
		{
			e.Running = true;
			e.Catching = 0;
			t.Events |= EvStart;
			// (E5) Caught on the wet side of right (just cleared of a flood): rough, a puff of black smoke.
			if (petrol && IG.Pump.On && t.Systems.Wet > MixtureNeed(T, t) * 0.5 * (1 + IG.Pump.Flood))
			{
				e.Rough = 1;
				t.Events |= EvRichCatch;
			}
		}
	}
	else if (rpm < E.StallRpm || LuggedDead(T, t, rpm))
	{
		// Too slow to keep firing: she dies. Stopped on purpose (the knob) or stalled by the load.
		e.Running = false;
		e.Catching = 0;
		t.Events |= (T.Engine.Petrol ? !t.Master : t.Stop) ? EvStop : EvStall;
	}
	else if (t.FaultIn("engine", "scuff") >= 1)
	{
		// Her bearings gone from running without oil: she locks solid, for good.
		e.Running = false;
		e.Catching = 0;
		t.SetFault("engine", "seized", 1);
		t.Events |= EvKnock;
	}
	else if (s.Temp >= T.Cooling.SeizeAt)
	{
		// Boiled dry and far too hot: the pistons nip up and she stops.
		e.Running = false;
		e.Seized = true;
		e.Catching = 0;
		t.Events |= EvOverheat;
	}
	if (e.Seized && s.Temp < T.Cooling.RestartBelow) e.Seized = false;

	// From cold her firing is uneven until she has run a few seconds; stopped, she forgets it slowly.
	const auto& FS = E.FirstStart;
	e.Warm = Clamp(e.Warm + (e.Running ? dt / FS.WarmTime : -dt / FS.CoolTime), 0, 1);

	// Each cylinder as it comes round either fires or misses (cold; air slugs in the line; water).
	e.Phase += (std::fmax(0.0, rpm) / 60) * (E.Cylinders / 2.0) * dt;
	while (e.Phase >= 1)
	{
		e.Phase -= 1;
		e.Firing++;
		const auto& A = T.FuelSystem.Air;
		const double air = AirInLine(T, s);
		const double spell = Wander(double(e.Firing), A.Spell);
		const double flow = (e.Fuel * std::fmax(0.0, rpm)) / 1000;
		const auto& WA = T.FuelSystem.Water;
		const double wet = water >= 1 ? 1 : Clamp(water * (WA.MissBase + WA.MissLoad * flow) * spell * 2, 0, 0.97);
		// (A petrol engine cold fires evenly on her choke's rich mixture, and misses on a thin one if it goes in too soon.)
		const double coldMiss = petrol ? FS.MissCold * (t.Stop ? IG.Choke.ColdEven : IG.Choke.ColdThin) : FS.MissCold;
		// (A gummed carburettor starves her at tick-over, less as she is opened up.)
		const double starved = petrol ? t.FaultIn("carburettor", "gummed") * IG.Carb.GumMiss * Clamp(1 - std::fmax(0.0, rpm) / IG.Carb.GumClears, 0, 1) : 0;
		const int cyl = int(e.Firing % int64_t(std::max(1, E.Cylinders)));
		// (D3: her injectors, valves, head gasket, carburettor and fuel supply, Docs/EngineFaults.md.)
		const double miss = std::fmax((1 - e.Warm) * (coldMiss + Wn.MissCold * comp) + Clamp(air * (A.MissBase + A.MissLoad * flow) * spell * 2, 0, 0.97) + (TooRich(T, t) ? IG.Choke.RichMiss : 0) + starved, wet) +
							ExtraMiss(T, t, cyl, rpm, e.Fuel);
		// A petrol engine: this cylinder fires only if its spark gets there (the cap tracks some to earth) and its own plug sparks.
		const bool lit = !petrol || (SparkAtLead(T, t, volts) >= IG.Spark.Fires && Chance(double(e.Firing) * 0.731 + 5.0) >= CapTracks(t) && LeadSparks(T, t, cyl) && PlugFires(T, t, cyl));
		// A diesel: a cylinder whose glow plug is dead misses more while she is cold; one whose glow plug is out is open.
		const double glowMiss = !petrol && !GlowWorks(T, t, cyl) ? (1 - e.Warm) * E.Glow.ColdMiss : 0;
		e.Hit = lit && (Chance(double(e.Firing)) >= miss + glowMiss || etherFires) && (petrol ? true : (!s.Cracked && GlowSealed(T, t, cyl))) && !locked;
		// Each intake stroke draws some of the spray in. Too much and it goes off all at once: a knock.
		if (etherFires)
		{
			if (s.Ether > ET.KnockAbove)
			{
				t.Events |= EvKnock;
				t.SetFault("engine", "compression", std::fmin(1.0, t.FaultIn("engine", "compression") + ET.Wear));
			}
			s.Ether = std::fmax(0.0, s.Ether - ET.Use);
		}
	}
	e.Rough += ((e.Running && !e.Hit ? 1 : 0) - e.Rough) * std::fmin(1.0, dt / 0.35);
	// (E5) A cold diesel given too much pedal as she catches: rough and hunting until she warms.
	if (e.Running) e.Rough = std::fmax(e.Rough, ColdThrottleRough(T, t));

	// The governor: full fuel `droopRpm` below the revs asked for, none at or above them; the rack follows with a short lag.
	double want = 0;
	if (e.Running && fuelOn) want = Clamp((GovernedRpm(T, t) - rpm) / E.DroopRpm, 0, 1);
	e.Fuel += (want - e.Fuel) * std::fmin(1.0, dt / 0.06);
	if (!e.Running) e.Fuel = 0;
	// What her burning has caught up with (a worn engine's puff of smoke reads it).
	if (e.Running)
	{
		const double from = e.HasSettled ? e.Settled : e.Fuel;
		e.Settled = from + (e.Fuel - from) * std::fmin(1.0, dt / E.OldSmoke.Lag);
	}
	else e.Settled = 0;
	e.HasSettled = true;
	// What burns: the governor's fuel, as far as the air in her cylinders will burn it. The fuel first
	// makes up her own friction, so at full fuel what is left at the flywheel is her curve.
	// (D3: a clogged air filter chokes her.)
	const double burnt = std::fmin(e.Fuel, AirLimit(T, rpm, BoostOf(e)) * AirShare(T, t));
	const double friction = (E.Friction + E.FrictionPerRpm * std::fabs(rpm)) * (1 + T.Oil.ScuffFriction * t.FaultIn("engine", "scuff"));
	const double derate = HeatDerate(T, s);
	const double combustion = e.Hit ? (burnt * (1 - Wn.Power * comp) + (etherFires ? ET.Torque : 0)) * (FullTorqueOf(T, rpm) + friction) * derate * PowerShare(T, t, rpm, e.Fuel) : 0;
	drive += combustion;
	StepTurbo(T, e, rpm, e.Running ? burnt : 0, dt);

	// The cooling is handed the work at the flywheel: what the fuel gives less what her own friction takes.
	const double atFlywheel = std::fmax(0.0, combustion - friction);
	StepSystems(T, Wd, t, dt, atFlywheel * RadPerSec(std::fmax(0.0, rpm)), starterCurrent, haveStarterVolts ? &starterVoltsV : nullptr);

	// Stopped, she is harder to turn (compression); nipped up hot, much harder; seized or locked with water, solid.
	const bool seizedSolid = t.FaultIn("engine", "seized") > 0.5 || locked;
	// (Dead Iron UE, vehicle upgrades) An exhaust brake shuts her exhaust while she runs with her foot
	// off: it holds her back hardest at the top of her revs, and not at all at her idle.
	const bool footOff = std::fmax(t.Throttle, t.HandThrottle) <= T.Clutch.ThrottleOn;
	const double exhaust = E.ExhaustBrake > 0 && e.Running && footOff ? E.ExhaustBrake * Clamp((rpm - E.IdleRpm) / std::fmax(1.0, E.MaxRpm - E.IdleRpm), 0, 1) : 0;
	const double drag = seizedSolid ? E.SeizedDrag : friction + (e.Running ? 0 : E.StoppedDrag * (open ? 0.2 : 1) * (1 - Wn.DragLess * comp) * (e.Seized ? 4 : 1)) + extraDrag + exhaust;
	return {drive, drag};
}

double StepClutch(const VehicleSpec& T, TruckState& t, double slipRpm, double dt)
{
	const auto& C = T.Clutch;
	EngineState& e = t.Engine;
	const double grip = RunningGear::ClutchGrip(t) * OilLeaks::ClutchGrip(T, t);
	// (E4, Shift.inl) An automatic change holding her clutch down: it goes out quickly and stays out.
	if (t.Shift.Holding)
	{
		e.Clutch = std::fmax(RunningGear::ClutchHeld(t), e.Clutch - dt / 0.12);
		e.Locked = false;
		return t.Shift.InMesh == 0 ? 0 : e.Clutch * C.Capacity * grip;
	}
	// (E6) The player's own foot on the pedal: the plate follows it, whatever she is doing (stall her, slip her,
	// bump-start her). Let up off the bite, she is fully in.
	if (t.ClutchPedal >= 0)
	{
		const double want = std::fmax(PedalEngage(t.ClutchPedal), RunningGear::ClutchHeld(t));
		e.Clutch += (want - e.Clutch) * std::fmin(1.0, dt / 0.04);
		if (t.Shift.InMesh == 0) return 0;
		if (e.Clutch > 0.98 && std::fabs(slipRpm) < 15) e.Locked = true;
		if (e.Clutch < 0.5) e.Locked = false;
		return e.Clutch * C.Capacity * grip;
	}
	if (t.Shift.InMesh == 0)
	{
		// Neutral: nothing to carry; it sits ready, fully in.
		e.Clutch = 1;
		e.Locked = false;
		return 0;
	}
	if (!e.Running)
	{
		// Engine stopped: in, so she's held in gear and can be bump-started.
		e.Clutch = std::fmin(1.0, e.Clutch + dt / C.TakeUpTime);
		e.Locked = true;
		return e.Clutch * C.Capacity * RunningGear::ClutchGrip(t) * OilLeaks::ClutchGrip(T, t);
	}
	const double throttle = std::fmax(t.Throttle, t.HandThrottle);
	const double idle = T.Engine.IdleRpm;
	double target;
	if (throttle > C.ThrottleOn)
	{
		target = 1;
		// Still taking up the drive: ease off if the revs are being dragged down.
		if (!e.Locked) target = Clamp((e.Rpm - C.BiteRpm) / C.BiteBand, 0, 1);
	}
	else
	{
		// Foot off: stay in for engine braking, let go as the revs come down to idle (judged by the
		// faster of the engine and what the wheels turn the gearbox at); a firm brake lets it go.
		const double wheelRpm = e.Rpm - slipRpm;
		target = std::fmax(e.Rpm, wheelRpm) > idle + C.ReleaseAboveIdle && t.Brake < C.BrakeOut ? 1 : 0;
		if (target == 0) e.Locked = false;
	}
	// (Shift.inl) Just changed from one gear to the next: the clutch comes up at the change's pace, then it is done.
	ShiftState& sh = t.Shift;
	// (18 Dec 2026) Foot off too: a change down made while slowing comes up at the change's pace, so the engine is
	// taken to the lower gear's revs at once (heard), not slipped up over a pull-away's take-up as the truck drags.
	if (sh.Rejoin && (e.Locked || target <= 0)) sh.Rejoin = false;
	const double rate = dt / (sh.Rejoin ? std::fmax(0.1, std::fmin(C.TakeUpTime, sh.RejoinTime)) : C.TakeUpTime);
	e.Clutch += Clamp(target - e.Clutch, -rate * 4, rate);
	// (D4, RunningGear.h) A plate rusted to the flywheel never lets go.
	e.Clutch = std::fmax(e.Clutch, RunningGear::ClutchHeld(t));
	// Locked up: fully in and no longer slipping.
	if (e.Clutch > 0.98 && std::fabs(slipRpm) < 15) e.Locked = true;
	if (e.Clutch < 0.5) e.Locked = false;
	// (D4) A worn plate slips under load; (D3L) oil from a leaking rear seal on it grips less (Docs/OilLeaks.md).
	return e.Clutch * C.Capacity * RunningGear::ClutchGrip(t) * OilLeaks::ClutchGrip(T, t);
}
} // namespace DeadIronSim

// The engine's smaller parts (fault-finding stage D3).
#include "EngineParts.inl"
// (Engine plan E4-E6, 14 Dec 2026) Gear changes with a real pause and the player's clutch; starting by feel.
#include "Shift.inl"
#include "Starting.inl"
