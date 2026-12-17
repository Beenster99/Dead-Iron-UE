// Running gear faults (RunningGear.h), D4. Included at the end of Truck.cpp (not built on its own, as
// Wading.inl), so every test and module that builds the truck sim from Truck.cpp gets it without listing
// another file.
#include "RunningGear.h"

#include <algorithm>
#include <cmath>

#include "Truck.h"
#include "VehicleSpec.h"

namespace DeadIronSim
{
namespace RunningGear
{
// (Named: Unreal builds several .cpp files as one.)
namespace RunGearDetail
{
double Clamp01(double X) { return X < 0 ? 0 : (X > 1 ? 1 : X); }
std::string Num(const char* Stem, int I) { return std::string(Stem) + std::to_string(I); }
double In(const TruckState& t, const std::string& Place, const char* Fault) { return t.IsGone(Place.c_str()) ? 0.0 : t.FaultIn(Place.c_str(), Fault); }
int NWheels(const TruckState& t) { return int(std::min<size_t>(6, t.Wheels.size())); }
bool Heavy(const VehicleSpec& T) { return T.Mass > 2500; }

// ---- how the faults act (Docs/RunningGear.md has the reasons for each number) ----
// Electrics: a worn dynamo's brushes, a dead regulator: no charge; a corroded earth halves it and dims the lamps.
constexpr double EarthCharge = 0.55, EarthDim = 0.45, EarthStarter = 0.3;
// An overcharge: her volts read this much over her charging volts, and her batteries boil (health a second).
constexpr double OverVolts = 0.22, BoilRate = 1.0 / 2400.0;
// The clutch: a worn plate grips this share at its worst; a stuck one holds fully in. Driving against the
// brakes in gear (revs up, wheels held) frees a stuck plate after this much work (s at full effort).
constexpr double WornGrip = 0.32, FreeWork = 4.0;
// A worn synchro: on the overrun (foot off, the wheels driving the engine) above this speed, she jumps out of
// gear after this long.
constexpr double JumpSpeed = 2.0, JumpAfter = 1.5;
// A low gearbox wears its synchros (share a second of driving, only once more than half its oil is gone).
constexpr double LowWearsSynchro = 1.0 / 36000.0;
// A worn hub bearing: its drag (N m at full wear, plus with load) and how fast it heats.
constexpr double BearingNm = 60.0, HubHeatRate = 2.6, HubCool = 1.0 / 240.0;
// (V3 M7) A bent propeller shaft: its drag on each wheel it drives (N m at full, plus with the wheel's spin,
// at most ShaftMostNm), and the wheel speed (rad/s) at which its shake is full.
constexpr double ShaftNm = 10.0, ShaftNmPerOmega = 2.0, ShaftMostNm = 100.0, ShaftShakeOmega = 30.0;
// (V3 M7b) Air-assisted brakes (Docs/V3.md M7b). The governor cuts the compressor out at AirOut bar (120 lb/sq in)
// and in again at AirIn (100); the help is full from AirFull (80) and the low air buzzer's at AirLow (60); with no
// air the hydraulics alone give AirNone of the bite. A sound compressor fills the tank at AirFill bar a second
// per 1000 rpm against an empty tank, less as it fills (to nothing at AirBack bar); a worn one this share less.
// The tank's own seep (bar a second at cut-out), a leaking line's at its worst, and the air one full push spends.
constexpr double AirOut = 8.27, AirIn = 6.9, AirFull = 5.5, AirLow = 4.14, AirNone = 0.35;
constexpr double AirFill = 0.19, AirBack = 10.5, WornFill = 0.8, AirSeep = 0.0008, LineLeak = 0.1, AirPush = 0.22;
constexpr double PsiPerBar = 14.5038;
// Brakes: a worn shoe bites this share; an oily one this; air in the system this; and as the fluid runs out the
// pedal goes to the floor (below LowFluid of the reservoir left).
constexpr double WornBite = 0.25, OilyBite = 0.25, AirBite = 0.45, LowFluid = 0.35;
// A seized shoe drags this share of her rusted-brake drag (and never wears free), and drums heat with work.
constexpr double SeizedShare = 0.22, DrumHeatRate = 0.45, DrumCool = 1.0 / 300.0;
// Leaks, litres a second at full: a perished hose (more with the pedal down), a half shaft seal (more turning),
// a damper's last oil.
constexpr double HoseRest = 0.00003, HosePressed = 0.0012, SealRest = 0.000015, SealTurning = 0.00012, DamperLeak = 0.000004;
// A half shaft seal's oil reaches the shoes: oily a second of leaking at full.
constexpr double OilsShoes = 1.0 / 900.0;
// Steering: a worn ball joint's play and a worn box's (share of full lock), and how far she wanders in it.
constexpr double EndPlay = 0.045, BoxPlay = 0.11, WanderShare = 0.6, WanderRate = 0.35;
// Suspension: a broken leaf leaves the spring this share as stiff; a leaked damper this share.
constexpr double LeafStiff = 0.55, DamperLeft = 0.18;

double AirAssistOf(const TruckState& t, bool bKit)
{
	if (!bKit) return 1.0;
	return AirNone + (1 - AirNone) * Clamp01(t.Run.Air / AirFull);
}

double Bite(const TruckState& t)
{
	const double Air = In(t, "masterCylinder", "air");
	const double Missing = In(t, "masterCylinder", "low");
	const double Left = 1 - Missing;
	// With fluid in the reservoir the pedal works; as it runs dry it goes to the floor.
	const double Fluid = Left >= LowFluid ? 1.0 : Clamp01(Left / LowFluid);
	return (1 - AirBite * Clamp01(Air)) * Fluid;
}
} // namespace RunGearDetail
using namespace RunGearDetail;

std::string HubPlace(int Wheel) { return Num("hub", Wheel); }
std::string DrumPlace(int Wheel) { return Num("drum", Wheel); }
std::string ShoesPlace(int Wheel) { return Num("shoes", Wheel); }
std::string HosePlace(int Wheel) { return Num("brakeHose", Wheel); }
std::string DamperPlace(int Wheel) { return Num("damper", Wheel); }
std::string ShacklePlace(int Wheel) { return Num("shackle", Wheel); }
std::string SpringPlace(int Wheel) { return Num("spring", Wheel); }
std::string HalfShaftPlace(int Wheel) { return Num("halfShaft", Wheel); }
std::string JointPlace(int Shaft) { return Num("joint", Shaft); }
std::string AxlePlace(int Wheel) { return Num("axle", Wheel / 2); }
std::string TrackRodEndPlace(int Side) { return Num("trackRodEnd", Side); }

bool HasHalfShaft(const VehicleSpec& T, int Wheel) { return !T.Tracked && Wheel >= 2 && Wheel < (T.HasRear2 ? 6 : 4); }

double GearboxLitres(const VehicleSpec& T) { return Heavy(T) ? 4.5 : 2.5; }
double AxleLitres(const VehicleSpec& T) { return Heavy(T) ? 2.8 : 1.6; }
double BrakeFluidLitres(const VehicleSpec& T) { return Heavy(T) ? 0.6 : 0.4; }

double GearboxLevel(const TruckState& t) { return 1 - Clamp01(t.FaultIn("gearbox", "low")); }
double AxleLevel(const TruckState& t, int Axle) { return 1 - Clamp01(t.FaultIn(Num("axle", Axle).c_str(), "low")); }
double BrakeFluidLevel(const TruckState& t) { return 1 - Clamp01(t.FaultIn("masterCylinder", "low")); }

namespace RunGearDetail
{
double Fill(TruckState& t, const std::string& Place, double Full, double Litres)
{
	if (Litres <= 0 || t.IsGone(Place.c_str())) return 0;
	const double Missing = Clamp01(t.FaultIn(Place.c_str(), "low"));
	const double Taken = std::min(Litres, Missing * Full);
	t.SetFault(Place.c_str(), "low", Clamp01(Missing - Taken / Full));
	return Taken;
}
} // namespace RunGearDetail

double TopUpGearbox(const VehicleSpec& T, TruckState& t, double Litres) { return Fill(t, "gearbox", GearboxLitres(T), Litres); }
double TopUpAxle(const VehicleSpec& T, TruckState& t, int Axle, double Litres) { return Fill(t, Num("axle", Axle), AxleLitres(T), Litres); }
double TopUpBrakeFluid(const VehicleSpec& T, TruckState& t, double Litres) { return Fill(t, "masterCylinder", BrakeFluidLitres(T), Litres); }

double BleedBrakes(const VehicleSpec& T, TruckState& t, double Share)
{
	if (Share <= 0 || t.IsGone("masterCylinder")) return 0;
	// A full bleed pushes a quarter of the reservoir through; it can't draw air back in while fluid is in it.
	const double Full = BrakeFluidLitres(T);
	const double Left = BrakeFluidLevel(t);
	if (Left < 0.05) return 0;
	const double Use = std::min(Left, 0.25 * Clamp01(Share));
	t.SetFault("masterCylinder", "low", Clamp01(1 - (Left - Use)));
	const double Air = t.FaultIn("masterCylinder", "air");
	if (Air > 0) t.SetFault("masterCylinder", "air", Clamp01(Air - Share * 1.05));
	return Use * Full;
}

// ---- electrics ----
double ChargeShare(const TruckState& t)
{
	// (Brushes worn past half make no contact at all.)
	const double Brushes = Clamp01(In(t, "charging", "brushes"));
	double S = Brushes > 0.5 ? 0.0 : 1 - Brushes;
	if (In(t, "regulator", "dead") > 0.5 || t.IsGone("regulator")) S = 0;
	S *= 1 - (1 - EarthCharge) * Clamp01(In(t, "earthStrap", "corroded"));
	// (No earth strap at all: the dynamo has no way home.)
	if (t.IsGone("earthStrap")) S *= 0.2;
	return Clamp01(S);
}

bool Overcharging(const TruckState& t) { return In(t, "regulator", "stuck") > 0.5 && ChargeShare(t) > 0.5; }

double ChargingVolts(const VehicleSpec& T, const TruckState& t, double ChargeVolts)
{
	(void)T;
	if (Overcharging(t)) return ChargeVolts * (1 + OverVolts);
	return ChargeVolts;
}

void AfterCharging(const VehicleSpec& T, TruckState& t, bool bCharging, double dt)
{
	if (!bCharging) return;
	SystemsState& s = t.Systems;
	const double Share = ChargeShare(t);
	if (Share < 1)
	{
		// Take back what wasn't given (it was capped at her health: never below where it started).
		s.Charge = std::fmax(0.0, s.Charge - T.Electrics.ChargeRate * dt * (1 - Share));
		// Her volts: what the dynamo still makes, down to her batteries' own.
		const double Rest = T.Electrics.RestVolts0 + (T.Electrics.RestVolts1 - T.Electrics.RestVolts0) * Clamp01(s.Charge);
		s.Volts = Rest + (T.Electrics.ChargeVolts - Rest) * Share;
	}
	if (Overcharging(t))
	{
		s.Volts = ChargingVolts(T, t, T.Electrics.ChargeVolts);
		// The batteries boil: they hold less and less.
		s.Health = std::fmax(0.2, s.Health - BoilRate * dt);
		s.Charge = std::fmin(s.Charge, s.Health);
	}
}

double EarthDrag(const TruckState& t)
{
	const double C = Clamp01(In(t, "earthStrap", "corroded"));
	return t.IsGone("earthStrap") ? 1.0 : C * EarthStarter;
}

bool LampLit(const TruckState& t, int Side) { return t.Master && t.Lights && LampWorks(t, Side); }

bool LampWorks(const TruckState& t, int Side)
{
	if (In(t, "fuse0", "blown") > 0.5 || t.IsGone("fuse0")) return false;
	const std::string Bulb = Side ? "bulbR" : "bulbL";
	if (t.IsGone(Bulb.c_str()) || In(t, Bulb, "dead") > 0.5) return false;
	if (t.IsGone(Side ? "lampR" : "lampL")) return false;
	return true;
}

bool WorkLampsLit(const TruckState& t)
{
	return t.Master && t.WorkLights && In(t, "fuse1", "blown") < 0.5 && !t.IsGone("fuse1");
}

double LampBright(const VehicleSpec& T, const TruckState& t)
{
	const double Full = T.Electrics.RestVolts1 > 0 ? T.Electrics.RestVolts1 : 24.0;
	const double Volts = Clamp01(t.Systems.Volts / Full);
	const double Earth = 1 - EarthDim * Clamp01(In(t, "earthStrap", "corroded"));
	// (A lamp is bright from about 85 % of her volts, dim and yellow below.)
	return Clamp01((Volts - 0.5) / 0.35) * Earth;
}

// ---- clutch and gearbox ----
double ClutchGrip(const TruckState& t)
{
	const double Worn = Clamp01(In(t, "clutch", "worn"));
	return 1 - (1 - WornGrip) * Worn;
}

double ClutchHeld(const TruckState& t) { return In(t, "clutch", "stuck") > 0.05 ? 1.0 : 0.0; }

double ReleaseNoise(const TruckState& t)
{
	const double W = Clamp01(In(t, "releaseBearing", "worn"));
	if (W <= 0 || !t.Engine.Running) return 0;
	// The bearing presses on the clutch's springs only while the clutch is out.
	return W * Clamp01((0.9 - t.Engine.Clutch) / 0.6);
}

// ---- the driveline ----
bool WheelDriven(const TruckState& t, int Wheel)
{
	if (Wheel < 2 || Wheel >= 6) return true;
	if (In(t, HalfShaftPlace(Wheel), "broken") > 0.5 || t.IsGone(HalfShaftPlace(Wheel).c_str())) return false;
	// An open differential: the broken side's gear spins free and the other wheel gets nothing either.
	const int Partner = Wheel ^ 1;
	if (!DiffLockIn(t) && (In(t, HalfShaftPlace(Partner), "broken") > 0.5 || t.IsGone(HalfShaftPlace(Partner).c_str()))) return false;
	return true;
}

double BearingDrag(const VehicleSpec& T, const TruckState& t, int Wheel)
{
	if (Wheel < 0 || Wheel >= NWheels(t)) return 0;
	const double W = Clamp01(In(t, HubPlace(Wheel), "worn"));
	if (W <= 0) return 0;
	const double Load = t.Wheels[size_t(Wheel)].Load;
	return W * (BearingNm + 0.004 * Load) * (Heavy(T) ? 1.5 : 1.0);
}

bool LinkageBent(const TruckState& t) { return In(t, "gearbox", "linkage") > 0.5; }
bool DiffLockIn(const TruckState& t) { return t.DiffLock || (!t.IsGone("axle1") && In(t, "axle1", "lock") > 0.5); }
int RangeIn(const TruckState& t) { return LinkageBent(t) ? 1 : t.Range; }
bool FrontDriveIn(const TruckState& t) { return t.FourWD && !LinkageBent(t); }

std::string ShaftPlace(int Shaft) { return Num("shaft", Shaft); }
double ShaftBent(const TruckState& t, int Shaft) { return Clamp01(In(t, ShaftPlace(Shaft), "bent")); }

double ShaftShake(const TruckState& t, double WheelOmega)
{
	const double B = std::max(ShaftBent(t, 1), FrontDriveIn(t) ? ShaftBent(t, 0) : 0.0);
	if (B <= 0) return 0;
	const double S = Clamp01(std::fabs(WheelOmega) / ShaftShakeOmega);
	return B * S * S;
}

double ShaftDrag(const VehicleSpec&, const TruckState& t, int Wheel)
{
	if (Wheel < 0 || Wheel >= NWheels(t)) return 0;
	// (Her rear shaft turns with every rear wheel; her front one only with the front drive in.)
	const double B = Wheel < 2 ? (FrontDriveIn(t) ? ShaftBent(t, 0) : 0.0) : ShaftBent(t, 1);
	if (B <= 0) return 0;
	return B * std::min(ShaftMostNm, ShaftNm + ShaftNmPerOmega * std::fabs(t.Wheels[size_t(Wheel)].Omega));
}

// ---- (V3 M7b) air-assisted brakes ----
bool HasAirBrakes(const VehicleSpec& T, const TruckState& t)
{
	return t.AirKit && T.HasSlot("airTank") && !t.IsGone("airCompressor") && !t.IsGone("airTank") && !t.IsGone("airLine");
}
double AirBar(const TruckState& t) { return std::max(0.0, t.Run.Air); }
double AirGaugePsi(const VehicleSpec& T, const TruckState& t) { return t.AirKit && T.HasSlot("airTank") && !t.IsGone("airTank") ? AirBar(t) * PsiPerBar : 0.0; }
double AirCutOut() { return AirOut; }
double AirCutIn() { return AirIn; }
double AirLowWarn() { return AirLow; }
double AirAssist(const VehicleSpec& T, const TruckState& t) { return AirAssistOf(t, HasAirBrakes(T, t)); }
double AirPump(const VehicleSpec& T, const TruckState& t)
{
	if (!t.AirKit || !T.HasSlot("airTank") || t.IsGone("airCompressor") || t.Engine.Rpm < 50) return 0;
	return t.Run.AirUnloaded ? 0.3 : 1.0;
}
bool AirLowBuzzer(const VehicleSpec& T, const TruckState& t, bool bMaster)
{
	return bMaster && t.AirKit && T.HasSlot("airTank") && AirBar(t) < AirLow;
}
double AirHiss(const VehicleSpec& T, const TruckState& t)
{
	if (!t.AirKit || !T.HasSlot("airTank")) return 0;
	return Clamp01(In(t, "airLine", "leak")) * Clamp01(AirBar(t) / AirOut);
}

void StepAir(const VehicleSpec& T, TruckState& t, double dt)
{
	RunGearState& r = t.Run;
	const double Pushed = std::max(0.0, t.Brake - r.LastBrake);
	r.LastBrake = t.Brake;
	if (!t.AirKit || !T.HasSlot("airTank")) return;
	// (No tank on her, nothing held; a line or compressor off: what is in the tank goes out of the open end.)
	if (t.IsGone("airTank"))
	{
		r.Air = 0;
		return;
	}
	if (t.IsGone("airLine") || t.IsGone("airCompressor"))
	{
		r.Air = std::max(0.0, r.Air - r.Air * 0.5 * dt);
		return;
	}
	double P = r.Air;
	// The compressor, turned by her engine; the governor unloads it at cut-out until the tank falls to cut-in.
	if (P >= AirOut)
	{
		// (V3 M8) The governor cutting out: the dryer purges with a sharp blow-off under her.
		if (!r.AirUnloaded) t.Events |= EvAirBlow;
		r.AirUnloaded = true;
	}
	else if (P <= AirIn) r.AirUnloaded = false;
	const double Rpm = std::max(0.0, t.Engine.Rpm);
	if (!r.AirUnloaded && Rpm > 50)
		P += AirFill * (Rpm / 1000.0) * (1 - WornFill * Clamp01(In(t, "airCompressor", "worn"))) * std::max(0.0, 1 - P / AirBack) * dt;
	// Out of it: its seep, a leaking line (faster the fuller), and each push of the pedal.
	P -= (AirSeep + LineLeak * Clamp01(In(t, "airLine", "leak"))) * (P / AirOut) * dt;
	P -= AirPush * Pushed * Clamp01(P / AirFull);
	// (V3 M8) The pedal coming up after a firm push: the brake valve exhausts the air it used.
	r.BrakePeak = std::max(r.BrakePeak, t.Brake);
	if (t.Brake < 0.05)
	{
		if (r.BrakePeak > 0.25 && P > 1.0) t.Events |= EvAirRelease;
		r.BrakePeak = 0;
	}
	r.Air = std::max(0.0, P);
}

// ---- brakes ----
double BrakeShare(const TruckState& t, int Wheel)
{
	double S = Bite(t);
	if (Wheel >= 0 && Wheel < 6)
	{
		S *= 1 - (1 - WornBite) * Clamp01(In(t, ShoesPlace(Wheel), "worn"));
		S *= 1 - (1 - OilyBite) * Clamp01(In(t, ShoesPlace(Wheel), "oily"));
		// (A drum or shoes off: no brake there at all.)
		if (t.IsGone(DrumPlace(Wheel).c_str()) || t.IsGone(ShoesPlace(Wheel).c_str()))
		{
			// (Only on a kind that has them: an old save or a kind without these places has none gone.)
			S = 0;
		}
	}
	return Clamp01(S);
}

double SeizedShoeDrag(const VehicleSpec& T, const TruckState& t, int Wheel)
{
	if (Wheel < 0 || Wheel >= 6) return 0;
	return Clamp01(In(t, ShoesPlace(Wheel), "seized")) * SeizedShare * T.Brakes.Seized;
}

double PedalTravel(const TruckState& t)
{
	const double Air = Clamp01(In(t, "masterCylinder", "air"));
	const double Left = BrakeFluidLevel(t);
	const double Floor = Left >= LowFluid ? 0.0 : 1 - Clamp01(Left / LowFluid);
	return Clamp01(0.15 + 0.55 * Air + 0.85 * Floor);
}

// ---- steering and suspension ----
double SteerPlay(const TruckState& t)
{
	double P = 0;
	for (int s = 0; s < 2; s++) P += EndPlay * Clamp01(In(t, TrackRodEndPlace(s), "worn"));
	P += BoxPlay * Clamp01(In(t, "steeringBox", "worn"));
	return P;
}

double SteerThroughPlay(TruckState& t, double dt)
{
	const double P = SteerPlay(t);
	RunGearState& r = t.Run;
	if (P <= 0)
	{
		r.SteerHeld = t.SteerActual;
		return t.SteerActual;
	}
	// The road wheels stay where they are until the steering wheel takes up the slack (half the play either way).
	const double Half = P / 2;
	if (t.SteerActual > r.SteerHeld + Half) r.SteerHeld = t.SteerActual - Half;
	else if (t.SteerActual < r.SteerHeld - Half) r.SteerHeld = t.SteerActual + Half;
	// On the move they wander about in the slack: the road pushes them, nothing holds them.
	const double Moving = Clamp01((std::fabs(t.Speed) - 1.5) / 6.0);
	r.Wander += dt * WanderRate * (0.6 + std::fabs(t.Speed) * 0.05);
	const double Drift = Moving * WanderShare * Half * (0.7 * std::sin(r.Wander * 2.1) + 0.3 * std::sin(r.Wander * 5.3 + 1.0));
	return std::max(-1.0, std::min(1.0, r.SteerHeld + Drift));
}

double SpringShare(const TruckState& t, int Wheel)
{
	if (Wheel < 0 || Wheel >= 6) return 1;
	return 1 - (1 - LeafStiff) * Clamp01(In(t, SpringPlace(Wheel), "leaf"));
}

double DamperShare(const TruckState& t, int Wheel)
{
	if (Wheel < 0 || Wheel >= 6) return 1;
	if (t.IsGone(DamperPlace(Wheel).c_str())) return DamperLeft;
	return 1 - (1 - DamperLeft) * Clamp01(In(t, DamperPlace(Wheel), "leak"));
}

// ---- leaks ----
double GearOilLeakAt(const VehicleSpec& T, const TruckState& t, int Wheel)
{
	if (Wheel < 0 || Wheel >= NWheels(t)) return 0;
	double L = 0;
	if (HasHalfShaft(T, Wheel))
	{
		const double Seal = Clamp01(In(t, HalfShaftPlace(Wheel), "seal"));
		const int Axle = Wheel / 2;
		if (Seal > 0 && AxleLevel(t, Axle) > 0.15)
		{
			const double Turning = Clamp01(std::fabs(t.Wheels[size_t(Wheel)].Omega) / 15.0);
			L += Seal * (SealRest + SealTurning * Turning);
		}
	}
	// A damper's last oil weeps out of it (it is not her gear oil, but it is oil on the ground).
	const double D = Clamp01(In(t, DamperPlace(Wheel), "leak"));
	if (D > 0.05 && D < 0.98) L += DamperLeak * D;
	return L;
}

double BrakeFluidLeakAt(const VehicleSpec& T, const TruckState& t, int Wheel)
{
	(void)T;
	if (Wheel < 0 || Wheel >= NWheels(t)) return 0;
	const double P = Clamp01(In(t, HosePlace(Wheel), "perished"));
	if (P <= 0 || BrakeFluidLevel(t) <= 0.02) return 0;
	return P * (HoseRest + HosePressed * Clamp01(t.Brake));
}

double HubHeat(const TruckState& t, int Wheel) { return Wheel >= 0 && Wheel < 6 ? t.Run.HubHeat[Wheel] : 0; }
double DrumHeat(const TruckState& t, int Wheel) { return Wheel >= 0 && Wheel < 6 ? t.Run.DrumHeat[Wheel] : 0; }

// ---- each step ----
void Step(const VehicleSpec& T, TruckState& t, double ClutchTorque, double dt)
{
	if (T.Tracked) return;
	RunGearState& r = t.Run;
	StepAir(T, t, dt);   // (V3 M7b)
	const int N = NWheels(t);
	const double Speed = std::fabs(t.Speed);

	// Hubs and drums: a worn bearing heats its hub with speed; braking and a seized shoe heat the drum.
	for (int i = 0; i < N; i++)
	{
		const WheelState& w = t.Wheels[size_t(i)];
		const double Spin = std::fabs(w.Omega);
		const double Worn = Clamp01(In(t, HubPlace(i), "worn"));
		r.HubHeat[i] += (Worn * HubHeatRate * Clamp01(Spin / 20.0) - r.HubHeat[i] * HubCool) * dt;
		const double Pedal = Clamp01(t.Brake) * BrakeShare(t, i);
		const double Seized = Clamp01(In(t, ShoesPlace(i), "seized")) * SeizedShare;
		const double Work = (Pedal * 0.6 + Seized + w.Seized * 0.5) * Spin * (Heavy(T) ? 1.4 : 1.0);
		r.DrumHeat[i] += (Work * DrumHeatRate - r.DrumHeat[i] * DrumCool) * dt;
		r.HubHeat[i] = std::max(0.0, r.HubHeat[i]);
		r.DrumHeat[i] = std::max(0.0, r.DrumHeat[i]);
	}

	// Brake fluid out of a perished hose, gear oil out of a half shaft's seal (onto that wheel's shoes).
	for (int i = 0; i < N; i++)
	{
		const double Fluid = BrakeFluidLeakAt(T, t, i);
		if (Fluid > 0)
		{
			const double Missing = Clamp01(t.FaultIn("masterCylinder", "low"));
			t.SetFault("masterCylinder", "low", Clamp01(Missing + Fluid * dt / BrakeFluidLitres(T)));
			// Run low enough and air is drawn into the system as well.
			if (BrakeFluidLevel(t) < 0.15) t.SetFault("masterCylinder", "air", Clamp01(t.FaultIn("masterCylinder", "air") + dt / 600.0));
		}
		if (HasHalfShaft(T, i))
		{
			const double Seal = Clamp01(In(t, HalfShaftPlace(i), "seal"));
			if (Seal > 0 && AxleLevel(t, i / 2) > 0.15)
			{
				const double Turning = Clamp01(std::fabs(t.Wheels[size_t(i)].Omega) / 15.0);
				const double Rate = Seal * (SealRest + SealTurning * Turning);
				const std::string Axle = AxlePlace(i);
				t.SetFault(Axle.c_str(), "low", Clamp01(t.FaultIn(Axle.c_str(), "low") + Rate * dt / AxleLitres(T)));
				const std::string Shoes = ShoesPlace(i);
				if (!t.IsGone(Shoes.c_str())) t.SetFault(Shoes.c_str(), "oily", Clamp01(t.FaultIn(Shoes.c_str(), "oily") + Seal * OilsShoes * dt * (0.3 + Turning)));
			}
		}
	}

	// A gearbox driven low on oil wears its synchros.
	if (t.Gear != 0 && Speed > 1 && GearboxLevel(t) < 0.5 && !t.IsGone("gearbox"))
		t.SetFault("gearbox", "synchro", Clamp01(t.FaultIn("gearbox", "synchro") + LowWearsSynchro * dt * (1 - GearboxLevel(t)) * 2));

	// A worn synchro: on the overrun she jumps out of gear.
	const double Synchro = Clamp01(In(t, "gearbox", "synchro"));
	const bool Overrun = t.Gear != 0 && t.Engine.Running && std::max(t.Throttle, t.HandThrottle) < 0.05 && Speed > JumpSpeed && t.Engine.Locked;
	if (Synchro > 0.3 && Overrun)
	{
		r.JumpTimer += dt * Synchro;
		if (r.JumpTimer > JumpAfter)
		{
			t.Gear = 0;
			t.Shift.InMesh = 0;   // (out at once: no change made, she jumped)
			t.Shift.At = -1;
			t.Events |= EvJumpOut;
			r.JumpTimer = 0;
		}
	}
	else r.JumpTimer = std::max(0.0, r.JumpTimer - dt);

	// A stuck clutch is freed by driving against the brakes: in gear, wheels held, revs up or the starter turning.
	// (Revs against the brakes, or the starter turning against them: either way the plate is wrenched.)
	const bool Wrench = (t.Engine.Running && std::max(t.Throttle, t.HandThrottle) > 0.5) || t.Starter;
	if (ClutchHeld(t) > 0 && t.Gear != 0 && Wrench && (t.Brake > 0.7 || t.Handbrake) && Speed < 0.5)
	{
		r.FreeingWork += dt;
		if (r.FreeingWork > FreeWork)
		{
			t.SetFault("clutch", "stuck", 0);
			t.Events |= EvClunk;
			r.FreeingWork = 0;
		}
	}

	// A worn universal joint clunks each time the drive reverses (on and off the throttle).
	double Worst = 0;
	for (int s = 0; s < 2; s++) Worst = std::max(Worst, Clamp01(In(t, JointPlace(s), "worn")));
	// (LastTorque keeps the drive's last firm direction: +1 driving, -1 on the overrun, 0 not yet.)
	if (t.Gear != 0 && std::fabs(ClutchTorque) > 15)
	{
		const double Way = ClutchTorque > 0 ? 1.0 : -1.0;
		if (Worst > 0.2 && r.LastTorque != 0 && Way != r.LastTorque) t.Events |= EvDriveClunk;
		r.LastTorque = Way;
	}
	else if (t.Gear == 0) r.LastTorque = 0;
	r.LastGear = t.Gear;
}
} // namespace RunningGear
} // namespace DeadIronSim
