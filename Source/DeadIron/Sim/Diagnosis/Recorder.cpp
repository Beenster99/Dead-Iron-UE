#include "Diagnosis/Recorder.h"

#include <cctype>
#include <cstring>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

#include "Fix/Service.h"
#include "Vehicle/EngineModel.h"

namespace DeadIronDiagnosis
{
namespace RecorderDetail
{
void Observe(const char* Check, const Bench& B, std::vector<Recorded>& Out)
{
	const Observer O = Observers().Find(Check);
	const std::string A = O ? O(B) : std::string();
	if (!A.empty()) Out.push_back({Check, A});
}
} // namespace RecorderDetail
using namespace RecorderDetail;

const char* TestOnHer(const std::string& Check)
{
	static const std::pair<const char*, const char*> Ways[] = {
		{"volts-rest", "Open her battery locker's door and hold the multimeter's probes on her terminals a moment."},
		{"volts-crank", "Keep the multimeter on her terminals while she's cranked for a good few seconds."},
		{"crank", "Hold her key on the starter a good few seconds (or till she fires), then let go."},
		{"smoke-crank", "Crank her a good few seconds: her stack is watched while she turns."},
		{"tank", "Take her filler cap off and look in a moment."},
		{"bleed", "Bonnet up: crack the bleed screw on her fuel filter with the spanner and work the primer."},
		{"bowl", "Bonnet up: look at the glass bowl under her fuel filter a moment."},
		{"starter-damp", "Bonnet up: a hand on her starter motor a moment."},
		{"tyres-look", "The foot pump's gauge on every tyre of hers in turn."},
		// (Every other check, 2 Dec 2026: AimTests, DriveWatch, the crank watch, the tensioner.)
		{"stop-lever", "Bonnet up: your hand on the stop lever on the side of her injection pump a moment, working it."},
		{"cylinder-water", "Take one of her plugs or injectors out, then crank her a good few seconds: the hole is watched."},
		{"drive", "At her wheel, running: handbrake off, first gear, and drive her off a moment."},
		{"wheels-spin", "Jack a wheel clear, then your hand on that wheel a moment (empty-handed): it's turned by hand."},
		{"wheel-turn", "Jack a wheel clear, then your hand on that wheel a moment (empty-handed): it's turned by hand."},
		{"hubs-rock", "Jack a wheel clear, then your hand on that wheel a moment (empty-handed): it's rocked top and bottom."},
		{"handbrake-hold", "At her wheel: pull her handbrake on."},
		{"pump-hold", "The foot pump's gauge on a tyre of hers a moment."},
		{"under", "The torch on her sump, gearbox or axles a moment: what's dripping under her."},
		{"drip-where", "The torch on her sump, gearbox or axles a moment: where the drops fall from."},
		{"highest-wet", "Run her a minute or two, then a rag in your hand on her engine a moment: wiped, the highest wet spot shows."},
		{"cap-sludge", "Her radiator cap off, then a look in its neck a moment (empty-handed)."},
		{"tensioner-holds", "The torque wrench on that track's tensioner: take it up."},
		{"lamps-on", "A look at her headlamps a moment (empty-handed): they're tried on her master, engine off."},
		{"volts-running", "Running: the multimeter's probes on her battery terminals a moment."},
		{"dynamo-out", "Running: the multimeter on her dynamo a moment."},
		{"earth-look", "The torch (or your eyes, empty-handed) on her earth strap a moment."},
		{"in-gear", "At her wheel, running: handbrake on, foot on the brake, first gear, held a moment."},
		{"stall-test", "At her wheel, running: handbrake and brake hard on, top gear, throttle right down a few seconds."},
		{"overrun", "Drive her in third or higher, then lift right off the throttle."},
		{"rear-jacked", "Jack her rear wheels clear, then at her wheel, running, first gear a moment."},
		{"range-select", "At her wheel, stood still and running: move the range lever to low, or the front drive lever in, a moment."},
		{"lock-turn", "At her wheel, the diff lock off: drive her slowly round on full lock a few seconds."},
		{"air-build", "At her wheel, the AIR gauge low: start her and hold a fast idle on the hand throttle for two minutes, stood still."},
		{"air-hold", "The AIR gauge up: stop her engine and leave her two minutes, stood still, foot off the brake."},
		{"air-listen", "Running: the listening rod on her brake air line, reservoir or air compressor a moment."},
		{"shaft-spin", "Jack her rear wheels clear, then at her wheel, running, first gear a moment: the rear propeller shaft is watched turning."},
		{"clutch-listen", "Running: the listening rod on her clutch housing or gearbox a moment."},
		{"gearbox-level", "The torque wrench on her gearbox's level plug a moment."},
		{"axle-level", "The torque wrench on her axle's filler plug a moment."},
		{"shaft-twist", "Under her: your hand on each propeller shaft a moment, twisting it."},
		{"spring-eyes", "Your hand on each spring's shackle a moment, watching it as she's lifted."},
		{"brake-reservoir", "A look at her master cylinder's reservoir a moment (empty-handed)."},
		{"pedal-feel", "At her wheel, stood still: push the brake pedal hard a moment."},
		{"drums-look", "A wheel and its drum off, then a look at the brake shoes a moment (empty-handed)."},
		{"backplates", "The torch on the inside of a rear wheel (its half shaft, hub or drum) a moment."},
		{"wheel-play", "At her wheel, stood still: rock the steering wheel to and fro."},
		{"rod-ends", "Your hand on each track rod end a moment, pushing it to and fro."},
		{"drop-arm", "Your hand on the steering box's drop arm a moment, pushing it to and fro."},
		{"arch-measure", "A look at each of her springs a moment (empty-handed): whether a corner sits low."},
		{"bounce", "Your hand on each damper a moment: you lean on that corner and let go."},
		{"bar-turn", "Bonnet up: the torque wrench on the crank pulley's nut (where the fan belt goes round at the bottom) a moment."},
		{"plug-look", "Take her spark plugs out (the torque wrench) and look at each in your hand."},
		{"glow-test", "The multimeter on each glow plug a moment (or a burnt-out one out of her says so)."},
		// (The engine's, stage D3: Docs/EngineFaults.md "The tests".)
		{"spark-coil", "Bonnet up: the spark tester on a plug lead (or her coil's) a moment."},
		{"timing-light", "Bonnet up: the timing light on her distributor a moment, running."},
		{"oil-gauge", "Bonnet up: the test oil gauge on her oil pump (or filter, or relief valve) a moment, running."},
		{"compression", "Bonnet up: the compression tester on her cylinder head (a plug or injector out) a moment."},
		{"listen-bottom", "Bonnet up: the listening rod on her block a moment, running."},
		{"listen-top", "Bonnet up: the listening rod on her cylinder head a moment, running."},
		{"listen-pump", "Bonnet up: the listening rod on her water pump a moment, running."},
		{"listen-exhaust", "A hand at her exhaust's tail a moment, running."},
		{"hose-feel", "Bonnet up: the thermometer on her top or bottom hose a moment."},
		{"radiator-bubbles", "Bonnet up: look in her radiator's neck a moment, running."},
		{"belt-give", "Bonnet up: a thumb on her fan belt a moment."},
		{"hose-look", "Bonnet up: look along her hoses a moment."},
		{"intake-look", "Bonnet up: look along her intake hose a moment."},
		{"crack-flow", "Bonnet up: the torque wrench on her fuel line's nut a moment, cracking it."},
		{"points-look", "Bonnet up: the feeler gauges in her points (cap and rotor off) a moment."},
		{"condenser-test", "Bonnet up: the multimeter on her condenser a moment, or take it off and look at it."},
		{"air-filter-look", "Take her air filter off and look at it in your hand."},
		{"gauze-look", "Take her tank's gauze out and look at it in your hand."},
		{"oil-filter-look", "Take her oil filter off and look at it in your hand."},
		{"relief-look", "Take her oil pressure relief valve out and look at it in your hand."},
		{"oil-pump-look", "Take her oil pump off and look at it in your hand."},
		{"carb-strip", "Take her carburettor off and look inside it in your hand."},
		{"dist-look", "Take her distributor cap and rotor arm off and look at each in your hand."},
		{"lead-look", "Take her plug leads off and look at each in your hand."},
		{"injector-bench", "Take her injectors out and look at each in your hand."},
		{"fuel-line-look", "Take her fuel line off and look along it in your hand."},
		{"fuel-filter-look", "Take her fuel filter off and look at its element in your hand."},
		{"sump-look", "Take her sump off and look at the oil pump's pickup screen in it, in your hand."},
		{"pump-weep", "The torch on her water pump a moment."},
		{"union-crack", "Bonnet up: the torque wrench on an injector's pipe union a moment, cracking it."},
		{"fins-look", "The torch on her radiator a moment."},
		{"fuel-pump-listen", "The listening rod on her fuel pump a moment, the ignition on."},
		{"carb-piston", "Bonnet up, running: your hand on her carburettor a moment, blipping the throttle."},
		{"manifold-look", "The torch on her exhaust manifold, at her cylinder head, a moment."},
	};
	for (const auto& W : Ways)
		if (Check == W.first) return W.second;
	return nullptr;
}

std::vector<Recorded> ReadAt(const std::string& Place, const Bench& Now)
{
	std::vector<Recorded> Out;
	if (!Now.Spec) return Out;
	if (Place == "terminals")
	{
		if (Now.Spec->HasSlot("battery") && !Now.T.Starter && !Now.T.Engine.Running) Out.push_back({"volts-rest", VoltsAnswer(DeadIronFix::MultimeterVolts(Now.T))});
		// (Running: what her dynamo puts back in, Docs/RunningGear.md.)
		else if (Now.T.Engine.Running) Observe("volts-running", Now, Out);
	}
	else if (Place == "bowl") Observe("bowl", Now, Out);
	else if (Place == "starter") Observe("starter-damp", Now, Out);
	else if (Place == "tank") Observe("tank", Now, Out);
	else if (Place == "tyres") Observe("tyres-look", Now, Out);
	else if (Place.rfind("check:", 0) == 0)
	{
		// A test named by its checks (AimTests below): each one's observer on her as she is.
		size_t At = 6;
		while (At <= Place.size())
		{
			size_t End = Place.find(',', At);
			if (End == std::string::npos) End = Place.size();
			const std::string Id = Place.substr(At, End - At);
			if (!Id.empty()) Observe(Id.c_str(), Now, Out);
			At = End + 1;
		}
	}
	else if (Place == "radneck")
	{
		Observe("radiator-bubbles", Now, Out);
		Observe("cap-sludge", Now, Out);
	}
	else
	{
		// The engine's (D3): each place one check.
		static const std::pair<const char*, const char*> Engine[] = {
			{"spark", "spark-coil"}, {"timing", "timing-light"}, {"oilgauge", "oil-gauge"}, {"compression", "compression"},
			{"listen-bottom", "listen-bottom"}, {"listen-top", "listen-top"}, {"listen-pump", "listen-pump"}, {"exhaust", "listen-exhaust"},
			{"thermometer", "hose-feel"}, {"belt", "belt-give"}, {"hoses", "hose-look"},
			{"intake", "intake-look"}, {"crack", "crack-flow"}, {"crankturn", "bar-turn"}, {"feeler", "points-look"}, {"condenser", "condenser-test"},
		};
		for (const auto& E : Engine)
			if (Place == E.first) Observe(E.second, Now, Out);
	}
	return Out;
}

const char* PartTest(const std::string& Tool, const std::string& Slot)
{
	// (Ids come from Unreal's names: a packaged game keeps one spelling of a name, the first made, so "multimeter"
	// can come here "Multimeter" and "wheel0" "Wheel0": matched whatever their case.)
	auto Same = [](const std::string& A, const char* B) {
		size_t i = 0;
		for (; i < A.size() && B[i]; ++i)
			if (std::tolower((unsigned char)A[i]) != std::tolower((unsigned char)B[i])) return false;
		return i == A.size() && !B[i];
	};
	auto Stem = [&](const char* S) {
		const size_t N = std::strlen(S);
		return Slot.size() >= N && Same(Slot.substr(0, N), S);
	};
	if (Same(Tool, "sparkTester") && (Stem("lead") || Stem("plug") || Same(Slot, "coil") || Same(Slot, "distCap"))) return "spark";
	if (Same(Tool, "timingLight") && (Same(Slot, "distributor") || Same(Slot, "engine") || Same(Slot, "fan"))) return "timing";
	if (Same(Tool, "oilGauge") && (Same(Slot, "oilPump") || Same(Slot, "oilFilter") || Same(Slot, "reliefValve"))) return "oilgauge";
	if (Same(Tool, "compressionTester") && (Same(Slot, "cylinderHead") || Stem("plug") || Stem("glow") || Stem("injector"))) return "compression";
	if (Same(Tool, "listeningRod"))
	{
		if (Same(Slot, "engine") || Same(Slot, "sump")) return "listen-bottom";
		if (Same(Slot, "cylinderHead") || Same(Slot, "rockerCover")) return "listen-top";
		if (Same(Slot, "waterPump")) return "listen-pump";
		if (Same(Slot, "exhaust")) return "exhaust";
	}
	if (Same(Tool, "thermometer") && (Same(Slot, "hoseTop") || Same(Slot, "hoseBottom") || Same(Slot, "thermostat") || Same(Slot, "radiator"))) return "thermometer";
	if (Same(Tool, "spanner") && Same(Slot, "fuelLine")) return "crack";
	// (The torque wrench on the crank pulley's nut, where the fan belt goes round at the bottom: turned by hand.)
	if (Same(Tool, "spanner") && Same(Slot, "fanBelt")) return "crankturn";
	if (Same(Tool, "feelerGauges") && (Same(Slot, "points") || Same(Slot, "distributor"))) return "feeler";
	if (Same(Tool, "multimeter") && Same(Slot, "condenser")) return "condenser";
	if (Tool.empty())
	{
		if (Same(Slot, "exhaust")) return "exhaust";
		if (Same(Slot, "radiator")) return "radneck";
		if (Same(Slot, "fanBelt")) return "belt";
		if (Same(Slot, "hoseTop") || Same(Slot, "hoseBottom")) return "hoses";
		if (Same(Slot, "intakeHose")) return "intake";
	}
	for (const AimTest& A : AimTests())
	{
		if (!Same(Tool, A.Tool)) continue;
		for (const char* P : A.Parts)
		{
			const size_t N = std::strlen(P);
			if (N && P[N - 1] == '*' ? Stem(std::string(P, N - 1).c_str()) : Same(Slot, P)) return A.Place;
		}
	}
	return nullptr;
}

const std::vector<AimTest>& AimTests()
{
	// (The person, 2 Dec 2026: "there is no point in giving advice which cant then be enacted in the game ...
	// make sure the steps can actually be followed in the game". Every check is done on her with the kit:
	// a tool from the kit, or empty hands, held on the part a moment. Wheels only once jacked clear: the game
	// asks that, Diagnosis/DIDiagnosisHands.)
	static const std::vector<AimTest> T = {
		{"", {"injection"}, "check:stop-lever"},
		{"", {"wheel*"}, "check:wheels-spin,wheel-turn,hubs-rock"},
		{"torch", {"sump", "sumpPlug", "rearSeal", "oilFilter", "gearbox", "axle*", "engine"}, "check:under,drip-where"},
		{"rag", {"engine", "cylinderHead", "rockerCover", "sump", "oilFilter", "rearSeal"}, "check:highest-wet"},
		{"", {"lampL", "lampR", "bulb*"}, "check:lamps-on"},
		{"multimeter", {"charging"}, "check:dynamo-out"},
		{"multimeter", {"glow*"}, "check:glow-test"},
		{"torch", {"earthStrap"}, "check:earth-look"},
		{"torch", {"waterPump"}, "check:pump-weep"},
		{"spanner", {"injectors", "injector*"}, "check:union-crack"},
		{"torch", {"radiator"}, "check:fins-look"},
		{"listeningRod", {"fuelPump"}, "check:fuel-pump-listen"},
		{"", {"carburettor"}, "check:carb-piston"},
		{"torch", {"cylinderHead"}, "check:manifold-look"},
		{"", {"earthStrap"}, "check:earth-look"},
		{"listeningRod", {"clutch", "releaseBearing", "gearbox"}, "check:clutch-listen"},
		{"listeningRod", {"airLine", "airTank", "airCompressor"}, "check:air-listen"},
		{"spanner", {"gearbox"}, "check:gearbox-level"},
		{"spanner", {"axle*"}, "check:axle-level"},
		{"", {"shaft*", "joint*"}, "check:shaft-twist"},
		{"", {"shackle*"}, "check:spring-eyes"},
		{"", {"masterCylinder"}, "check:brake-reservoir"},
		{"", {"shoes*"}, "check:drums-look"},
		{"torch", {"halfShaft*", "drum*", "hub*"}, "check:backplates"},
		{"", {"trackRodEnd*"}, "check:rod-ends"},
		{"", {"steeringBox"}, "check:drop-arm"},
		{"", {"spring*"}, "check:arch-measure"},
		{"", {"damper*"}, "check:bounce"},
	};
	return T;
}

bool EnginePartWatch::Out(const VehicleSpec& Spec, const std::string& Slot, const std::function<double(const char*)>& FaultOf, std::vector<Recorded>& Out)
{
	auto Has = [&](const char* F) { return FaultOf(F) > 0.3; };
	auto Look = [&](const char* Check, const char* Fault, const char* Bad, const char* Good) {
		Out.push_back({Check, Has(Fault) ? Bad : Good});
		return true;
	};
	if (Slot == "airFilter") return Look("air-filter-look", "clogged", "clogged", "clean");
	if (Slot == "intakeHose") return Look("intake-look", "split", "split", "sound");
	if (Slot == "tankGauze") return Look("gauze-look", "blocked", "blocked", "clean");
	if (Slot == "oilFilter") return Look("oil-filter-look", "blocked", "blocked", "clean");
	if (Slot == "reliefValve") return Look("relief-look", "stuck", "stuck", "free");
	if (Slot == "oilPump") return Look("oil-pump-look", "worn", "worn", "good");
	// (V3, Docs/V3.md M3b.)
	if (Slot == "fuelLine")
	{
		Out.push_back({"fuel-line-look", Has("crushed") ? "crushed" : Has("perished") ? "perished" : "sound"});
		return true;
	}
	if (Slot == "fuelFilter") return Look("fuel-filter-look", "blocked", "blocked", "clean");
	if (Slot == "sump" && Spec.HasSlot("oilPump")) return Look("sump-look", "pickup", "sludged", "clean");
	if (Slot == "condenser") return Look("condenser-test", "failed", "failed", "good");
	// (Not the points: dirty points are the distributor's fault, not the points' own; the feeler gauges in
	// them on her say.)
	if (Slot == "carburettor")
	{
		Out.push_back({"carb-strip", Has("gummed") ? "gummed" : Has("jet") ? "jet-blocked" : Has("float") ? "float-stuck" : "clean"});
		return true;
	}
	if (Slot == "distCap" || Slot == "rotor")
	{
		const bool bCap = Slot == "distCap";
		if (Has("cracked"))
		{
			Out.push_back({"dist-look", bCap ? "cap-cracked" : "rotor-cracked"});
			return true;
		}
		(bCap ? bCapClean : bRotorClean) = true;
		if (!bCapClean || !bRotorClean) return false;
		Out.push_back({"dist-look", "good"});
		return true;
	}
	// One of a row, one a cylinder: bad says so at once, all out clean says good.
	const int N = std::max(1, Spec.Engine.Cylinders);
	auto Row = [&](const char* StemName, const char* Fault, const char* Check, const char* Bad, std::vector<bool>& Clean) {
		const std::string Stem(StemName);
		if (Slot.size() <= Stem.size() || Slot.compare(0, Stem.size(), Stem) != 0) return false;
		const int c = std::atoi(Slot.c_str() + Stem.size());
		if (c < 0 || c >= N) return false;
		if (Has(Fault))
		{
			Out.push_back({Check, Bad});
			return true;
		}
		if (int(Clean.size()) != N) Clean.assign(size_t(N), false);
		Clean[size_t(c)] = true;
		if (std::find(Clean.begin(), Clean.end(), false) != Clean.end()) return false;
		Out.push_back({Check, "good"});
		return true;
	};
	if (Row("lead", "bad", "lead-look", "bad", Leads)) return true;
	if (Row("injector", "dribble", "injector-bench", "dribbles", Injectors)) return true;
	return false;
}

Recorded Bled(DeadIronFix::EBleed Last) { return {"bleed", BleedAnswer(Last)}; }

bool PlugWatch::Out(const VehicleSpec& Spec, const std::string& Slot, bool bFouled, bool bBurnt, std::vector<Recorded>& Out)
{
	const int N = Spec.Engine.Cylinders;
	for (int c = 0; c < N; c++)
	{
		if (Slot == DeadIronSim::GlowPlace(c) && Spec.HasSlot("glowPlugs"))
		{
			if (!bBurnt) return false;
			Out.push_back({"glow-test", "dead"});
			return true;
		}
		if (Slot != DeadIronSim::PlugPlace(c) || !DeadIronSim::IsPetrol(Spec)) continue;
		if (bFouled)
		{
			Out.push_back({"plug-look", "fouled"});
			return true;
		}
		if (int(Clean.size()) != N) Clean.assign(size_t(N), false);
		Clean[size_t(c)] = true;
		if (std::find(Clean.begin(), Clean.end(), false) != Clean.end()) return false;
		Out.push_back({"plug-look", "clean"});
		return true;
	}
	return false;
}

bool CrankWatch::Step(const VehicleSpec& Spec, const FixSpec& Fix, const TruckState& T, bool bStarter, bool bMeterOn, double Dt, std::vector<Recorded>& Out)
{
	if (bStarter)
	{
		if (!bOn || bLetGo)
		{
			// A new crank (pressed again while settling starts over).
			bOn = true;
			bLetGo = false;
			bMeter = true;
			Held = 0;
			After = 0;
			C = Bench::Crank();
		}
		Held += Dt;
		bMeter = bMeter && bMeterOn;
		C.MinVolts = std::min(C.MinVolts, DeadIronFix::MultimeterVolts(T));
		const DeadIronFix::Smoke S = DeadIronFix::ExhaustSmoke(Fix, T);
		C.MaxWhite = std::max(C.MaxWhite, S.White);
		C.MaxBlack = std::max(C.MaxBlack, S.Black);
		C.MaxRpm = std::max(C.MaxRpm, std::fabs(T.Engine.Rpm));
		if (T.Engine.Running) C.bFired = true;
		return false;
	}
	if (!bOn) return false;
	if (!bLetGo)
	{
		bLetGo = true;
		After = 0;
		if (T.Engine.Running) C.bFired = true;
	}
	After += Dt;
	if (After < Settle) return false;
	bOn = false;
	C.bRunning = T.Engine.Running;
	if (!C.bFired && Held < MinCrank) return false;
	Out.push_back({"crank", CrankAnswer(C, Spec)});
	Out.push_back({"smoke-crank", SmokeAnswer(C.MaxWhite, C.MaxBlack)});
	if (bMeter && Spec.HasSlot("battery")) Out.push_back({"volts-crank", CrankVoltsAnswer(C.MinVolts)});
	return true;
}
void DriveWatch::Step(const Bench& Now, double Dt, std::vector<Recorded>& Out)
{
	if (!Now.Spec) return;
	const TruckState& T = Now.T;
	const bool bRun = T.Engine.Running;
	const int Top = std::max(1, int(Now.Spec->Gearbox.Gears.size()) - 2);
	const bool bStill = std::fabs(T.Speed) < 0.3;
	int Off = 0;
	for (const auto& W : T.Wheels) Off += W.Contact ? 0 : 1;
	// Steering rocked to and fro at a standstill: two turns of the wheel's way, each a fair swing.
	const double dS = T.Steer - LastSteer;
	LastSteer = T.Steer;
	if (bStill && std::fabs(dS) > 1e-4)
	{
		const double Dir = dS > 0 ? 1 : -1;
		if (Dir != SteerDir)
		{
			if (SteerSwing > 0.15) ++SteerTurns;
			SteerDir = Dir;
			SteerSwing = 0;
		}
		SteerSwing += std::fabs(dS);
	}
	if (!bStill) SteerTurns = 0;
	const bool bPulled = T.Handbrake && !bWasHandbrake;
	bWasHandbrake = T.Handbrake;
	const bool bLetOff = bThrottleWasDown && T.Throttle < 0.05;
	if (T.Throttle > 0.5) bThrottleWasDown = true;
	else if (T.Throttle < 0.05) bThrottleWasDown = false;
	// Each test: whether it's being done now, how long it must be held, its check.
	const bool bStall = bRun && T.Handbrake && T.Brake > 0.8 && T.Gear >= Top && T.Throttle > 0.8;
	const struct { bool bOn; double For; const char* Check; } Tests[NDriveTests] = {
		{bRun && T.Gear == 1 && !T.Handbrake && T.Throttle > 0.1 && Off == 0, 2.0, "drive"},
		{bRun && T.Handbrake && T.Brake > 0.5 && T.Gear >= 1 && !bStall, 2.0, "in-gear"},
		{bStall, 2.0, "stall-test"},
		{bLetOff && T.Gear >= 3 && T.Speed > 3.0, 0.0, "overrun"},
		{bRun && T.Gear >= 1 && Off >= 2, 2.0, "rear-jacked"},
		{bPulled, 0.0, "handbrake-hold"},
		{bStill && T.Brake > 0.9, 1.0, "pedal-feel"},
		{SteerTurns >= 2, 0.0, "wheel-play"},
		// (V3 M7) The range or front drive lever moved, stood still and running.
		{bRun && bStill && (T.Range == 0 || T.FourWD), 1.0, "range-select"},
		// (Gunner N2b) Driven slowly round on (nearly) full lock, the diff lock switch off.
		{bRun && !T.DiffLock && std::fabs(T.SteerActual) > 0.6 * Now.Spec->Steering.MaxDeg * 3.14159265 / 180 && std::fabs(T.Speed) > 0.3 && std::fabs(T.Speed) < 4.0, 3.0, "lock-turn"},
		// (V3 M7b) The air gauge watched building at a fast idle, and holding with her stopped.
		{T.AirKit && bRun && bStill && T.HandThrottle > 0.2, 120.0, "air-build"},
		{T.AirKit && !bRun && bStill && T.Run.Air > 2.0, 120.0, "air-hold"},
	};
	for (int i = 0; i < NDriveTests; i++)
	{
		if (!Tests[i].bOn)
		{
			Held[i] = 0;
			Done[i] = false;
			continue;
		}
		Held[i] += Dt;
		if (Done[i] || Held[i] < Tests[i].For) continue;
		Done[i] = true;
		if (i == 7) SteerTurns = 0;
		Observe(Tests[i].Check, Now, Out);
		// (V3 M7) Her rear wheels turning jacked clear: the rear propeller shaft is watched at the same time.
		if (i == 4) Observe("shaft-spin", Now, Out);
	}
}
} // namespace DeadIronDiagnosis
