// D4 running gear faults (Docs/RunningGear.md): every fault dealt on a sound truck of several kinds, found by
// what she DOES on the real truck sim (the meter, the lamps, the stall test, the brakes, the steering, the
// springs), and put right by the fix. A sound truck has none of them and behaves as before.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <random>
#include <string>

#include "Fix/Faults.h"
#include "Fix/FixSpec.h"
#include "Fix/Service.h"
#include "Vehicle/RunningGear.h"
#include "Vehicle/Truck.h"
#include "simtest.h"

// (Checks whose words are made up as they go.)
#define CHECKS(Cond, What) SIMTEST_CHECK(Cond, std::string(What).c_str())

using namespace DeadIronSim;
using namespace DeadIronFix;
namespace RG = DeadIronSim::RunningGear;

namespace
{
struct Flat : ITerrain
{
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return 0.05; }
	int Surface(double, double) const override { return SurfaceHard; }
};

struct Rig
{
	VehicleSpec Spec;
	SimWorld World;
	FixSpec Fix;
	Flat Ground;
	std::unique_ptr<TruckSim> Sim;
	TruckState T;
	FixState F;
	std::mt19937 Rng{77};
	uint32_t Seen = 0;
	std::string Kind;

	bool Load(const char* K)
	{
		Kind = K;
		std::string E;
		const std::string Path = std::string("Data/Sim/Vehicles/") + K + ".json";
		if (!VehicleSpec::LoadFile(Path, Spec, &E) || !SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &E) ||
			!FixSpec::LoadFiles(Path, "Data/Fix/fix.json", Spec, Fix, nullptr, &E))
		{
			std::printf("  can't load %s: %s\n", K, E.c_str());
			return false;
		}
		Sim = std::make_unique<TruckSim>(Spec, World);
		return true;
	}
	Random Rand()
	{
		return [this]() { return std::uniform_real_distribution<double>(0, 1)(Rng); };
	}
	// A sound truck, warm, then the one fault dealt.
	void New(const char* Fault = nullptr)
	{
		T = Sim->NewTruck("truck-1", 0, 0, 0, Ground);
		DealCondition(T, F, Fix, "healthy", Rand());
		if (Fault)
			if (const FaultDef* D = FaultById(Fault)) D->Deal(T, F, Fix, Rand());
		Run(2);
	}
	void Run(double Seconds)
	{
		Seen = 0;
		const int Ticks = int(Seconds * 60 + 0.5);
		for (int k = 0; k < Ticks; k++)
		{
			T.Events = 0;
			for (int s = 0; s < 4; s++) Sim->Step(T, 1.0 / 240, Ground);
			StepFix(Fix, T, F);
			Seen |= T.Events;
		}
	}
	bool Start()
	{
		T.Master = true;
		T.Stop = false;
		T.Gear = 0;
		T.Starter = true;
		for (int k = 0; k < 8 * 60 && !T.Engine.Running; k++) Run(1.0 / 60);
		T.Starter = false;
		Run(2);
		return T.Engine.Running;
	}
	// Off the handbrake, in a gear, the throttle held for a time.
	void Drive(int Gear, double Throttle, double Seconds)
	{
		T.Handbrake = false;
		T.Brake = 0;
		T.Gear = Gear;
		T.Throttle = Throttle;
		Run(Seconds);
	}
	bool Has(const char* Fault) const
	{
		for (const std::string& Id : FaultsOf(T, F, Fix))
			if (Id == Fault) return true;
		return false;
	}
	int Count() const
	{
		int N = 0;
		for (const std::string& Id : FaultsOf(T, F, Fix))
			if (std::find(RunningGearFaults().begin(), RunningGearFaults().end(), Id) != RunningGearFaults().end()) N++;
		return N;
	}
	// The wheel a family's fault was dealt on (-1: none).
	int WheelOf(const char* Stem, const char* Fault) const
	{
		for (int i = 0; i < 6; i++)
			if (T.FaultIn((std::string(Stem) + std::to_string(i)).c_str(), Fault) > 0) return i;
		return -1;
	}
	int Wheels() const { return int(T.Wheels.size()); }
	// The top gear (Gears: R, N, then the forward gears).
	int Top() const { return int(Spec.Gearbox.Gears.size()) - 2; }
	// From rolling at Speed, brake hard to a stop: the distance (m).
	double StopFrom()
	{
		T.Throttle = 0;
		T.Gear = 0;
		T.Brake = 1;
		const V3 From = T.Pos;
		for (int k = 0; k < 30 * 60 && std::fabs(T.Speed) > 0.05; k++) Run(1.0 / 60);
		T.Brake = 0;
		return (T.Pos - From).Length();
	}
};

