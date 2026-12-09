// What the engine tests read (EngineTests.h). Included at the end of Service.cpp only.
#include "Fix/EngineTests.h"

#include "Vehicle/EngineModel.h"

namespace DeadIronFix
{
namespace EngineTestsDetail
{
double C01(double x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
int Cyls(const FixSpec& S) { return S.Truck ? std::max(1, S.Truck->Engine.Cylinders) : 4; }
bool Running(const TruckState& T) { return T.Engine.Running; }
} // namespace EngineTestsDetail
using namespace EngineTestsDetail;

double OilGaugeBar(const TruckState& T) { return T.IsGone("engine") ? 0 : T.Systems.OilPressure; }

const char* OilGaugeAnswer(const FixSpec& S, double Bar, bool bRevved)
{
	const double Idle = S.Truck ? S.Truck->Oil.BarAtIdle : 1.5;
	if (Bar < 0.15 * Idle) return "none";
	// Revved, a sound engine's pressure climbs well over its idle pressure, towards the relief valve's.
	const double Good = bRevved ? 1.35 * Idle : 0.7 * Idle;
	return Bar >= Good ? "good" : "low";
}

EListen ListenAt(const FixSpec& S, const TruckState& T, const std::string& Where)
{
	if (!Running(T)) return EListen::Nothing;
	const auto* K = S.Truck;
	if (Where == "bottom") return DeadIronSim::BearingWear(T) > 0.3 ? EListen::Knock : EListen::Quiet;
	if (Where == "top")
	{
		if (T.FaultIn("cylinderHead", "sticking") > 0.3) return EListen::Tap;
		return EListen::Quiet;
	}
	if (Where == "waterPump") return T.FaultIn("waterPump", "failed") > 0.3 ? EListen::Whine : EListen::Quiet;
	if (Where == "intake") return K && DeadIronSim::Unfiltered(*K, T) > 0.3 && !T.IsGone("airFilter") ? EListen::Hiss : EListen::Quiet;
	if (Where == "exhaust")
	{
		for (int c = 0; K && c < Cyls(S); c++)
			if (T.FaultIn("cylinderHead", ("valve" + std::to_string(c)).c_str()) > 0.3) return EListen::Puff;
		return EListen::Quiet;
	}
	return EListen::Quiet;
}

const char* ListenName(EListen L)
{
	switch (L)
	{
	case EListen::Knock: return "knock";
	case EListen::Tap: return "tap";
	case EListen::Whine: return "whine";
	case EListen::Hiss: return "hiss";
	case EListen::Puff: return "puff";
	case EListen::Nothing: return "nothing";
	default: return "quiet";
	}
}

std::string LookAtPart(const TruckState& T, const std::string& Place)
{
	// The faults a look shows, by the part they are on (the first that is there).
	static const std::pair<const char*, const char*> Shows[] = {
		{"airFilter", "clogged"}, {"intakeHose", "split"}, {"oilFilter", "blocked"}, {"tankGauze", "blocked"},
		{"hoseTop", "perished"}, {"hoseBottom", "perished"}, {"fuelLine", "perished"}, {"distCap", "cracked"},
		{"rotor", "cracked"}, {"points", "burnt"}, {"oilPump", "worn"}, {"reliefValve", "stuck"},
		{"fanBelt", "snapped"}, {"fanBelt", "slack"}, {"thermostat", "shut"}, {"thermostat", "open"},
		{"waterPump", "failed"}, {"condenser", "failed"}, {"coil", "weak"}, {"coil", "dead"},
		{"carburettor", "float"}, {"carburettor", "jet"}, {"carburettor", "gummed"}, {"cylinderHead", "sticking"},
		// (V3, Docs/V3.md M3b)
		{"fuelLine", "crushed"}, {"fuelFilter", "blocked"}, {"injection", "failed"}, {"waterPump", "leaking"}, {"radiator", "fins"}, {"sump", "pickup"},
	};
	for (const auto& S : Shows)
		if (Place == S.first && T.FaultIn(S.first, S.second) > 0.3) return S.second;
	if (Place.rfind("injector", 0) == 0 && T.FaultIn(Place.c_str(), "dribble") > 0.3) return "dribble";
	if (Place.rfind("lead", 0) == 0 && T.FaultIn(Place.c_str(), "bad") > 0.3) return "bad";
	if (Place == "cylinderHead")
	{
		for (int c = 0; c < 12; c++)
		{
			if (T.FaultIn("cylinderHead", ("valve" + std::to_string(c)).c_str()) > 0.3) return "burnt";
			if (T.FaultIn("cylinderHead", ("gasket" + std::to_string(c)).c_str()) > 0.3) return "gasket";
		}
	}
	return "good";
}

double CrackFlow(const FixSpec& S, const TruckState& T, double Rpm, double Fuel)
{
	if (!S.Truck) return 0;
	const auto& K = *S.Truck;
	if (T.Systems.Tank <= 0.5 || std::fabs(Rpm) < 40) return 0;
	if (T.IsGone("fuelPump") || T.IsGone("fuelLine") || T.IsGone("tankGauze")) return 0;
	// The pump's delivery at these revs against what she asks: a strong flow while it keeps up.
	const double Supply = DeadIronSim::FuelToFilter(K, T);
	const double Ask = std::max(0.35, DeadIronSim::FuelDemand(K, T, Rpm, std::max(Fuel, 0.6)));
	return C01(Supply / Ask) * C01(std::fabs(Rpm) / 120);
}

bool CrackFroth(const TruckState& T) { return T.FaultIn("fuelLine", "perished") > 0.3; }

int PrimeStrokes(const FixSpec& S, const TruckState& T)
{
	// From dry, a sound line fills in her own number of strokes (FixSpec Stroke a stroke); a blocked gauze
	// lets only a dribble through each.
	const double Per = std::max(1e-3, S.Stroke * (1 - 0.85 * C01(T.FaultIn("tankGauze", "blocked"))));
	return int(std::ceil((S.Truck ? S.Truck->FuelSystem.SolidAt : 0.9) / Per));
}

double CutOutDrop(const FixSpec& S, const TruckState& T, int Cyl)
{
	if (!S.Truck || !Running(T)) return 0;
	const auto& K = *S.Truck;
	const int N = Cyls(S);
	// Each working cylinder carries its share of her idle; cut it out and she drops by about that share.
	double Works = 1;
	if (K.Engine.Petrol) Works = DeadIronSim::LeadSparks(K, T, Cyl) && DeadIronSim::PlugFires(K, T, Cyl) ? 1 : 0;
	else Works = 1 - DeadIronSim::InjectorDribble(K, T, Cyl);
	Works *= 1 - DeadIronSim::CylinderLeak(K, T, Cyl);
	return K.Engine.IdleRpm * 1.4 / N * C01(Works);
}

bool CarbWet(const TruckState& T) { return T.FaultIn("carburettor", "float") > 0.3 && !T.IsGone("carburettor"); }

ESpark SparkTesterCoil(const FixSpec& S, const TruckState& T, double Volts)
{
	if (!S.Truck || !S.Truck->Engine.Petrol) return ESpark::None;
	const double Sp = DeadIronSim::SparkAtCoil(*S.Truck, T, Volts);
	const double Fires = S.Truck->Engine.Ignition.Spark.Fires;
	return Sp <= 0.05 ? ESpark::None : Sp < std::max(Fires, 0.6) ? ESpark::Weak : ESpark::Strong;
}

ESpark SparkTesterLead(const FixSpec& S, const TruckState& T, double Volts, int Cyl)
{
	if (!S.Truck || !S.Truck->Engine.Petrol) return ESpark::None;
	if (!DeadIronSim::LeadSparks(*S.Truck, T, Cyl)) return ESpark::None;
	const double Sp = DeadIronSim::SparkAtLead(*S.Truck, T, Volts) * (1 - 0.6 * C01(DeadIronSim::CapTracks(T)));
	const double Fires = S.Truck->Engine.Ignition.Spark.Fires;
	return Sp <= 0.05 ? ESpark::None : Sp < std::max(Fires, 0.6) ? ESpark::Weak : ESpark::Strong;
}

const char* SparkName(ESpark Sp) { return Sp == ESpark::Strong ? "strong" : Sp == ESpark::Weak ? "weak" : "none"; }

double TimingLightLate(const TruckState& T)
{
	if (!Running(T) || !T.Spec) return 0;
	return DeadIronSim::TimingRetard(*T.Spec, T);
}

double PointsGapThou(const TruckState& T)
{
	const double Burnt = std::max(T.FaultIn("points", "burnt"), T.FaultIn("distributor", "points"));
	return 15 - 9 * C01(Burnt);
}

bool PointsPitted(const TruckState& T) { return std::max(T.FaultIn("points", "burnt"), T.FaultIn("distributor", "points")) > 0.3; }

double HoseTemp(const FixSpec& S, const TruckState& T, bool bTop)
{
	if (!S.Truck) return 15;
	const auto& Kc = S.Truck->Cooling;
	const double Temp = T.Systems.Temp;
	if (T.Systems.Coolant <= 0.05) return std::min(Temp, 60.0);
	if (bTop) return Temp;
	// The bottom hose: what comes back from the radiator. With the thermostat shut nothing goes through it
	// (it stays near the air's warmth); with water moving freely it is a good deal cooler than the top.
	const double Open = DeadIronSim::ThermostatOpen(*S.Truck, T, C01((Temp - Kc.Thermostat0) / std::max(1.0, Kc.Thermostat1 - Kc.Thermostat0)));
	const double Flow = DeadIronSim::WaterFlow(*S.Truck, T, std::fabs(T.Engine.Rpm));
	const double Through = C01(Open * Flow * 1.4);
	const double Cool = Kc.Ambient + (Temp - Kc.Ambient) * 0.25;
	return Through < 0.08 ? Kc.Ambient + (Temp - Kc.Ambient) * 0.12 : Temp - (Temp - Cool) * C01(Through) * 0.5;
}

double BeltGiveMm(const TruckState& T)
{
	if (T.IsGone("fanBelt") || T.FaultIn("fanBelt", "snapped") > 0.5) return -1;
	return 12 + 28 * C01(T.FaultIn("fanBelt", "slack"));
}

bool RadiatorBubbles(const TruckState& T) { return T.Engine.Running && T.Spec && DeadIronSim::GasketBetween(*T.Spec, T) >= 0; }

bool HoseWet(const FixSpec& S, const TruckState& T, bool bTop)
{
	(void)S;
	const char* H = bTop ? "hoseTop" : "hoseBottom";
	// It weeps once she has been hot (her water's temperature over the thermostat's opening).
	return T.FaultIn(H, "perished") > 0.3 && T.Systems.Temp > (T.Spec ? T.Spec->Cooling.Thermostat0 - 5 : 70);
}

bool SetTiming(TruckState& T, double Seconds)
{
	const double Now = T.FaultIn("distributor", "timing");
	if (Now <= 0 || T.IsGone("distributor")) return false;
	const double Next = std::max(0.0, Now - 0.5 * std::max(0.0, Seconds));
	T.SetFault("distributor", "timing", Next);
	return Next <= 0.02;
}

bool OilValveStems(TruckState& T)
{
	if (!T.IsGone("rockerCover") && !T.IsGone("cylinderHead")) return false;
	if (T.FaultIn("cylinderHead", "sticking") <= 0) return false;
	T.SetFault("cylinderHead", "sticking", 0);
	return true;
}
DeadIronSim::FFaultNoise FaultNoises(const DeadIronSim::VehicleSpec& Spec, const TruckState& T)
{
	DeadIronSim::FFaultNoise N;
	auto On = [&](const char* Slot, const char* Fault) { return T.IsGone(Slot) ? 0.0 : C01(T.FaultIn(Slot, Fault)); };
	N.Knock = DeadIronSim::BearingWear(T);
	N.Tap = On("cylinderHead", "sticking");
	N.Whine = On("waterPump", "failed");
	N.Slip = BeltGiveMm(T) < 0 ? 0.0 : On("fanBelt", "slack");
	N.Hiss = On("intakeHose", "split");
	for (int c = 0; c < std::max(1, Spec.Engine.Cylinders); c++)
	{
		N.Puff = std::max(N.Puff, On("cylinderHead", ("valve" + std::to_string(c)).c_str()));
		// (The soundscape's hints, Sim/TruckSound/FaultLayers.h.)
		N.Nail = std::max(N.Nail, On(DeadIronSim::InjectorPlace(c).c_str(), "dribble"));
		N.Gasket = std::max(N.Gasket, On("cylinderHead", ("gasket" + std::to_string(c)).c_str()));
		N.Spark = std::max(N.Spark, On(DeadIronSim::LeadPlace(c).c_str(), "bad"));
	}
	N.Spark = std::max({N.Spark, On("coil", "weak"), On("condenser", "failed"), On("points", "burnt"), C01(DeadIronSim::CapTracks(T))});
	N.Lean = On("carburettor", "jet");
	N.Rich = std::max(On("airFilter", "clogged"), On("carburettor", "float"));
	return N;
}

} // namespace DeadIronFix
