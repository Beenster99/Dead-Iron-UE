// What the engine's smaller parts' faults do (EngineParts.h). Included at the end of Engine.cpp only.
#include "EngineParts.h"

namespace DeadIronSim
{
namespace EnginePartsDetail
{
double C01(double x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
// How hot she is, 0 cold .. 1 at her thermostat's full opening and above.
double Hot(const VehicleSpec& T, const TruckState& t)
{
	const auto& Kc = T.Cooling;
	return C01((t.Systems.Temp - 40) / std::fmax(1.0, Kc.Thermostat1 - 40));
}
int Cyls(const VehicleSpec& T) { return std::max(1, T.Engine.Cylinders); }
} // namespace EnginePartsDetail
using namespace EnginePartsDetail;
using namespace EngineFaultTuning;

double AirShare(const VehicleSpec&, const TruckState& t)
{
	if (t.IsGone("airFilter")) return 1;
	return 1 - CloggedAir * C01(t.FaultIn("airFilter", "clogged"));
}

double Unfiltered(const VehicleSpec& T, const TruckState& t)
{
	if (T.Trailer) return 0;
	const bool HasFilter = T.HasSlot("airFilter") || t.FitIn("airFilter");
	if (!HasFilter) return 0;
	if (t.IsGone("airFilter") || t.IsGone("intakeHose")) return 1;
	return C01(t.FaultIn("intakeHose", "split"));
}

double BearingWear(const TruckState& t) { return t.IsGone("engine") ? 0 : C01(t.FaultIn("engine", "bearings")); }

double OilPressureFaults(const VehicleSpec& T, const TruckState& t, double bar, double rpm)
{
	if (T.HasSlot("oilPump") && t.IsGone("oilPump")) return 0;
	if (T.HasSlot("reliefValve") && t.IsGone("reliefValve")) return bar * 0.05;
	const double hot = Hot(T, t);
	const double revs = C01((rpm - T.Engine.IdleRpm) / std::fmax(1.0, T.Engine.MaxRpm - T.Engine.IdleRpm));
	// A worn pump: worst hot (thin oil slips past its gears), worst at tick-over.
	bar *= 1 - PumpWorn * C01(t.FaultIn("oilPump", "worn")) * (0.55 + 0.45 * hot) * (1 - 0.35 * revs);
	// Worn big ends let it out through their clearances: hot, it all goes.
	bar *= 1 - BearingBar * BearingWear(t) * (0.3 + 0.7 * hot);
	// A blocked filter's bypass opens: the pressure drop across it rises with her revs.
	bar *= 1 - FilterBypass * C01(t.FaultIn("oilFilter", "blocked")) * (0.3 + 0.7 * revs);
	// (V3) The pickup's screen in her sump sludged up: the pump can't draw enough, worst hot (thin oil) and revved.
	bar *= 1 - PickupStarve * C01(t.FaultIn("sump", "pickup")) * (0.4 + 0.6 * hot) * (0.6 + 0.4 * revs);
	// A relief valve stuck open bleeds it back to the sump: never more than a little over her idle pressure.
	const double stuck = C01(t.FaultIn("reliefValve", "stuck"));
	if (stuck > 0)
	{
		const double cap = T.Oil.BarAtIdle * (1 - (1 - ReliefStuckBar) * stuck) + T.Oil.ReliefBar * (1 - stuck);
		bar = std::fmin(bar, cap);
	}
	return bar;
}

double FuelToFilter(const VehicleSpec&, const TruckState& t)
{
	double s = 1;
	s *= 1 - WeakPump * C01(t.FaultIn("fuelPump", "weak"));
	s *= 1 - BlockedGauze * C01(t.FaultIn("tankGauze", "blocked"));
	// (V3) A line crushed flat under her (a jack or a rock): fuel squeezes past, not enough at load.
	s *= 1 - CrushedLine * C01(t.FaultIn("fuelLine", "crushed"));
	// (Gunner) Her electric fuel pump dead: nothing comes.
	if (FuelPumpDead(t)) s = 0;
	return s;
}

bool FuelPumpDead(const TruckState& t) { return !t.IsGone("fuelPump") && t.FaultIn("fuelPump", "dead") > 0.5; }

double ManifoldBlow(const TruckState& t) { return t.IsGone("cylinderHead") ? 0 : C01(t.FaultIn("cylinderHead", "manifold")); }

bool InjectionFailed(const VehicleSpec& T, const TruckState& t)
{
	return !T.Engine.Petrol && !t.IsGone("injection") && t.FaultIn("injection", "failed") > 0.5;
}

double FuelSupply(const VehicleSpec& T, const TruckState& t)
{
	double s = FuelToFilter(T, t);
	// (V3) Her final filter's element choked: past the point a cracked pipe shows.
	s *= 1 - BlockedFinal * C01(t.FaultIn("fuelFilter", "blocked"));
	if (T.Engine.Petrol) s *= 1 - BlockedJet * C01(t.FaultIn("carburettor", "jet"));
	return s;
}

double FuelDemand(const VehicleSpec& T, const TruckState&, double rpm, double fuel)
{
	return C01(fuel) * C01(std::fabs(rpm) / std::fmax(1.0, T.Engine.MaxRpm));
}

double FuelLineAir(const VehicleSpec&, const TruckState& t) { return LineAir * C01(t.FaultIn("fuelLine", "perished")); }

std::string InjectorPlace(int Cyl) { return "injector" + std::to_string(Cyl); }

double InjectorDribble(const VehicleSpec& T, const TruckState& t, int Cyl)
{
	if (T.Engine.Petrol) return 0;
	return C01(t.FaultIn(InjectorPlace(Cyl).c_str(), "dribble"));
}

std::string LeadPlace(int Cyl) { return "lead" + std::to_string(Cyl); }

double SparkAtCoil(const VehicleSpec& T, const TruckState& t, double Volts)
{
	if (!T.Engine.Petrol || !t.Master) return 0;
	if (t.IsGone("coil") || t.IsGone("distributor") || t.IsGone("points")) return 0;
	if (t.FaultIn("coil", "dead") > 0.5) return 0;
	const auto& S = T.Engine.Ignition.Spark;
	const double v = C01((Volts - S.NoVolts) / std::fmax(1e-6, S.LowVolts - S.NoVolts));
	const double weak = 1 - WeakCoilHot * C01(t.FaultIn("coil", "weak")) * Hot(T, t);
	const double cond = t.IsGone("condenser") ? 1 - CondenserSpark : 1 - CondenserSpark * C01(t.FaultIn("condenser", "failed"));
	// Her points: dirty and burnt (Dead Iron's own "points" on the distributor, and the points as a part of their own).
	const double pts = 1 - std::fmax(t.FaultIn("distributor", "points"), t.FaultIn("points", "burnt"));
	return v * C01(weak) * cond * C01(pts);
}

bool LeadSparks(const VehicleSpec& T, const TruckState& t, int Cyl)
{
	if (!T.Engine.Petrol) return false;
	if (t.IsGone("rotor") || t.IsGone("distCap") || t.FaultIn("rotor", "cracked") > 0.5) return false;
	const std::string L = LeadPlace(Cyl);
	if (T.HasSlot("leads") && t.IsGone(L.c_str())) return false;
	return t.FaultIn(L.c_str(), "bad") < 0.5;
}

double TimingRetard(const VehicleSpec& T, const TruckState& t)
{
	if (!T.Engine.Petrol) return 0;
	return TimingMost * C01(t.FaultIn("distributor", "timing"));
}

int GasketBetween(const VehicleSpec& T, const TruckState& t)
{
	// Blown between cylinder k and k + 1: the head's fault "gasket<k>".
	for (int k = 0; k + 1 < Cyls(T); k++)
		if (t.FaultIn("cylinderHead", ("gasket" + std::to_string(k)).c_str()) > 0) return k;
	return -1;
}

double CylinderLeak(const VehicleSpec& T, const TruckState& t, int Cyl)
{
	double L = ValveLeak * C01(t.FaultIn("cylinderHead", ("valve" + std::to_string(Cyl)).c_str()));
	const int G = GasketBetween(T, t);
	if (G >= 0 && (Cyl == G || Cyl == G + 1)) L = std::fmax(L, GasketLeak);
	return C01(L);
}

double BeltDrive(const VehicleSpec& T, const TruckState& t, double rpm)
{
	if (!T.HasSlot("fanBelt") && !t.FitIn("fanBelt")) return 1;
	if (t.IsGone("fanBelt") || t.FaultIn("fanBelt", "snapped") > 0.5) return 0;
	const double revs = C01(std::fabs(rpm) / std::fmax(1.0, T.Engine.MaxRpm));
	return 1 - BeltSlip * C01(t.FaultIn("fanBelt", "slack")) * revs;
}

double WaterFlow(const VehicleSpec& T, const TruckState& t, double rpm)
{
	if (T.HasSlot("waterPump") && t.IsGone("waterPump")) return 0;
	// Water still moves a little by itself as it heats (thermosyphon), belt or no belt.
	const double belt = BeltDrive(T, t, rpm);
	const double pump = 1 - PumpFlow * C01(t.FaultIn("waterPump", "failed"));
	return 0.12 + 0.88 * belt * pump;
}

double FinsShare(const TruckState& t) { return 1 - FinsBlock * C01(t.FaultIn("radiator", "fins")); }

double ThermostatOpen(const VehicleSpec& T, const TruckState& t, double open)
{
	if (T.HasSlot("thermostat") && t.IsGone("thermostat")) return 1;
	const double shut = C01(t.FaultIn("thermostat", "shut"));
	const double wide = C01(t.FaultIn("thermostat", "open"));
	if (shut > 0) open = std::fmin(open, 1 - (1 - ShutOpen) * shut);
	if (wide > 0) open = std::fmax(open, OpenOpen * wide);
	return open;
}

double HoseLeakShare(const VehicleSpec& T, const TruckState& t)
{
	if (t.Systems.Coolant <= 0 || T.Trailer) return 0;
	const bool run = t.Engine.Running;
	const double hot = run ? Hot(T, t) : 0.15 * Hot(T, t);
	double L = 0;
	// A hose off, or the pump off: she pours out.
	for (const char* H : {"hoseTop", "hoseBottom", "waterPump"})
		if (T.HasSlot(H) && t.IsGone(H)) L += 0.02;
	L += HoseWeep * hot * (C01(t.FaultIn("hoseTop", "perished")) + C01(t.FaultIn("hoseBottom", "perished")));
	L += run ? PumpWeep * C01(t.FaultIn("waterPump", "failed")) : 0;
	// (V3) The pump's seal weeping: a drip from its tell-tale hole while she runs, more when hot (pressure).
	L += run && !t.IsGone("waterPump") ? SealWeep * (0.3 + 0.7 * hot) * C01(t.FaultIn("waterPump", "leaking")) : 0;
	L += run ? GasketPush * (GasketBetween(T, t) >= 0 ? 1 : 0) : 0;
	return L;
}

double ExtraMiss(const VehicleSpec& T, const TruckState& t, int Cyl, double rpm, double fuel)
{
	double m = 0;
	const double cold = 1 - t.Engine.Warm;
	// Starved: her pump, gauze or jet can't keep up with what she asks.
	const double over = FuelDemand(T, t, rpm, fuel) - FuelSupply(T, t);
	if (over > 0) m += StarveMiss * over;
	if (T.Engine.Petrol)
	{
		// A flooding carburettor: too rich, more so hot (the fuel boils over into her throat).
		m += FloatRich * C01(t.FaultIn("carburettor", "float")) * (0.5 + 0.5 * Hot(T, t));
		// (A bad lead's cylinder gets no spark: the firing's `lit` says so.)
	}
	else
		m += DribbleMiss * InjectorDribble(T, t, Cyl);
	m += ValveMiss * C01(t.FaultIn("cylinderHead", ("valve" + std::to_string(Cyl)).c_str()));
	// A sticking valve hangs open cold, on whichever cylinder it is (the first: one is enough to hear).
	if (Cyl == 0) m += StickMiss * C01(t.FaultIn("cylinderHead", "sticking")) * cold;
	const int G = GasketBetween(T, t);
	if (G >= 0 && (Cyl == G || Cyl == G + 1)) m += GasketMiss;
	return C01(m);
}

double FireRise(const VehicleSpec& T, const TruckState& t)
{
	double r = 1;
	if (T.Engine.Petrol)
	{
		r *= 1 + (TimingFire - 1) * C01(t.FaultIn("distributor", "timing"));
		r *= 1 + (FloatFire - 1) * C01(t.FaultIn("carburettor", "float")) * Hot(T, t);
	}
	return r;
}

double PowerShare(const VehicleSpec& T, const TruckState& t, double rpm, double fuel)
{
	double p = 1;
	if (T.Engine.Petrol) p *= 1 - TimingPower * C01(t.FaultIn("distributor", "timing"));
	// (Gunner) What revs ask of her valves and carburettor: worn followers lift short, a split diaphragm's piston
	// stays down and chokes her; both worst at the top of her revs, hardly felt at tick-over.
	const double top = C01(std::fabs(rpm) / std::fmax(1.0, T.Engine.MaxRpm));
	if (T.Engine.Petrol) p *= 1 - DiaphragmPower * C01(t.FaultIn("carburettor", "diaphragm")) * top;
	if (!t.IsGone("engine")) p *= 1 - FollowerPower * C01(t.FaultIn("engine", "followers")) * (0.25 + 0.75 * top);
	p *= 1 - ManifoldPower * ManifoldBlow(t);
	// Her supply caps what she can burn: the rack asks for more than arrives.
	const double demand = FuelDemand(T, t, rpm, fuel);
	const double supply = FuelSupply(T, t);
	if (demand > supply && demand > 1e-6) p *= C01(supply / demand);
	return p;
}

void StepEngineParts(const VehicleSpec& T, TruckState& t, double dt, double rpm)
{
	if (T.Trailer || t.IsGone("engine")) return;
	SystemsState& s = t.Systems;
	const bool run = t.Engine.Running;
	// A perished fuel line draws air in: running, through the pump's suction; standing, the fuel drains back.
	const double air = FuelLineAir(T, t);
	if (air > 0) s.Primed = std::fmax(0.0, s.Primed - air * (run ? 1.0 : 0.25) * dt);
	if (!run) return;
	const double revs = std::fabs(rpm) / std::fmax(1.0, T.Engine.IdleRpm);
	// Dust past a split hose or no filter wears her rings.
	const double dust = Unfiltered(T, t);
	if (dust > 0) t.SetFault("engine", "compression", std::fmin(1.0, t.FaultIn("engine", "compression") + DustWear * dust * revs * dt));
	// A blocked oil filter's bypass sends dirty oil to her bearings.
	const double blocked = C01(t.FaultIn("oilFilter", "blocked"));
	if (blocked > 0) t.SetFault("engine", "bearings", std::fmin(1.0, BearingWear(t) + BearingFromDirt * blocked * revs * dt));
	// A failed condenser lets her points arc: they burn.
	if (T.Engine.Petrol && t.FaultIn("condenser", "failed") > 0 && !t.IsGone("points"))
		t.SetFault("points", "burnt", std::fmin(1.0, t.FaultIn("points", "burnt") + CondenserBurn * revs * dt));
}
} // namespace DeadIronSim