bool Sound(Rig& R)
{
	return R.Count() == 0;
}
} // namespace

int main()
{
	SIMTEST_SECTION("Every running gear fault: on the kinds that have its parts, and only those");
	{
		CHECKS(RunningGearFaults().size() == 31, "31 running gear faults (D4's 26, the V3 pilot's bent shaft and range linkage, its two air brake faults, and the Gunner's stuck diff lock)");
		for (const std::string& Id : RunningGearFaults())
		{
			const FaultDef* D = FaultById(Id);
			CHECKS(D && D->bModelled, Id + ": in the fault list and modelled");
		}
		for (const char* K : {"ranger", "scout", "carrier", "wayfarer", "colossus", "drover", "surveyor"})
		{
			Rig R;
			if (!CHECKS(R.Load(K), std::string(K) + " loads")) continue;
			int Applies = 0;
			for (const std::string& Id : RunningGearFaults()) Applies += FaultApplies(*FaultById(Id), R.Spec);
			// (The air brake faults only where her kind takes the air kit's places: the Surveyor.)
			const int Want = std::string(K) == "surveyor" ? 31 : 29;
			CHECKS(Applies == Want, std::string(K) + ": every running gear fault her parts allow can be had");
			R.New();
			CHECKS(Sound(R), std::string(K) + ": a sound truck has none of them");
			for (const std::string& Id : RunningGearFaults())
			{
				if (!FaultApplies(*FaultById(Id), R.Spec)) continue;
				R.New(Id.c_str());
				const std::vector<std::string> Now = FaultsOf(R.T, R.F, R.Fix);
				CHECKS(Now.size() == 1 && Now[0] == Id, std::string(K) + ": " + Id + " dealt alone is the only fault she has");
				
			}
		}
		Rig Sixty;
		if (Sixty.Load("sixty"))
			for (const std::string& Id : RunningGearFaults()) CHECKS(!FaultApplies(*FaultById(Id), Sixty.Spec), "the Sixty (no engine) can't have " + Id);
	}

	SIMTEST_SECTION("Dealt by age (new trucks stay sound)");
	{
		Rig R;
		R.Load("ranger");
		int Young = 0, Old = 0, Wreck = 0;
		for (int k = 0; k < 200; k++)
		{
			Young += int(GearWear(R.Spec, 0.0, R.Rand()).size()) + int(GearWear(R.Spec, 0.45, R.Rand()).size());
			Old += int(GearWear(R.Spec, 0.85, R.Rand()).size());
			const auto W = GearWear(R.Spec, 0.97, R.Rand());
			Wreck += int(W.size());
			CHECKS(W.size() >= 2 && W.size() <= 3, "a wreck has two or three");
			for (size_t a = 0; a < W.size(); a++)
				for (size_t b = a + 1; b < W.size(); b++) CHECKS(W[a] != W[b], "never the same one twice");
		}
		CHECKS(Young == 0, "a new truck (and one under half her life) has none");
		CHECKS(Old >= 200 && Old <= 400, "an old truck has one or two");
		CHECKS(Wreck > Old, "a wreck has more");
		R.New();
		DealGearWear(R.T, R.F, R.Fix, 0.97, R.Rand());
		CHECKS(R.Count() >= 2, "dealt onto a wreck, she has them");
		CHECKS(ConditionAge("healthy") == 0 && ConditionAge("stuck") == 0 && ConditionAge("neglected") == 0.6 && ConditionAge("abandoned") > 0.95
				&& ConditionAge("fuel") == 0.85,
			"as found: a new truck and a working one stuck on a job none, a rough runner, a dead one and a wreck by their age");
	}

	for (const char* K : {"ranger", "scout", "carrier"})
	{
		Rig R;
		if (!R.Load(K)) continue;
		const std::string Kn = std::string(" (") + K + ")";
		const double ChargeV = R.Spec.Electrics.ChargeVolts;

		SIMTEST_SECTION((std::string("Charging and lamps") + Kn).c_str());
		{
			R.New();
			CHECKS(R.Start(), "a sound truck starts");
			R.T.HandThrottle = 0.4;
			R.Run(5);
			SIMTEST_NEAR(R.T.Systems.Volts, ChargeV, 0.05, "sound: running, her batteries show the charge");
			R.T.Lights = true;
			CHECKS(RG::LampLit(R.T, 0) && RG::LampLit(R.T, 1), "sound: both lamps light");
			const double Bright = RG::LampBright(R.Spec, R.T);
			for (const char* Fault : {"wornDynamo", "deadRegulator"})
			{
				R.New(Fault);
				R.T.Systems.Charge = 0.6;
				R.Start();
				R.T.HandThrottle = 0.4;
				const double Was = R.T.Systems.Charge;
				R.Run(20);
				CHECKS(R.T.Systems.Volts < ChargeV - 1.5, std::string(Fault) + ": running, the meter shows no charge");
				CHECKS(R.T.Systems.Charge <= Was + 1e-9, std::string(Fault) + ": her batteries don't charge");
				CHECKS(RG::ChargeShare(R.T) == 0, std::string(Fault) + ": nothing charges");
			}
			R.New("overcharging");
			R.Start();
			R.T.HandThrottle = 0.4;
			const double Health = R.T.Systems.Health;
			R.Run(30);
			CHECKS(R.T.Systems.Volts > ChargeV * 1.15, "overcharging: running, the meter reads well high");
			CHECKS(R.T.Systems.Health < Health, "overcharging: her batteries are boiling away");
			R.New("blownFuse");
			R.T.Master = R.T.Lights = true;
			CHECKS(!RG::LampLit(R.T, 0) && !RG::LampLit(R.T, 1), "blown fuse: both lamps dark");
			R.T.SetFault("fuse0", "blown", 0);
			CHECKS(RG::LampLit(R.T, 0) && RG::LampLit(R.T, 1) && !R.Has("blownFuse"), "a new fuse: both light");
			R.New("deadBulb");
			R.T.Master = R.T.Lights = true;
			CHECKS(RG::LampLit(R.T, 0) != RG::LampLit(R.T, 1), "dead bulb: one lamp lit, one dark");
			R.New("badEarth");
			CHECKS(R.Start(), "bad earth: she still starts on good batteries");
			R.T.HandThrottle = 0.4;
			R.Run(5);
			R.T.Lights = true;
			CHECKS(RG::LampBright(R.Spec, R.T) < Bright * 0.7, "bad earth: dim lamps");
			CHECKS(R.T.Systems.Volts < ChargeV - 0.5, "bad earth: a poor charge");
		}

		SIMTEST_SECTION((std::string("Clutch and gearbox") + Kn).c_str());
		{
			// The stall test: on the flat, both brakes on, top gear, full throttle. A sound clutch holds and the
			// revs are pulled right down; a slipping one lets the engine roar.
			auto StallTest = [&](const char* Fault) {
				R.New(Fault);
				R.Start();
				R.T.Handbrake = true;
				R.T.Brake = 1;
				R.T.Gear = R.Top();
				R.T.Throttle = 1;
				double Most = 0;
				for (int k = 0; k < 4 * 60; k++)
				{
					R.Run(1.0 / 60);
					if (k > 120) Most = std::max(Most, std::fabs(R.T.Engine.Rpm));
				}
				R.T.Throttle = 0;
				return R.T.Engine.Running ? Most : 0.0;
			};
			const double Held = StallTest(nullptr), Slipped = StallTest("slippingClutch");
			CHECKS(Slipped > Held + 600 && Slipped > R.Spec.Engine.IdleRpm * 2, "slipping clutch: the stall test lets the revs rise (" + std::to_string(int(Held)) + " sound, " + std::to_string(int(Slipped)) + " slipping)");

			R.New("stuckClutch");
			CHECKS(R.Start(), "stuck clutch: she starts in neutral");
			R.T.Brake = 1;
			R.T.Gear = 1;
			R.Run(4);
			CHECKS(!R.T.Engine.Running, "stuck clutch: put in gear with the brakes on, she stalls");
			R.T.Brake = 1;
			R.T.Handbrake = true;
			R.T.Gear = 1;
			R.T.Master = true;
			R.T.Starter = true;
			R.Run(6);
			R.T.Starter = false;
			CHECKS(!R.Has("stuckClutch"), "stuck clutch: the starter turning against the brakes in gear frees it");
			CHECKS(RG::ClutchHeld(R.T) == 0, "freed: the clutch lets go again");

			R.New("wornReleaseBearing");
			R.Start();
			CHECKS(RG::ReleaseNoise(R.T) == 0, "release bearing: quiet with the clutch in (neutral)");
			// (Rolling in first, then foot off and on the brake: the clutch goes out and she idles.)
			R.Drive(1, 0.5, 2);
			R.T.Throttle = 0;
			R.T.Brake = 1;
			R.Run(1.5);
			CHECKS(RG::ReleaseNoise(R.T) > 0.4, "release bearing: noisy with the clutch out");

			R.New("lowGearboxOil");
			CHECKS(RG::GearboxLevel(R.T) < 0.45, "low gearbox oil: the level plug finds it low");
			RG::TopUpGearbox(R.Spec, R.T, 20);
			SIMTEST_NEAR(RG::GearboxLevel(R.T), 1, 1e-9, "topped up to the plug");
			CHECKS(!R.Has("lowGearboxOil"), "and it's mended");

			R.New("wornSynchro");
			R.Start();
			R.Drive(2, 1, 6);
			R.Drive(3, 1, 8);
			CHECKS(R.T.Speed > 3, "worn synchro: she drives");
			R.T.Throttle = 0;
			uint32_t Ev = 0;
			for (int k = 0; k < 8 * 60 && R.T.Gear != 0; k++)
			{
				R.Run(1.0 / 60);
				Ev |= R.Seen;
			}
			CHECKS(R.T.Gear == 0 && (Ev & EvJumpOut), "worn synchro: lift off and she jumps out of gear");
			R.New();
			R.Start();
			R.Drive(2, 1, 6);
			R.Drive(3, 1, 8);
			R.T.Throttle = 0;
			R.Run(8);
			CHECKS(R.T.Gear == 3, "sound: she stays in gear on the overrun");
		}

		SIMTEST_SECTION((std::string("Axles and shafts") + Kn).c_str());
		{
			R.New("wornJoint");
			R.Start();
			uint32_t Ev = 0;
			for (int k = 0; k < 4; k++)
			{
				R.Drive(1, 1, 2);
				Ev |= R.Seen;
				R.Drive(1, 0, 2);
				Ev |= R.Seen;
			}
			CHECKS(Ev & EvDriveClunk, "worn joint: a clunk as the drive goes on and off");
			R.New();
			R.Start();
			Ev = 0;
			for (int k = 0; k < 4; k++)
			{
				R.Drive(1, 1, 2);
				Ev |= R.Seen;
				R.Drive(1, 0, 2);
				Ev |= R.Seen;
			}
			CHECKS(!(Ev & EvDriveClunk), "sound: no clunk");

			R.New("rumblingBearing");
			const int Hub = R.WheelOf("hub", "worn");
			R.Start();
			R.Drive(2, 1, 40);
			double Others = 0;
			for (int i = 0; i < R.Wheels(); i++)
				if (i != Hub) Others = std::max(Others, RG::HubHeat(R.T, i));
			CHECKS(Hub >= 0 && RG::HubHeat(R.T, Hub) > Others + 10, "worn bearing: after a run its hub is hot, the others cool");

			R.New("lowAxleOil");
			CHECKS(RG::AxleLevel(R.T, 1) < 0.45, "low axle oil: the filler plug finds it low");
			RG::TopUpAxle(R.Spec, R.T, 1, 20);
			CHECKS(!R.Has("lowAxleOil"), "topped up: mended");

			R.New("brokenHalfShaft");
			R.Start();
			R.T.FourWD = false;
			R.T.DiffLock = false;
			R.Drive(1, 0.8, 6);
			// (A six-wheeler's other back axle still drives: her two are geared together.)
			if (R.Wheels() == 6) CHECKS(std::fabs(R.T.Speed) > 0.3, "broken half shaft on a six-wheeler: her other back axle still drives her");
			else CHECKS(std::fabs(R.T.Speed) < 0.3, "broken half shaft: in gear, the engine pulls and she doesn't move");
			R.T.DiffLock = true;
			R.Drive(1, 0.8, 6);
			CHECKS(std::fabs(R.T.Speed) > 0.5, "with the diff locked, the other wheel drives her");

			R.New("leakingAxleSeal");
			const int Seal = R.WheelOf("halfShaft", "seal");
			R.Start();
			R.Drive(2, 1, 30);
			CHECKS(Seal >= 2 && RG::GearOilLeakAt(R.Spec, R.T, Seal) > 0, "axle seal: oil leaks at that rear wheel");
			CHECKS(RG::AxleLevel(R.T, Seal / 2) < 1, "and the axle's level falls");
			CHECKS(R.T.FaultIn(RG::ShoesPlace(Seal).c_str(), "oily") > 0, "and its shoes are getting oily");
		}

		SIMTEST_SECTION((std::string("Brakes") + Kn).c_str());
		{
			auto Stop = [&](const char* Fault) {
				R.New(Fault);
				// (Worn shoes on her front axle, which does most of the stopping, so every kind shows it alike.)
				if (Fault && std::string(Fault) == "wornShoes")
					for (int i = 0; i < 6; i++) R.T.SetFault(RG::ShoesPlace(i).c_str(), "worn", i < 2 ? 1.0 : 0.0);
				R.Start();
				R.Drive(2, 1, 5);
				R.Drive(3, 1, 10);
				return R.StopFrom();
			};
			const double Good = Stop(nullptr), Worn = Stop("wornShoes"), Air = Stop("airInBrakes");
			if (getenv("DBG")) std::printf("stop good %.2f worn %.2f air %.2f\n", Good, Worn, Air);
			CHECKS(Worn > Good * 1.08, "worn shoes: she takes further to stop");
			CHECKS(Air > Good * 1.2, "air in the brakes: further to stop");
			R.New("airInBrakes");
			const double Spongy = RG::PedalTravel(R.T);
			RG::BleedBrakes(R.Spec, R.T, 1);
			CHECKS(RG::PedalTravel(R.T) < Spongy && !R.Has("airInBrakes"), "bled: a firm pedal, mended");

			R.New("seizedShoe");
			const int Shoe = R.WheelOf("shoes", "seized");
			R.Start();
			R.Drive(2, 1, 30);
			double Others = 0;
			for (int i = 0; i < R.Wheels(); i++)
				if (i != Shoe) Others = std::max(Others, RG::DrumHeat(R.T, i));
			CHECKS(Shoe >= 0 && RG::DrumHeat(R.T, Shoe) > Others + 10, "seized shoe: after a run its drum is the hot one");

			R.New("oilyShoes");
			const int Oily = R.WheelOf("shoes", "oily");
			CHECKS(Oily >= 0 && RG::BrakeShare(R.T, Oily) < 0.5 && RG::BrakeShare(R.T, Oily ^ 1) > 0.95, "oily shoes: that brake hardly bites, its partner does");

			R.New("brakeFluidLeak");
			const int Hose = R.WheelOf("brakeHose", "perished");
			const double Level = RG::BrakeFluidLevel(R.T);
			CHECKS(Level < 0.8, "brake fluid leak: the reservoir is low");
			R.T.Brake = 1;
			R.Run(10);
			CHECKS(Hose >= 0 && RG::BrakeFluidLeakAt(R.Spec, R.T, Hose) > 0 && RG::BrakeFluidLevel(R.T) < Level, "pedal down: fluid weeps from that hose and the level falls");
			R.T.Brake = 0;
			R.T.SetFault(RG::HosePlace(Hose).c_str(), "perished", 0);
			RG::TopUpBrakeFluid(R.Spec, R.T, 5);
			SIMTEST_NEAR(RG::BrakeFluidLevel(R.T), 1, 1e-9, "a new hose and topped up");
		}

		SIMTEST_SECTION((std::string("Steering and suspension") + Kn).c_str());
		{
			for (const char* Fault : {"wornTrackRodEnd", "wornSteeringBox"})
			{
				R.New(Fault);
				CHECKS(RG::SteerPlay(R.T) > 0.03, std::string(Fault) + ": free play in the steering");
				R.T.Steer = RG::SteerPlay(R.T) * 0.4;
				R.Run(1);
				CHECKS(std::fabs(R.T.Wheels[0].Steer) < 1e-6, std::string(Fault) + ": a little turn of the wheel and the road wheels don't move");
				R.T.Steer = 0.5;
				R.Run(2);
				CHECKS(R.T.Wheels[0].Steer > 0.05, std::string(Fault) + ": more, and they do");
			}
			R.New();
			R.T.Steer = 0.02;
			R.Run(1);
			CHECKS(std::fabs(R.T.Wheels[0].Steer) > 0, "sound: the smallest turn moves them");

			R.New("brokenLeaf");
			const int Leaf = R.WheelOf("spring", "leaf");
			R.Run(3);
			CHECKS(Leaf >= 0 && R.T.Wheels[size_t(Leaf)].Length < R.T.Wheels[size_t(Leaf ^ 1)].Length - 0.01, "broken leaf: that corner sits low");

			R.New("leakingDamper");
			const int Damper = R.WheelOf("damper", "leak");
			CHECKS(Damper >= 0 && RG::DamperShare(R.T, Damper) < 0.35, "leaking damper: it hardly damps");
			CHECKS(RG::GearOilLeakAt(R.Spec, R.T, Damper) > 0, "and weeps oil");
			R.New("wornShackle");
			CHECKS(R.WheelOf("shackle", "worn") >= 0 && R.Has("wornShackle"), "worn shackle dealt on one corner");
			// Topping up and bleeding (Docs/RunningGear.md "Topping up and bleeding"): gear oil into the gearbox's
			// level plug, then the rear axle's; brake fluid into the reservoir; the bleed nipple clears the air.
			R.New("lowGearboxOil");
			CHECKS(RoomFor(R.Fix, R.T, R.F, "gearOil") == 0, "low gearbox: no room with her plugs in");
			CHECKS(SetCap(R.T, R.F, "gearPlug", true), "the gearbox's level plug comes out");
			CHECKS(GearPlugLevel(R.T) < 0.5, "low gearbox: oil well under the plug");
			const double GearRoom = RoomFor(R.Fix, R.T, R.F, "gearOil");
			CHECKS(GearRoom > 0.5, "low gearbox: room for a litre or more");
			CHECKS(Pour(R.Fix, R.T, R.F, "gearOil", GearRoom + 2) <= GearRoom + 1e-9, "the rest runs out of the plug");
			CHECKS(GearPlugLevel(R.T) > 0.99 && !R.Has("lowGearboxOil"), "topped up: up to the plug, no fault");
			CHECKS(RoomFor(R.Fix, R.T, R.F, "brakeFluid") == 0, "gear oil can't go in the brakes");
			R.New("lowAxleOil");
			CHECKS(SetCap(R.T, R.F, "axlePlug", true) && RoomFor(R.Fix, R.T, R.F, "gearOil") > 0.3, "low axle: room at her filler plug");
			for (int k = 0; k < 20; k++) Pour(R.Fix, R.T, R.F, "gearOil", 0.25);
			CHECKS(AxlePlugLevel(R.T) > 0.99 && !R.Has("lowAxleOil"), "the axle topped up");
			R.New("airInBrakes");
			CHECKS(BleedNipple(R.Fix, R.T, 0.25) == EBrakeBleed::Air, "air in her brakes: bubbles at the nipple");
			int Beats = 0;
			while (BleedNipple(R.Fix, R.T, 0.25) == EBrakeBleed::Air && Beats < 200) Beats++;
			CHECKS(!R.Has("airInBrakes") && Beats < 60, "bled within fifteen seconds or so: clean fluid");
			CHECKS(ReservoirLevel(R.T) < 1, "bleeding used fluid");
			CHECKS(!SetCap(R.T, R.F, "brakeCap", true), "the reservoir's cap is under her bonnet");
			R.F.bBonnetOpen = true;
			CHECKS(SetCap(R.T, R.F, "brakeCap", true), "bonnet open: the cap comes off");
			for (int k = 0; k < 20; k++) Pour(R.Fix, R.T, R.F, "brakeFluid", 0.05);
			CHECKS(ReservoirLevel(R.T) > 0.99, "the reservoir topped up");
		}
	}
	return SimTest::Finish("gear_faults_test");
}
