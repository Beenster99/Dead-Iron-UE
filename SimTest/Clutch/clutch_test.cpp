// Engine plan E4-E6 (14 Dec 2026): gear changes with a real pause (Shift.inl, Docs/Clutch.md), the player's own clutch,
// and starting by feel: pumping the accelerator, flooding and clearing it, a cold diesel's part throttle
// (Starting.inl, Docs/Starting.md). Each truck on level hard ground, or a slope rising ahead of her.
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

#include "simtest.h"
#include "Vehicle/EngineModel.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"

using namespace DeadIronSim;

namespace
{
constexpr double Dt = 1.0 / 240;

class Plain : public ITerrain
{
public:
	double Slope = 0;   // rising ahead of her (she faces -z) from z = 0
	double Height(double, double Z) const override { return Z < 0 ? -Z * Slope : 0; }
	double Softness(double, double) const override { return 0; }
	int Surface(double, double) const override { return SurfaceHard; }
};

SimWorld World;

struct Rig
{
	VehicleSpec Spec;
	std::unique_ptr<TruckSim> Sim;
	Plain G;
	uint32_t Heard = 0;
	bool Make(const std::string& Kind)
	{
		std::string Err;
		if (!VehicleSpec::LoadFile("Data/Sim/Vehicles/" + Kind + ".json", Spec, &Err)) return false;
		Sim = std::make_unique<TruckSim>(Spec, World);
		return true;
	}
	TruckState Fresh(double Z = 30) const { return Sim->NewTruck("clutch", 0, Z, 0, G); }
	// A 60th of a second (four small steps); what she said is OR-ed into Heard.
	void Tick(TruckState& t)
	{
		for (int k = 0; k < 4; k++)
		{
			t.Events = 0;
			Sim->Step(t, Dt, G, nullptr, nullptr, nullptr, nullptr, nullptr);
			Heard |= t.Events;
		}
	}
	void Run(TruckState& t, double Seconds)
	{
		for (int i = 0; i < int(Seconds * 60); i++) Tick(t);
	}
	// The starter held until she runs (at most Seconds); how long it took (s), or -1.
	double Crank(TruckState& t, double Seconds)
	{
		t.Master = true;
		int i = 0;
		for (; i < int(Seconds * 60) && !t.Engine.Running; i++)
		{
			t.Starter = true;
			Tick(t);
		}
		t.Starter = false;
		return t.Engine.Running ? i / 60.0 : -1;
	}
	bool Start(TruckState& t)
	{
		const double At = Crank(t, 8);
		Run(t, 2);
		return At >= 0 && t.Engine.Running;
	}
	// Strokes of the pedal: right down and right up, each over a few frames.
	void Pump(TruckState& t, int Strokes)
	{
		for (int s = 0; s < Strokes; s++)
		{
			for (int i = 0; i < 6; i++) t.Throttle = (i + 1) / 6.0, Tick(t);
			for (int i = 0; i < 6; i++) t.Throttle = 1 - (i + 1) / 6.0, Tick(t);
		}
		t.Throttle = 0;
	}
};
} // namespace

