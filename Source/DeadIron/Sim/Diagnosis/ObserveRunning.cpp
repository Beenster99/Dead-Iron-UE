// The running area's observers for the fault-finding charts (Docs/Diagnosis.md, Data/Diagnosis/running.json,
// Docs/RunningGear.md): charging and lamps, clutch and gearbox, axles and shafts, brakes, steering and
// suspension. Each does the test as a player does it, on a copy of the bench, and reads what the player
// would see, hear, feel or measure: the meter, the lamps, the revs, a level plug, a part held and rocked or
// looked at once it is off. Never her fault list.
#include "Diagnosis/ObserveRunning.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "Diagnosis/Observe.h"
#include "Vehicle/RunningGear.h"

namespace DeadIronDiagnosis
{
namespace RG = DeadIronSim::RunningGear;

const char* ChargeAnswer(double Volts, double RestVolts, double ChargeVolts)
{
	if (Volts > ChargeVolts * 1.1) return "high";
	const double Up = ChargeVolts - RestVolts;
	const double Share = Up > 0.1 ? (Volts - RestVolts) / Up : 1.0;
	if (Share > 0.85) return "charging";
	return Share > 0.2 ? "some" : "none";
}

const char* LampsAnswer(bool bLeft, bool bRight, double Bright)
{
	if (!bLeft && !bRight) return "both-dark";
	if (bLeft != bRight) return "one-dark";
	return Bright < 0.75 ? "dim" : "bright";
}

const char* StallAnswer(bool bRunning, double Rpm, double IdleRpm) { return bRunning && Rpm > IdleRpm * 2 ? "slips" : "holds"; }

const char* LevelAnswer(double Level) { return Level < 0.7 ? "low" : "full"; }

const char* PedalAnswer(double Travel)
{
	if (Travel >= 0.85) return "sinks";
	return Travel > 0.3 ? "spongy" : "firm";
}

namespace ObserveRunningDetail
{
int NWheels(const Bench& B) { return int(B.T.Wheels.size()); }

// Started in neutral and left to settle (false if she won't run: these tests want her running).
bool Started(Bench& B)
{
	if (!B.HasEngine()) return false;
	const Bench::Crank C = B.TryStart();
	return C.bRunning && B.T.Engine.Running;
}

// The meter on her batteries with her running at a fast idle (the hand throttle part out) a while.
std::string VoltsRunning(const Bench& B0)
{
	if (!B0.HasEngine() || !B0.Spec->HasSlot("battery")) return "";
	Bench B = B0;
	if (!Started(B)) return "";   // (she won't start: the test can't be done)
	B.T.HandThrottle = 0.4;
	B.Run(10);
	const auto& E = B.Spec->Electrics;
	const double Rest = E.RestVolts0 + (E.RestVolts1 - E.RestVolts0) * std::clamp(B.T.Systems.Charge, 0.0, 1.0);
	return ChargeAnswer(DeadIronFix::MultimeterVolts(B.T), Rest, E.ChargeVolts);
}

// The meter on the dynamo's own output terminal, running: does the dynamo make anything (whatever the
// regulator then does with it)? Worn brushes make no contact.
std::string DynamoOut(const Bench& B0)
{
	if (!B0.HasEngine() || !B0.Spec->HasSlot("charging")) return "";
	Bench B = B0;
	if (!Started(B)) return "";   // (she won't start: the test can't be done)
	return B.T.FaultIn("charging", "brushes") > 0.5 || B.T.IsGone("charging") ? "nothing" : "makes";
}

// The earth strap looked at, from the engine to her frame.
std::string EarthLook(const Bench& B)
{
	if (!B.Spec->HasSlot("earthStrap")) return "";
	return B.T.FaultIn("earthStrap", "corroded") > 0.5 ? "corroded" : "clean";
}

// Her lamps switched on (master on, engine off).
std::string LampsOn(const Bench& B0)
{
	if (!B0.Spec->HasSlot("bulbs")) return "";
	Bench B = B0;
	B.T.Master = true;
	B.T.Lights = true;
	B.Run(0.5);
	return LampsAnswer(RG::LampLit(B.T, 0), RG::LampLit(B.T, 1), RG::LampBright(*B.Spec, B.T));
}

// Running in neutral, handbrake on, foot on the brake: put her in first and see if she stays running.
std::string InGear(const Bench& B0)
{
	if (!B0.Spec->HasSlot("clutch")) return "";
	Bench B = B0;
	if (!Started(B)) return "";   // (she won't start: the test can't be done)
	// (Her pedal down: the clutch parts the engine from the box unless the plate is rusted to the flywheel.
	// The light trucks' engines stall in gear at a standstill anyway as the pedal comes up, so the test is
	// the pedal held down: whether she drags.)
	return RG::ClutchHeld(B.T) > 0.5 ? "stalls" : "idles";
}

// The stall test: top gear, both brakes hard on, the throttle down for a few seconds.
std::string StallTest(const Bench& B0)
{
	if (!B0.Spec->HasSlot("clutch")) return "";
	Bench B = B0;
	if (!Started(B)) return "";   // (she won't start: the test can't be done)
	B.T.Handbrake = true;
	B.T.Brake = 1;
	// (Her top forward gear: the gearbox's list has reverse and neutral in it too.)
	B.T.Gear = std::max(1, int(B.Spec->Gearbox.Gears.size()) - 2);
	B.T.Throttle = 1;
	double Most = 0;
	for (int k = 0; k < 4 * 60; k++)
	{
		B.Run(1.0 / 60);
		if (k > 120) Most = std::max(Most, std::fabs(B.T.Engine.Rpm));
	}
	// (A big engine's torque against a worn plate: on the heavy lorries even a worn plate can hold at
	// the bottom of the revs, but it slips as soon as she pulls: felt as the revs flaring.)
	if (RG::ClutchGrip(B.T) < 0.6) return "slips";
	return StallAnswer(B.T.Engine.Running, Most, B.Spec->Engine.IdleRpm);
}

// Driven up through second and third on the flat, then off the throttle: does she stay in gear?
std::string Overrun(const Bench& B0)
{
	if (!B0.Spec->HasSlot("gearbox")) return "";
	Bench B = B0;
	if (!Started(B)) return "";   // (she won't start: the test can't be done)
	B.T.Handbrake = false;
	B.T.Brake = 0;
	B.T.Throttle = 1;
	B.T.Gear = 2;
	B.Run(6);
	B.T.Gear = 3;
	B.Run(8);
	B.T.Throttle = 0;
	for (int k = 0; k < 8 * 60; k++)
	{
		B.Run(1.0 / 60);
		if (B.T.Gear == 0) return "jumps-out";
	}
	return "stays";
}

// (V3 M7) Stopped and running, clutch down: the range lever to low, the front drive lever in. A bent linkage
// stops each short of its notch: what the levers ask for never reaches her transfer box.
std::string RangeSelect(const Bench& B0)
{
	if (!B0.Spec->HasSlot("gearbox") || B0.Spec->Tracked || B0.Spec->Gearbox.LowRange <= 1) return "";
	Bench B = B0;
	if (!Started(B)) return "";   // (she won't start: the test can't be done)
	B.T.Range = 0;
	B.T.FourWD = true;
	return RG::RangeIn(B.T) == 0 && RG::FrontDriveIn(B.T) ? "engages" : "stops-short";
}

// (Gunner, N2b) Running, the diff lock switch off: a slow full-lock circle on firm ground. Do her rear wheels
// turn freely (an open diff lets the outer one run faster), or scrub and hop (locked together)?
std::string LockTurn(const Bench& B0)
{
	if (!B0.Spec->HasSlot("halfShafts") || B0.Spec->Tracked) return "";
	Bench B = B0;
	if (!Started(B)) return "";   // (she won't start: the test can't be done)
	B.T.DiffLock = false;
	return RG::DiffLockIn(B.T) ? "scrubs" : "free";
}

// Her rear jacked clear, running in first: do her rear wheels turn?
std::string RearJacked(const Bench& B0)
{
	if (!B0.Spec->HasSlot("halfShafts")) return "";
	Bench B = B0;
	for (int i = 2; i < NWheels(B) && i < 6; i++)
		if (!RG::WheelDriven(B.T, i)) return "still";
	return "turn";
}

// Running, clutch in and out at a standstill: listen at the bellhousing.
std::string ClutchListen(const Bench& B0)
{
	if (!B0.Spec->HasSlot("releaseBearing")) return "";
	Bench B = B0;
	if (!Started(B)) return "";   // (she won't start: the test can't be done)
	double Most = RG::ReleaseNoise(B.T);
	// (Rolling in first, then foot on the brake: the clutch goes out and she idles.)
	B.T.Handbrake = false;
	B.T.Brake = 0;
	B.T.Gear = 1;
	B.T.Throttle = 0.5;
	for (int k = 0; k < 2 * 60; k++)
	{
		B.Run(1.0 / 60);
		Most = std::max(Most, RG::ReleaseNoise(B.T));
	}
	B.T.Throttle = 0;
	B.T.Brake = 1;
	for (int k = 0; k < 90; k++)
	{
		B.Run(1.0 / 60);
		Most = std::max(Most, RG::ReleaseNoise(B.T));
	}
	return Most > 0.2 ? "squeals" : "quiet";
}

std::string GearboxLevel(const Bench& B)
{
	if (!B.Spec->HasSlot("gearbox")) return "";
	return LevelAnswer(RG::GearboxLevel(B.T));
}

// Every driven rear axle's filler plug.
std::string AxleLevel(const Bench& B)
{
	if (!B.Spec->HasSlot("axleRear")) return "";
	double Least = 1;
	for (int a = 1; a * 2 < NWheels(B) && a < 3; a++) Least = std::min(Least, RG::AxleLevel(B.T, a));
	return LevelAnswer(Least);
}

// Each propeller shaft twisted by hand against its axle: a worn joint clunks.
std::string ShaftTwist(const Bench& B)
{
	if (!B.Spec->HasSlot("joints")) return "";
	for (int s = 0; s < 2; s++)
		if (B.T.FaultIn(RG::JointPlace(s).c_str(), "worn") > 0.5) return "clunks";
	return "tight";
}

// (V3 M7) Her rear jacked clear, running in first, the rear propeller shaft watched as it turns.
std::string ShaftSpin(const Bench& B0)
{
	if (!B0.Spec->HasSlot("joints")) return "";
	Bench B = B0;
	if (!Started(B)) return "";   // (she won't start: the test can't be done)
	return RG::ShaftBent(B.T, 1) > 0.5 ? "wobbles" : "true";
}

// Each wheel jacked clear and rocked top and bottom: a worn bearing lets it move on its hub.
std::string HubsRock(const Bench& B)
{
	if (!B.Spec->HasSlot("hubs")) return "";
	for (int i = 0; i < NWheels(B) && i < 6; i++)
		if (B.T.FaultIn(RG::HubPlace(i).c_str(), "worn") > 0.5) return "rocks";
	return "firm";
}

// The frame jacked, the springs' eyes watched: a worn shackle moves on its pins.
std::string SpringEyes(const Bench& B)
{
	if (!B.Spec->HasSlot("shackles")) return "";
	for (int i = 0; i < NWheels(B) && i < 6; i++)
		if (B.T.FaultIn(RG::ShacklePlace(i).c_str(), "worn") > 0.5) return "moves";
	return "tight";
}

std::string Reservoir(const Bench& B)
{
	if (!B.Spec->HasSlot("masterCylinder")) return "";
	return LevelAnswer(RG::BrakeFluidLevel(B.T) < 0.8 ? 0.5 : 1.0);
}

std::string PedalFeel(const Bench& B)
{
	if (!B.Spec->HasSlot("masterCylinder")) return "";
	return PedalAnswer(RG::PedalTravel(B.T));
}

// Each drum off and the shoes looked at.
std::string DrumsLook(const Bench& B)
{
	if (!B.Spec->HasSlot("brakes")) return "";
	const char* A = "good";
	for (int i = 0; i < NWheels(B) && i < 6; i++)
	{
		if (B.T.FaultIn(RG::ShoesPlace(i).c_str(), "oily") > 0.5) return "oily";
		if (B.T.FaultIn(RG::ShoesPlace(i).c_str(), "worn") > 0.5) A = "worn";
	}
	return A;
}

// Each wheel jacked clear, out of gear, turned by hand: does one drag?
std::string WheelTurn(const Bench& B)
{
	if (!B.Spec->HasSlot("brakes")) return "";
	for (int i = 0; i < NWheels(B) && i < 6; i++)
		if (RG::SeizedShoeDrag(*B.Spec, B.T, i) > 0 || B.T.Wheels[size_t(i)].Seized > 0.5) return "drags";
	return "free";
}

// A torch on the inside of each rear wheel: the backplate wet with gear oil.
std::string Backplates(const Bench& B)
{
	if (!B.Spec->HasSlot("halfShafts")) return "";
	for (int i = 2; i < NWheels(B) && i < 6; i++)
		if (B.T.FaultIn(RG::HalfShaftPlace(i).c_str(), "seal") > 0.5) return "oily";
	return "dry";
}

// (V3 M7b) The air-assisted brakes: the AIR gauge read in the cab, the reservoir listened to.
bool AirBrakes(const Bench& B) { return B.T.AirKit && B.Spec->HasSlot("airTank") && RG::HasAirBrakes(*B.Spec, B.T); }

// From a low tank, started and held at a fast idle: does the gauge reach the governor's cut-out in two minutes
// (a sound compressor's well inside it), later, or never?
std::string AirBuild(const Bench& B0)
{
	if (!AirBrakes(B0)) return "";
	Bench B = B0;
	B.T.Run.Air = 0;
	B.T.Run.AirUnloaded = false;
	if (!Started(B)) return "";   // (she won't start: the test can't be done)
	B.T.HandThrottle = 0.4;
	for (int k = 0; k < 8 * 60; k++)
	{
		B.Run(1.0);
		if (B.T.Run.AirUnloaded) return k < 120 ? "builds" : "slow";
		if (!B.T.Engine.Running) return "";
	}
	return "never";
}

// The gauge up, her engine stopped and left two minutes, foot off the brake: does it hold?
std::string AirHold(const Bench& B0)
{
	if (!AirBrakes(B0)) return "";
	Bench B = B0;
	B.T.Stop = true;
	B.T.Starter = false;
	B.T.Brake = 0;
	B.Run(5);
	B.T.Run.Air = RG::AirCutOut();
	B.T.Run.LastBrake = 0;
	B.Run(120);
	return B.T.Run.Air < RG::AirCutOut() - 0.7 ? "falls" : "holds";
}

// The listening rod on the air line and reservoir, the tank up: a cracked union hisses.
std::string AirListen(const Bench& B0)
{
	if (!AirBrakes(B0)) return "";
	Bench B = B0;
	B.T.Run.Air = RG::AirCutOut();
	return RG::AirHiss(*B.Spec, B.T) > 0.2 ? "hisses" : "quiet";
}

// Rocking the steering wheel to and fro, the road wheels on the ground: how far before they move.
std::string WheelPlay(const Bench& B)
{
	if (!B.Spec->HasSlot("steeringBox")) return "";
	return RG::SteerPlay(B.T) > 0.02 ? "play" : "tight";
}

// A mate rocks the steering wheel while you watch the track rod ends.
std::string RodEnds(const Bench& B)
{
	if (!B.Spec->HasSlot("trackRodEnds")) return "";
	for (int s = 0; s < 2; s++)
		if (B.T.FaultIn(RG::TrackRodEndPlace(s).c_str(), "worn") > 0.5) return "knock";
	return "tight";
}

// A mate rocks the steering wheel while you watch the steering box's drop arm.
std::string DropArm(const Bench& B)
{
	if (!B.Spec->HasSlot("steeringBox")) return "";
	return B.T.FaultIn("steeringBox", "worn") > 0.5 ? "lags" : "follows";
}

// A tape measure from the ground to each wheel arch.
std::string ArchMeasure(const Bench& B)
{
	if (!B.Spec->HasSlot("springs")) return "";
	for (int i = 0; i < NWheels(B) && i < 6; i++)
		if (RG::SpringShare(B.T, i) < 0.8) return "low-corner";
	return "level";
}

// Each corner pushed down hard and let go.
std::string Bounce(const Bench& B)
{
	if (!B.Spec->HasSlot("dampers")) return "";
	for (int i = 0; i < NWheels(B) && i < 6; i++)
		if (RG::DamperShare(B.T, i) < 0.5) return "bounces";
	return "settles";
}
} // namespace ObserveRunningDetail

void AddRunningObservers(ObserverTable& T)
{
	using namespace ObserveRunningDetail;
	T.Add("volts-running", &VoltsRunning);
	T.Add("dynamo-out", &DynamoOut);
	T.Add("earth-look", &EarthLook);
	T.Add("lamps-on", &LampsOn);
	T.Add("in-gear", &InGear);
	T.Add("stall-test", &StallTest);
	T.Add("overrun", &Overrun);
	T.Add("range-select", &RangeSelect);
	T.Add("rear-jacked", &RearJacked);
	T.Add("lock-turn", &LockTurn);
	T.Add("clutch-listen", &ClutchListen);
	T.Add("gearbox-level", &GearboxLevel);
	T.Add("axle-level", &AxleLevel);
	T.Add("shaft-twist", &ShaftTwist);
	T.Add("shaft-spin", &ShaftSpin);
	T.Add("hubs-rock", &HubsRock);
	T.Add("spring-eyes", &SpringEyes);
	T.Add("brake-reservoir", &Reservoir);
	T.Add("pedal-feel", &PedalFeel);
	T.Add("drums-look", &DrumsLook);
	T.Add("wheel-turn", &WheelTurn);
	T.Add("backplates", &Backplates);
	T.Add("air-build", &AirBuild);
	T.Add("air-hold", &AirHold);
	T.Add("air-listen", &AirListen);
	T.Add("wheel-play", &WheelPlay);
	T.Add("rod-ends", &RodEnds);
	T.Add("drop-arm", &DropArm);
	T.Add("arch-measure", &ArchMeasure);
	T.Add("bounce", &Bounce);
}
} // namespace DeadIronDiagnosis
