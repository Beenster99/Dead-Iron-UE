#include "Fix/Service.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/EngineModel.h"
#include "Vehicle/RunningGear.h"

namespace DeadIronFix
{
namespace ServiceDetail
{
double Clamp01(double X) { return std::clamp(X, 0.0, 1.0); }
double ClampTo(double X, double Lo, double Hi) { return std::clamp(X, Lo, Hi); }
bool HasRadiator(const TruckState& T) { return !T.IsGone("radiator"); }
} // namespace ServiceDetail

EBleed PrimerStroke(const FixSpec& S, TruckState& T, FixState& F, double Amount)
{
	const auto& Fs = S.Truck->FuelSystem;
	DeadIronSim::SystemsState& s = T.Systems;
	const double Moved = std::min(s.Tank, S.Stroke * ServiceDetail::Clamp01(Amount));
	if (s.BleedOpen) F.BleedStrokes++;
	if (Moved <= 0)
	{
		if (s.BleedOpen) F.BleedFlow = 0;
		return EBleed::Nothing;
	}
	if (s.BleedOpen)
	{
		// Fuel from the tank pushes the air out at the screw: air, through spitting froth, to solid fuel.
		s.Primed = std::min(1.0, s.Primed + Moved / Fs.Line);
		s.Tank -= Moved;
		F.BleedFlow = s.Primed;
		if (s.Primed >= Fs.SolidAt) return EBleed::Fuel;
		return s.Primed >= Fs.FireAt ? EBleed::Froth : EBleed::Air;
	}
	// Screw shut: the air has nowhere to go and the primer goes hard after a few strokes.
	if (s.Primed < S.ShutLimit)
	{
		const double Gain = std::min(S.ShutLimit - s.Primed, (Moved / Fs.Line) * 0.3);
		s.Primed += Gain;
		s.Tank -= Gain * Fs.Line;
	}
	return EBleed::Hard;
}

bool SetBleed(TruckState& T, FixState& F, bool bOpen)
{
	if (!F.bBonnetOpen || T.Systems.BleedOpen == bOpen) return false;
	T.Systems.BleedOpen = bOpen;
	if (bOpen)
	{
		F.BleedStrokes = 0;
		F.BleedFlow = 0;
	}
	return true;
}

bool OilStopLever(FixState& F)
{
	if (!F.bBonnetOpen) return false;
	F.bStopOiled = true;
	return true;
}

bool WorkStopLever(const FixSpec& S, TruckState& T, FixState& F, double Amount)
{
	DeadIronSim::SystemsState& s = T.Systems;
	if (!F.bBonnetOpen || !s.StopSeized) return false;
	F.StopFree = std::min(1.0, F.StopFree + std::fabs(Amount) * (F.bStopOiled ? S.StopWorkOiled : S.StopWorkDry));
	if (F.StopFree < 1) return false;
	s.StopSeized = false;
	return true;
}

double TankLitres(const FixSpec& S, const TruckState& T)
{
	return T.Spec && T.Spec->FuelSystem.Capacity > 0 ? T.Spec->FuelSystem.Capacity : S.Capacity;
}

bool RightFuel(const TruckState& T, const std::string& Kind)
{
	const bool bPetrol = T.Spec && T.Spec->Engine.Petrol;
	return Kind == "petrol" ? bPetrol : Kind == "jerry" ? !bPetrol : true;
}

double RoomFor(const FixSpec& S, const TruckState& T, const FixState& F, const std::string& Kind)
{
	const DeadIronSim::SystemsState& s = T.Systems;
	// (Each engine takes its own fuel: diesel from the green can, petrol from the red. The wrong one won't go in.)
	if ((Kind == "jerry" || Kind == "petrol") && F.bFuelCap && RightFuel(T, Kind)) return std::max(0.0, TankLitres(S, T) - s.Tank);
	if (Kind == "water" && F.bRadCap && ServiceDetail::HasRadiator(T)) return std::max(0.0, (1 - s.Coolant) * S.Tools.Radiator);
	if (Kind == "engineOil" && F.bOilCap && !T.IsGone("engine")) return std::max(0.0, (1 - s.OilLevel) * S.Tools.Sump);
	// (The running gear's fillers, Docs/RunningGear.md "Topping up and bleeding": gear oil into the gearbox's level
	// plug, else the rear axle's; brake fluid into the reservoir.)
	if (T.Spec && Kind == "gearOil" && F.bGearPlug && !T.IsGone("gearbox"))
		return std::max(0.0, (1 - DeadIronSim::RunningGear::GearboxLevel(T)) * DeadIronSim::RunningGear::GearboxLitres(*T.Spec));
	if (T.Spec && Kind == "gearOil" && F.bAxlePlug && !T.IsGone("axle1"))
		return std::max(0.0, (1 - DeadIronSim::RunningGear::AxleLevel(T, 1)) * DeadIronSim::RunningGear::AxleLitres(*T.Spec));
	if (T.Spec && Kind == "brakeFluid" && F.bBrakeCap && !T.IsGone("masterCylinder"))
		return std::max(0.0, (1 - DeadIronSim::RunningGear::BrakeFluidLevel(T)) * DeadIronSim::RunningGear::BrakeFluidLitres(*T.Spec));
	return 0;
}

double Pour(const FixSpec& S, TruckState& T, FixState& F, const std::string& Kind, double Litres)
{
	const double Poured = std::clamp(Litres, 0.0, RoomFor(S, T, F, Kind));
	if (Poured <= 0) return 0;
	DeadIronSim::SystemsState& s = T.Systems;
	if (Kind == "gearOil" && F.bGearPlug && !T.IsGone("gearbox")) DeadIronSim::RunningGear::TopUpGearbox(*T.Spec, T, Poured);
	else if (Kind == "gearOil") DeadIronSim::RunningGear::TopUpAxle(*T.Spec, T, 1, Poured);
	else if (Kind == "brakeFluid") DeadIronSim::RunningGear::TopUpBrakeFluid(*T.Spec, T, Poured);
	else if (Kind == "jerry" || Kind == "petrol") s.Tank += Poured;
	else if (Kind == "water")
	{
		// Fresh water mixed with what is left in her: her coolant is as worn as the mix (Sim/Fix/Drain.h).
		const double Add = Poured / S.Tools.Radiator;
		const double Left = std::max(0.0, s.Coolant);
		s.CoolantAge = Left + Add > 0 ? (s.CoolantAge * Left) / (Left + Add) : 0;
		s.Coolant = std::min(1.0, s.Coolant + Add);
	}
	else
	{
		// Fresh oil mixed with what is left in her: her oil is as worn as the mix.
		const double Add = Poured / S.Tools.Sump;
		const double Left = std::max(0.0, s.OilLevel);
		s.OilAge = Left + Add > 0 ? (s.OilAge * Left) / (Left + Add) : 0;
		s.OilLevel = std::min(1.0, s.OilLevel + Add);
	}
	return Poured;
}

bool SetBooster(TruckState& T, FixState& F, bool bOn)
{
	if (bOn && !F.bLocker) return false;
	if (F.bBooster == bOn) return false;
	F.bBooster = bOn;
	T.Systems.Boost = bOn;
	return true;
}

double TakeBatteriesOut(TruckState& T, FixState& F)
{
	if (!F.bLocker || F.bBatteriesOut || F.bBooster) return -1;
	const double Was = ServiceDetail::Clamp01(T.Systems.Charge);
	F.bBatteriesOut = true;
	T.Systems.Charge = 0;
	if (!T.Engine.Running) T.Systems.Volts = 0;
	return Was;
}

bool PutBatteriesIn(TruckState& T, FixState& F, double Charge)
{
	if (!F.bLocker || !F.bBatteriesOut) return false;
	F.bBatteriesOut = false;
	T.Systems.Health = 1;
	T.Systems.Charge = ServiceDetail::Clamp01(Charge);
	if (!T.Engine.Running) T.Systems.Volts = DeadIronSim::RestVolts(*T.Spec, T.Systems);
	return true;
}

bool FitBatteries(TruckState& T, FixState& F)
{
	if (!F.bLocker || F.bBatteriesOut) return false;
	T.Systems.Health = 1;
	T.Systems.Charge = 1;
	if (!T.Engine.Running) T.Systems.Volts = DeadIronSim::RestVolts(*T.Spec, T.Systems);
	return true;
}

bool Inflate(const FixSpec& S, TruckState& T, int Wheel, double Seconds)
{
	if (Wheel < 0 || Wheel >= int(T.Wheels.size())) return false;
	const std::string Slot = "wheel" + std::to_string(Wheel);
	if (T.IsGone(Slot.c_str()) || T.FaultIn(Slot.c_str(), "noTyre") >= 0.5 || T.FaultIn(Slot.c_str(), "broken") >= 0.5) return false;
	auto& W = T.Wheels[Wheel];
	if (W.Pressure >= 1) return false;
	W.Pressure = ServiceDetail::Clamp01(W.Pressure + S.Tools.PumpPerSecond * ServiceDetail::ClampTo(Seconds, 0, 0.5));
	return true;
}

bool Deflate(const FixSpec& S, TruckState& T, int Wheel, double Seconds)
{
	if (Wheel < 0 || Wheel >= int(T.Wheels.size())) return false;
	const std::string Slot = "wheel" + std::to_string(Wheel);
	if (T.IsGone(Slot.c_str()) || T.FaultIn(Slot.c_str(), "noTyre") >= 0.5 || T.FaultIn(Slot.c_str(), "broken") >= 0.5) return false;
	auto& W = T.Wheels[Wheel];
	if (W.Pressure <= 0) return false;
	W.Pressure = ServiceDetail::Clamp01(W.Pressure - S.Tools.LetDownPerSecond * ServiceDetail::ClampTo(Seconds, 0, 0.5));
	return true;
}

bool SetInjectors(const FixSpec& S, TruckState& T, FixState& F, bool bOpen)
{
	if (!S.Truck || S.Truck->Engine.Petrol || !F.bBonnetOpen || T.IsGone("engine") || T.Systems.Cracked == bOpen) return false;
	T.Systems.Cracked = bOpen;
	return true;
}

bool SetDrain(TruckState& T, FixState& F, bool bOpen)
{
	if (!F.bBonnetOpen || T.IsGone("fuelFilter") || T.Systems.DrainOpen == bOpen) return false;
	T.Systems.DrainOpen = bOpen;
	return true;
}

bool DryStarter(const FixSpec& S, TruckState& T, FixState& F, double Seconds)
{
	if (!F.bBonnetOpen || T.IsGone("starter")) return false;
	const double Damp = T.FaultIn("starter", "damp");
	if (Damp <= 0) return false;
	T.SetFault("starter", "damp", std::max(0.0, Damp - S.Tools.DispersantRate * std::max(0.0, Seconds)));
	return true;
}

bool SetCap(TruckState& T, FixState& F, const std::string& Which, bool bOpen)
{
	bool* Cap = Which == "fuelCap" ? &F.bFuelCap : Which == "radCap" ? &F.bRadCap : Which == "oilCap" ? &F.bOilCap : Which == "locker" ? &F.bLocker
		: Which == "dipstick" ? &F.bDipstick : Which == "gearPlug" ? &F.bGearPlug : Which == "axlePlug" ? &F.bAxlePlug
		: Which == "brakeCap" ? &F.bBrakeCap : nullptr;
	if (!Cap || *Cap == bOpen) return false;
	// (Under the bonnet: the radiator's cap, the oil filler, the dipstick and the brake fluid reservoir.)
	if (bOpen && (Which == "radCap" || Which == "oilCap" || Which == "dipstick" || Which == "brakeCap") && !F.bBonnetOpen) return false;
	if (Which == "gearPlug" && T.IsGone("gearbox")) return false;
	if (Which == "axlePlug" && T.IsGone("axle1")) return false;
	if (Which == "brakeCap" && T.IsGone("masterCylinder")) return false;
	if (Which == "radCap" && !ServiceDetail::HasRadiator(T)) return false;
	*Cap = bOpen;
	// (The booster's leads come off with the lid shut on them? No: Dead Iron leaves them on; the lid shuts over the leads.)
	return true;
}

EBrakeBleed BleedNipple(const FixSpec& S, TruckState& T, double Seconds)
{
	if (!T.Spec || T.IsGone("masterCylinder") || DeadIronSim::RunningGear::BrakeFluidLevel(T) < 0.05) return EBrakeBleed::Nothing;
	const double Share = std::clamp(Seconds, 0.0, 0.5) / std::max(0.5, S.Tools.BleedFull);
	DeadIronSim::RunningGear::BleedBrakes(*T.Spec, T, Share);
	return T.FaultIn("masterCylinder", "air") > 0.02 ? EBrakeBleed::Air : EBrakeBleed::Fluid;
}

double GearPlugLevel(const TruckState& T) { return T.IsGone("gearbox") ? 0 : DeadIronSim::RunningGear::GearboxLevel(T); }
double AxlePlugLevel(const TruckState& T) { return T.IsGone("axle1") ? 0 : DeadIronSim::RunningGear::AxleLevel(T, 1); }
double ReservoirLevel(const TruckState& T) { return T.IsGone("masterCylinder") ? 0 : DeadIronSim::RunningGear::BrakeFluidLevel(T); }

bool StepFix(const FixSpec& S, TruckState& T, FixState& F)
{
	bool bPulled = false;
	if (F.bBooster && std::fabs(T.Speed) > S.Tools.BoosterSlipSpeed)
	{
		F.bBooster = false;
		bPulled = true;
	}
	T.Systems.Boost = F.bBooster;
	// Her bonnet shut over her dipstick: it goes home first (0.9.0, the person: its stick stood out through the
	// Wayfarer's shut bonnet, and couldn't be got at to put back).
	if (!F.bBonnetOpen) F.bDipstick = false;
	return bPulled;
}

double MultimeterVolts(const TruckState& T)
{
	// (Charging, the dynamo holds her system up; otherwise what the batteries give, with any load on them now.)
	return T.Systems.Volts;
}

Gauges GaugeReadings(const FixSpec& S, const TruckState& T, const FixState& F)
{
	Gauges G;
	const auto& s = T.Systems;
	G.Rpm = std::fabs(T.Engine.Rpm);
	G.Oil = s.OilPressure;
	if (!T.Master) return G;
	G.Coolant = std::max(40.0, s.Temp);
	G.Volts = s.Volts;
	G.Fuel = F.FuelSender >= 0 ? F.FuelSender : s.Tank / TankLitres(S, T);
	G.LampOil = s.OilPressure < S.Tools.OilWarn;
	G.LampTemp = s.Temp >= S.Tools.TempWarn;
	G.LampCharge = !T.Engine.Running;
	return G;
}

double DipstickMark(const TruckState& T) { return T.IsGone("engine") ? 0 : ServiceDetail::Clamp01(T.Systems.OilLevel); }

double CoolantLevel(const TruckState& T) { return ServiceDetail::HasRadiator(T) ? ServiceDetail::Clamp01(T.Systems.Coolant) : 0; }

// (D3) Black smoke from a dribbling injector or a flooding carburettor; white steam from a blown head gasket.
double EngineFaultSmokeBlack(const FixSpec& S, const TruckState& T)
{
	const auto& K = *S.Truck;
	double B = 0;
	for (int c = 0; c < K.Engine.Cylinders; c++) B = std::max(B, DeadIronSim::InjectorDribble(K, T, c));
	B = std::max(B, T.FaultIn("carburettor", "float") * (K.Engine.Petrol ? 1.0 : 0.0));
	return 0.55 * ServiceDetail::Clamp01(B) * (0.5 + 0.5 * ServiceDetail::Clamp01(T.Engine.Fuel * 2));
}
double EngineFaultSmokeWhite(const FixSpec& S, const TruckState& T)
{
	return DeadIronSim::GasketBetween(*S.Truck, T) >= 0 ? 0.5 : 0.0;
}

Smoke ExhaustSmoke(const FixSpec& S, const TruckState& T)
{
	const auto& K = *S.Truck;
	const auto& e = T.Engine;
	const double Rpm = std::fabs(e.Rpm);
	const bool bPetrol = K.Engine.Petrol;
	// Cranking: unburnt fuel as a white cloud if fuel is arriving, none if it isn't.
	if (!e.Running) return {e.Injecting ? std::clamp(Rpm / 140, 0.25, 0.9) * (bPetrol ? 0.2 : 1) : 0, 0};
	const auto& O = S.OldSmoke;
	// A worn engine smokes grey, oil burnt past her rings: some of each.
	const double Worn = T.FaultIn("engine", "compression") * S.WornSmoke * (0.4 + e.Fuel);
	// An old engine, by how worn the engine in her now is.
	const double Old = std::clamp((T.PartWear("engine") - O.Clean) / (1 - O.Clean), 0.0, 1.0);
	const double Haze = Old * O.Haze * (0.55 + 0.45 * (1 - e.Fuel)) * (0.7 + 0.3 * ServiceDetail::Clamp01(Rpm / K.Engine.MaxRpm));
	const double Settled = e.HasSettled ? e.Settled : e.Fuel;
	const double Puff = Old * O.Puff * (bPetrol ? O.Petrol : 1) * ServiceDetail::Clamp01((e.Fuel - Settled) / O.Step);
	const double Kind = bPetrol ? O.Petrol : 1;
	// Cold, in her first seconds: unburnt fuel as white mist.
	const double Cold = (1 - e.Warm) * 0.9 * (O.ColdSound + (1 - O.ColdSound) * Old) * Kind;
	const double White = ServiceDetail::Clamp01(Cold + e.Rough * 0.6 + Worn + Haze);
	const double Lug = std::clamp(1.25 - Rpm / 1400, 0.35, 1.0);
	// Fuel beyond what the air can burn (a turbocharger still catching up) goes out unburnt.
	double Air = 1;
	if (K.Engine.Turbo.Gain > 0)
	{
		const auto& B = K.Engine.Turbo;
		const double x = ServiceDetail::Clamp01((Rpm - B.SpoolRpm) / (B.FullRpm - B.SpoolRpm));
		const double Steady = x * x * (3 - 2 * x);
		Air = std::min(1.0, (1 + B.Gain * e.Turbo * e.Turbo) / (1 + B.Gain * Steady));
	}
	// (D3: a clogged air filter chokes her too, Docs/EngineFaults.md.)
	Air *= DeadIronSim::AirShare(K, T);
	const double Unburnt = std::max(0.0, e.Fuel - Air);
	const double From = 0.8 - O.Early * Old;
	const double Black = std::max({ServiceDetail::Clamp01((e.Fuel - From) / 0.2) * Lug * (O.Sound + (1 - O.Sound) * Old) * Kind,
		ServiceDetail::Clamp01(Unburnt / 0.3), Worn * 0.6, Haze * 0.15, Puff, EngineFaultSmokeBlack(S, T),
		// (Engine plan E5, Starting.inl) A petrol engine just caught on the wet side of a flood: the neat fuel in her
		// goes out black for the second or two it takes to burn off.
		bPetrol ? ServiceDetail::Clamp01(T.Systems.Wet / std::max(1e-6, DeadIronSim::MixtureNeed(K, T)) - 1.2) * 0.9 : 0.0});
	// (D3: a blown head gasket's steam.)
	return {std::max(White, EngineFaultSmokeWhite(S, T)), Black};
}

EOut DrainOut(const TruckState& T)
{
	if (!T.Systems.DrainOpen || T.IsGone("fuelFilter")) return EOut::Nothing;
	if (T.FaultIn("fuelFilter", "water") > 0) return EOut::Water;
	return T.Systems.Tank > 0 ? EOut::Fuel : EOut::Nothing;
}

double BowlWater(const TruckState& T) { return T.IsGone("fuelFilter") ? 0 : ServiceDetail::Clamp01(T.FaultIn("fuelFilter", "water")); }

EOut InjectorSpit(const FixSpec& S, const TruckState& T, double Rpm)
{
	if (!T.Systems.Cracked || std::fabs(Rpm) < 40 || T.IsGone("engine")) return EOut::Nothing;
	if (T.FaultIn("engine", "water") > 0) return EOut::Water;
	return S.Truck && DeadIronSim::FuelArrives(*S.Truck, T.Systems) ? EOut::Fuel : EOut::Air;
}

double StarterDamp(const TruckState& T) { return T.IsGone("starter") ? 0 : ServiceDetail::Clamp01(T.FaultIn("starter", "damp")); }

double CompressionAt(const FixSpec& S, const TruckState& T, int Cylinder, double Rpm)
{
	// A cylinder's own share of her wear, 0.5 .. 1, fixed by her id (Dead Iron wearShare, FNV-1a).
	uint32_t h = 2166136261u;
	const std::string Key = T.Id + ":" + std::to_string(Cylinder);
	for (unsigned char c : Key) h = (h ^ c) * 16777619u;
	const double Share = 0.5 + 0.5 * double(h % 1000) / 999.0;
	double Worn = T.FaultIn("engine", "compression") * Share;
	// (D3: a burnt valve or a blown head gasket on this cylinder.)
	if (S.Truck) Worn = std::max(Worn, DeadIronSim::CylinderLeak(*S.Truck, T, Cylinder));
	return S.CompressionSound * (1 - Worn) * ServiceDetail::Clamp01((std::fabs(Rpm) - 20) / (S.CompressionFullAt - 20));
}
} // namespace DeadIronFix

// What the engine tests read (fault-finding stage D3).
#include "Fix/EngineTests.inl"