int main()
{
	std::string Err;
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), "the world's numbers load");

	SIMTEST_SECTION("Every truck changes gear in its own time; the heavy ones have no synchromesh");
	{
		const char* Kinds[] = {"scout", "wayfarer", "ranger", "carrier", "surveyor", "drover", "colossus"};
		double Last = 0;
		for (const char* K : Kinds)
		{
			Rig R;
			SIMTEST_CHECK(R.Make(K) && R.Spec.Gearbox.ShiftTime > 0.5 && R.Spec.Gearbox.ShiftTime <= 2.0, (std::string(K) + ": a change takes 0.5 to 2 s").c_str());
			if (std::string(K) == "scout" || std::string(K) == "wayfarer") SIMTEST_CHECK(R.Spec.Gearbox.Synchro, (std::string(K) + ": synchromesh").c_str());
			if (std::string(K) == "drover" || std::string(K) == "colossus") SIMTEST_CHECK(!R.Spec.Gearbox.Synchro && R.Spec.Gearbox.ShiftTime > Last * 0.9, (std::string(K) + ": none, and slow").c_str());
			Last = R.Spec.Gearbox.ShiftTime;
		}
		Rig B;
		SIMTEST_CHECK(B.Make("boxtrailer") && B.Spec.Gearbox.ShiftTime == 0, "a trailer: no change to make");
	}

	SIMTEST_SECTION("An automatic change: clutch down, revs fall, out of gear, in, clutch up, pickup");
	for (const char* K : {"scout", "ranger", "drover"})
	{
		Rig R;
		R.Make(K);
		TruckState t = R.Fresh();
		SIMTEST_CHECK(R.Start(t), (std::string(K) + ": starts").c_str());
		t.Handbrake = false;
		t.Gear = 1;
		R.Run(t, 0.05);
		SIMTEST_CHECK(t.Shift.InMesh == 0, (std::string(K) + ": first is not in the instant the lever moves").c_str());
		R.Run(t, R.Spec.Gearbox.ShiftTime);
		SIMTEST_CHECK(t.Shift.InMesh == 1 && (R.Heard & EvGearIn), (std::string(K) + ": it goes in, with its clunk").c_str());
		t.Throttle = 1;
		R.Run(t, 6);
		const double Rpm = t.Engine.Rpm, Speed = t.Speed;
		R.Heard = 0;
		t.Gear = 2;
		double Low = Rpm, Gap = 0;
		int Steps = 0;
		while (t.Shift.InMesh != 2 && Steps < 60 * 4)
		{
			R.Tick(t);
			Steps++;
			Low = std::fmin(Low, t.Engine.Rpm);
			if (t.Shift.InMesh == 0) Gap += 1 / 60.0;
		}
		const double Took = Steps / 60.0;
		std::printf("    %s: change at %.0f rpm %.2f m/s: %.2f s to go in, %.2f s out of gear, revs fell to %.0f\n", K, Rpm, Speed, Took, Gap, Low);
		SIMTEST_CHECK(Gap > 0.2 * R.Spec.Gearbox.ShiftTime, (std::string(K) + ": out of gear for a while").c_str());
		SIMTEST_CHECK(Low < Rpm - 150, (std::string(K) + ": her revs fall with her foot lifted and the clutch down").c_str());
		SIMTEST_CHECK(t.Speed > 0.3, (std::string(K) + ": still rolling").c_str());
		R.Run(t, 4);
		SIMTEST_CHECK(t.Engine.Running && t.Speed > Speed, (std::string(K) + ": picks up and pulls on in second").c_str());
	}

	SIMTEST_SECTION("A change down is heard: the revs rise to the lower gear's, foot off or on");
	// (18 Dec 2026, the person: "when you drop down a gear I don't get a sound response". The change down used to let
	// the revs sink out of gear and slip back up over a pull-away's take-up, barely above where they were.)
	for (const char* K : {"scout", "wayfarer", "drover"})
		for (double Foot : {0.0, 0.4})
		{
			Rig R;
			R.Make(K);
			TruckState t = R.Fresh(300);
			R.Start(t);
			t.Handbrake = false;
			t.Gear = 1;
			R.Run(t, R.Spec.Gearbox.ShiftTime + 0.2);
			t.Throttle = 1;
			R.Run(t, 4);
			t.Gear = 2;
			R.Run(t, R.Spec.Gearbox.ShiftTime + 3);
			t.Gear = 3;
			R.Run(t, R.Spec.Gearbox.ShiftTime + 5);
			t.Throttle = 0;
			for (int i = 0; i < 600 && t.Engine.Rpm > R.Spec.Engine.IdleRpm * 2.6; i++) R.Tick(t);
			t.Throttle = Foot;
			const double Before = t.Engine.Rpm, Speed = t.Speed;
			t.Gear = 2;
			double Peak = 0, Low = Before;
			for (int i = 0; i < int((R.Spec.Gearbox.ShiftTime + 0.5) * 60); i++)
			{
				R.Tick(t);
				Peak = std::fmax(Peak, t.Engine.Rpm);
				Low = std::fmin(Low, t.Engine.Rpm);
			}
			std::printf("    %s foot %.1f: change down at %.0f rpm %.1f m/s: revs %.0f..%.0f, %.1f m/s after\n", K, Foot, Before, Speed, Low, Peak, t.Speed);
			const std::string N = std::string(K) + (Foot > 0 ? " foot on" : " foot off");
			SIMTEST_CHECK(t.Shift.InMesh == 2 && t.Engine.Running, (N + ": second goes in and she runs").c_str());
			SIMTEST_CHECK(Peak > Before * 1.3, (N + ": the revs rise well above where they were (heard)").c_str());
			SIMTEST_CHECK(Low > Before * 0.8, (N + ": they never sink far first").c_str());
			SIMTEST_CHECK(Peak < R.Spec.Engine.MaxRpm, (N + ": the blip stays under her governed top").c_str());
			SIMTEST_CHECK(t.Speed > Speed * 0.7, (N + ": the change down does not drag her nearly to a stop").c_str());
		}

	SIMTEST_SECTION("A slow change on a steep hill can cost the climb");
	{
		// (The lowest she slows to after the lever moves: a change up is brisk now, so both get back up to speed.)
		auto Climb = [](double ShiftTime) {
			Rig R;
			R.Make("drover");
			R.G.Slope = 0.22;
			R.Spec.Gearbox.ShiftTime = ShiftTime;
			TruckState t = R.Fresh(0.0);
			R.Start(t);
			t.Handbrake = false;
			t.Gear = 1;
			t.Throttle = 1;
			R.Run(t, 5);
			t.Gear = 2;
			double Low = t.Speed;
			for (int i = 0; i < 60 * 4; i++) R.Tick(t), Low = std::fmin(Low, t.Speed);
			return Low;
		};
		const double Quick = Climb(0.0), Slow = Climb(1.8);
		std::printf("    drover up a 22 %% slope into second: slows to %.2f m/s changing at once, %.2f m/s in 1.8 s\n", Quick, Slow);
		SIMTEST_CHECK(Slow < Quick - 0.2, "the slow change loses her way on the hill");
	}

	SIMTEST_SECTION("Pulling hard up a hill to the governor, the next gear up catches and holds (the person, 15 Dec)");
	{
		// Up a 10% hill, flat out in each gear to near the top of her revs, then up a gear. Where the revs were still
		// climbing fast (70% to 95% of her governed revs in under RapidSecs), the person's rule: "that gives you confidence
		// to go up a gear". The new gear may sag at first, but then it must hold its speed or climb, never fade away until
		// she has to drop back. (Where they crept up, a fade is fair: a driver would not have chanced it.) Each change is
		// the truck's own automatic one, pause and clutch. Before (15 Dec): the Carrier and Drover lost about 5 km/h in
		// the change, their turbos ran down and never came back, and the new gear faded from 1,250 rpm.
		constexpr double RapidSecs = 5.0;
		for (const char* K : {"scout", "wayfarer", "ranger", "carrier", "surveyor", "drover", "colossus"})
		{
			Rig R;
			R.Make(K);
			R.G.Slope = 0.10;
			TruckState t = R.Fresh(0.0);
			R.Start(t);
			t.Handbrake = false;
			t.Gear = 1;
			t.Throttle = 1;
			const int Top = int(R.Spec.Gearbox.Gears.size()) - 2;
			const double Max = R.Spec.Engine.MaxRpm;
			bool Faded = false;
			int Rapid = 0;
			// (Timed on the clock across the 8 s after each change too: from her revs first passing 70% in this gear.)
			double Clock = 0, From = -1, To = -1;
			auto Tick = [&] {
				R.Tick(t);
				Clock += 1 / 60.0;
				if (t.Shift.InMesh != t.Gear || !t.Engine.Locked) return;
				if (t.Engine.Rpm >= 0.7 * Max && From < 0) From = Clock;
				if (t.Engine.Rpm >= 0.95 * Max && From >= 0 && To < 0) To = Clock;
			};
			for (int Gear = 1; Gear < Top && !Faded; Gear++)
			{
				// Flat out to 95% of her governed revs (or 40 s: this gear never gets there).
				for (int i = 0; i < 60 * 40 && To < 0; i++) Tick();
				if (To < 0) break;
				const double Took = To - From;
				const double Before = t.Speed;
				t.Gear = Gear + 1;
				From = To = -1;
				// The change made and the clutch home, then 8 s more: no lower than where she landed.
				for (int i = 0; i < 60 * 5 && (t.Shift.InMesh != t.Gear || !t.Engine.Locked); i++) Tick();
				const double Landed = t.Speed, LandedRpm = t.Engine.Rpm;
				for (int i = 0; i < 60 * 8; i++) Tick();
				const bool Held = t.Engine.Running && t.Speed >= Landed - 0.1;
				std::printf("    %s %d->%d after %.1f s from 70%% to 95%% revs: %.1f km/h, landed %.1f km/h at %.0f rpm, 8 s on %.1f km/h at %.0f rpm%s\n", K, Gear, Gear + 1, Took, Before * 3.6, Landed * 3.6, LandedRpm, t.Speed * 3.6, t.Engine.Rpm, Held ? "" : " (fades)");
				if (Took > RapidSecs) break;   // (crept up: the climb ends here, whatever the next gear did)
				Rapid++;
				if (!Held) Faded = true;
			}
			SIMTEST_CHECK(Rapid >= 2 && !Faded, (std::string(K) + ": after revs that rose fast, the next gear up holds on a 10% hill").c_str());
		}
	}

	SIMTEST_SECTION("A turbo run down by a change spools again at full throttle low in the revs");
	{
		for (const char* K : {"carrier", "drover", "wayfarer"})
		{
			Rig R;
			R.Make(K);
			const double Rpm = R.Spec.Engine.Turbo.SpoolRpm + 0.9 * (R.Spec.Engine.Turbo.FullRpm - R.Spec.Engine.Turbo.SpoolRpm);
			TruckState t = R.Fresh();
			R.Start(t);
			// Held at those revs (a brake on the flywheel), the turbo empty, foot flat.
			t.Engine.Turbo = 0;
			t.Throttle = 1;
			double Boost = 0;
			for (int i = 0; i < 60 * 3; i++)
			{
				t.Engine.Rpm = Rpm;
				R.Tick(t);
				Boost = t.Engine.Turbo;
			}
			std::printf("    %s at %.0f rpm, foot flat from empty: turbo %.2f after 3 s\n", K, Rpm, Boost);
			SIMTEST_CHECK(Boost > 0.5, (std::string(K) + ": the turbo comes back").c_str());
		}
	}

	SIMTEST_SECTION("Starting by feel: a warm Scout starts on the starter alone");
	{
		Rig R;
		R.Make("scout");
		TruckState t = R.Fresh();
		const double At = R.Crank(t, 6);
		std::printf("    warm, no pumps: caught after %.2f s\n", At);
		SIMTEST_CHECK(At >= 0 && At < 2.5, "she catches within a couple of seconds");
	}

	SIMTEST_SECTION("Cold: too thin on the starter alone; two or three pumps, or the choke, and she catches");
	{
		Rig R;
		R.Make("scout");
		TruckState t = R.Fresh();
		t.Engine.Warm = 0;
		SIMTEST_CHECK(R.Crank(t, 4) < 0 && MixtureOf(R.Spec, t) == EMixture::Lean, "no pumps, no choke: too thin, she won't catch");
		TruckState p = R.Fresh();
		p.Engine.Warm = 0;
		p.Master = true;
		R.Pump(p, 3);
		const double At = R.Crank(p, 6);
		std::printf("    cold, three pumps: caught after %.2f s\n", At);
		SIMTEST_CHECK(At >= 0 && At < 2.0, "three pumps: she catches");
		TruckState c = R.Fresh();
		c.Engine.Warm = 0;
		c.Stop = true;   // the choke out
		SIMTEST_CHECK(R.Crank(c, 4) >= 0, "the choke out: she catches");
	}

	SIMTEST_SECTION("Too much and she floods; cleared by cranking with the foot off, which costs the battery");
	{
		Rig R;
		R.Make("scout");
		TruckState t = R.Fresh();
		t.Master = true;
		R.Pump(t, 8);
		SIMTEST_CHECK(MixtureOf(R.Spec, t) == EMixture::Flooded, "eight pumps warm: flooded");
		const double Charge = t.Systems.Charge;
		R.Heard = 0;
		const double At = R.Crank(t, 20);
		std::printf("    flooded, foot off: caught after %.2f s, battery %.3f -> %.3f\n", At, Charge, t.Systems.Charge);
		SIMTEST_CHECK(At > 3, "she won't fire at first");
		SIMTEST_CHECK(At > 0, "foot off, cranking burns it off and she catches");
		SIMTEST_CHECK(R.Heard & EvRichCatch, "rough, with a puff of black smoke");
		SIMTEST_CHECK(t.Systems.Charge < Charge, "the battery paid for it");

		TruckState f = R.Fresh();
		f.Master = true;
		R.Pump(f, 8);
		f.Throttle = 0.5;   // her foot on the pedal while clearing it
		const double Held = R.Crank(f, 20);
		std::printf("    flooded, foot on the pedal: %s\n", Held < 0 ? "never caught in 20 s" : "caught");
		SIMTEST_CHECK(Held < 0 || Held > At + 3, "touching the pedal while clearing sets her back");
	}

	SIMTEST_SECTION("A cold diesel: part throttle helps; no flooding");
	{
		Rig R;
		R.Make("ranger");
		TruckState a = R.Fresh(), b = R.Fresh();
		a.Engine.Warm = b.Engine.Warm = 0;
		a.Air = b.Air = -5;
		const double Off = R.Crank(a, 10);
		b.Throttle = 0.4;
		const double Part = R.Crank(b, 10);
		std::printf("    ranger at -5 C: %.2f s foot off, %.2f s pedal 40 %%\n", Off, Part);
		SIMTEST_CHECK(Part >= 0 && (Off < 0 || Part < Off), "the pedal partly down: she fires sooner");
		TruckState c = R.Fresh();
		c.Master = true;
		R.Pump(c, 10);
		SIMTEST_CHECK(MixtureOf(R.Spec, c) == EMixture::Right && R.Crank(c, 6) >= 0, "pumping a diesel does nothing: she starts");
	}

	SIMTEST_SECTION("The player's clutch: a gear won't go in with the clutch up; it grinds");
	{
		Rig R;
		R.Make("scout");
		TruckState t = R.Fresh();
		R.Start(t);
		t.ClutchManual = true;
		t.Handbrake = false;
		R.Heard = 0;
		t.Gear = 1;
		R.Run(t, 1);
		SIMTEST_CHECK(t.Shift.InMesh == 0 && (R.Heard & EvCrunch), "lever pushed at with the clutch up: grinds, stays out");
		t.ClutchPedal = 1;
		R.Run(t, 0.5);
		SIMTEST_CHECK(t.Shift.InMesh == 1, "clutch down: it goes in");
		// The pedal let up slowly with a little throttle: away she goes. Dropped in third: she stalls.
		t.Throttle = 0.3;
		for (int i = 0; i < 120; i++) t.ClutchPedal = 1 - i / 120.0, R.Tick(t);
		R.Run(t, 2);
		SIMTEST_CHECK(t.Engine.Running && t.Speed > 1, "let up gently: she pulls away");
		TruckState s = R.Fresh();
		R.Start(s);
		s.ClutchManual = true;
		s.Handbrake = false;
		s.ClutchPedal = 1;
		s.Gear = 3;
		R.Run(s, 0.5);
		R.Heard = 0;
		s.ClutchPedal = 0;
		R.Run(s, 2);
		SIMTEST_CHECK(!s.Engine.Running && (R.Heard & EvStall), "dropped in third from standing: she stalls");
	}

	SIMTEST_SECTION("No synchromesh: rushed, it grinds; given time out of gear, or the revs matched, clean");
	{
		Rig R;
		R.Make("drover");
		TruckState t = R.Fresh();
		R.Start(t);
		t.ClutchManual = true;
		t.Handbrake = false;
		t.ClutchPedal = 1;
		t.Gear = 1;
		R.Run(t, 0.2);
		SIMTEST_CHECK(t.Shift.InMesh == 1, "from standing, clutch down: first goes in");
		t.Throttle = 0.6;
		for (int i = 0; i < 90; i++) t.ClutchPedal = 1 - i / 90.0, R.Tick(t);
		R.Run(t, 5);
		R.Heard = 0;
		t.ClutchPedal = 1;
		t.Throttle = 0;
		t.Gear = 2;
		R.Run(t, 0.3);
		SIMTEST_CHECK(t.Shift.InMesh == 0 && (R.Heard & EvCrunch), "pushed straight at second: it grinds");
		R.Run(t, R.Spec.Gearbox.NoSynchroWait * R.Spec.Gearbox.ShiftTime);
		SIMTEST_CHECK(t.Shift.InMesh == 2, "held a moment out of gear: it goes in");
	}

	SIMTEST_SECTION("Bump start: a flat battery, rolling downhill, second gear, drop the clutch");
	{
		Rig R;
		R.Make("scout");
		R.G.Slope = -0.15;   // falling ahead of her
		TruckState t = R.Fresh(0.0);
		t.Systems.Charge = 0.02;
		t.Master = true;
		SIMTEST_CHECK(R.Crank(t, 3) < 0, "the battery won't turn her");
		t.ClutchManual = true;
		t.ClutchPedal = 1;
		t.Gear = 2;
		t.Handbrake = false;
		R.Run(t, 5);
		SIMTEST_CHECK(t.Speed > 2, "rolling");
		t.ClutchPedal = 0;
		R.Run(t, 3);
		SIMTEST_CHECK(t.Engine.Running, "clutch dropped: she bumps into life");
	}

	SIMTEST_SECTION("The pedal's bite: in at the top, out at the floor");
	{
		SIMTEST_NEAR(PedalEngage(0), 1.0, 1e-9, "foot off: fully in");
		SIMTEST_NEAR(PedalEngage(1), 0.0, 1e-9, "floored: out");
		SIMTEST_CHECK(PedalEngage(0.5) > 0 && PedalEngage(0.5) < 1, "half way: at the bite");
	}
	return SimTest::Finish("clutch_test");
}
