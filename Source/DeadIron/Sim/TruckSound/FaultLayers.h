// THE ENGINE'S FAULTS AS THEY ARE HEARD (fault-finding stage D3, Docs/EngineFaults.md "Sounds"): extra layers laid
// over her own sounds, never in place of them (the person: "keep [the start sounds] and augment additional sound
// layers over them"). Each answers to how present a fault is on her part, and is silent, adding exactly nothing,
// when she has none, so a sound truck sounds as she always has (SimTest truck_sound_test checks it).
//
//   knock   worn big ends: a deep thud once a turn of her crank, louder with load
//   tap     a sticking valve: a sharp tick from the top, once a turn of her camshaft, worst cold
//   whine   a failed water pump: its bearing singing with her revs
//   slip    a slack fan belt: a squeal as she revs up and when the dynamo or fan load it
//   hiss    a split intake hose: air sucked in past the filter, louder with her revs
//   puff    a burnt valve: a chuff in her exhaust's beat, once a cycle
// And the soundscape's recorded hints (Docs/Sound.md "Fault hints", Data/Sounds/Faults, read loose like the chassis
// pieces): subtle, mechanical, timed to her firings, never a cough or a gurgle (the person, 2 Dec 2026):
//   nail    a dribbling injector: a hard metallic knock on that cylinder's firing, once a cycle
//   gasket  a head gasket blown between two cylinders: a faint tick of escaping gas on both their firings
//   spark   a weak ignition (coil, condenser, points, cap, a lead): a bang in her exhaust after some misses
//   lean    a blocked carb jet: now and then a pop back through the carb, most as she's revved
//   rich    a clogged air filter or a flooding carb: a low woolly burble under her, the odd pop on the overrun
// Her misses themselves (the beat dropping) are the engine model's (Vehicle/Engine.cpp), heard in her recorded voice
// and her pipes; these layers only add what a real engine adds to a miss.
// Plain C++17, no Unreal; TruckSound/DITruckSound mixes them into her engine voice after her own layers.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace DeadIronSim
{
// How present each fault's noise is on her now, 0 none .. 1 worst (Fix/EngineTests.h FaultNoises reads it off her).
struct FFaultNoise
{
	double Knock = 0, Tap = 0, Whine = 0, Slip = 0, Hiss = 0, Puff = 0;
	double Nail = 0, Gasket = 0, Spark = 0, Lean = 0, Rich = 0;
	bool Any() const
	{
		return Knock > 0 || Tap > 0 || Whine > 0 || Slip > 0 || Hiss > 0 || Puff > 0 || Nail > 0 || Gasket > 0 || Spark > 0 || Lean > 0 ||
			   Rich > 0;
	}
};

// How much louder each fault's noise is to whoever listens close (the listening rod, Sim/TruckSound/Listen.h): 1 as it
// is heard in the air. Applied on top of how present the fault is, so a fault she hasn't stays silent however close.
struct FFaultFocus
{
	double Knock = 1, Tap = 1, Whine = 1, Slip = 1, Hiss = 1, Puff = 1;
	double Nail = 1, Gasket = 1, Spark = 1, Lean = 1, Rich = 1;
};

// The recorded hints (Data/Sounds/Faults), mono, at their own rate. Empty ones are simply not heard.
struct FFaultGrains
{
	std::vector<float> Nail, Tick, Pop, Spit, Burble;
	double Rate = 48000.0;
	bool Any() const { return !Nail.empty() || !Tick.empty() || !Pop.empty() || !Spit.empty() || !Burble.empty(); }
};
// Dir: …/Data/Sounds/Faults. False (and Why) if any is missing or not 16-bit PCM; the ones read are kept in Out.
bool LoadFaultGrains(const std::string& Dir, FFaultGrains& Out, std::string* Why = nullptr);

class FFaultLayers
{
public:
	explicit FFaultLayers(double InRate = 48000.0, uint32_t Seed = 7331u);
	// The recorded hints to play (kept, not copied: they must outlive this). Null: only the computed layers.
	void SetGrains(const FFaultGrains* InGrains) { Grains = InGrains; }
	// Each frame: the faults' noises, her revs, the rack (0..1), whether she runs (turning on her own), her coolant (C).
	void Set(const FFaultNoise& N, double Rpm, double Fuel, bool bRunning, double Temp, double Dt, int Cylinders = 6);
	// Who listens close: each noise's gain (all 1 when nobody does).
	void SetFocus(const FFaultFocus& F) { Focus = F; }
	// A firing she has just missed (the engine model's, as her pipes hear it): what a real engine may add to it.
	void Missed();
	// N mono samples ADDED to Out (nothing at all added while every layer is silent).
	void Render(float* Out, int N);
	// For the tests: whether anything is sounding.
	bool Sounding() const;

private:
	struct FBiquad
	{
		double B0 = 1, B1 = 0, B2 = 0, A1 = 0, A2 = 0, X1 = 0, X2 = 0, Y1 = 0, Y2 = 0;
		double Run(double X);
		void Band(double Hz, double Q, double Rate);
		void Low(double Hz, double Q, double Rate);
	};
	double White();

	// One recorded hint sounding: where in its samples, how fast through them, how loud.
	struct FShot
	{
		const std::vector<float>* S = nullptr;
		double Pos = 0, Step = 1, Gain = 0;
	};
	void Fire(const std::vector<float>& S, double Gain, double Pitch);
	void OnFiring();
	double Uni() { return (White() + 1) * 0.5; }

	double Rate;
	uint32_t Seed;
	const FFaultGrains* Grains = nullptr;
	FShot Shots[8];
	int Cyl = 6, Firing = 0, PopIn = 0;
	double BurbleG = 0, BurblePos = 0, PopRest = 0;
	FFaultNoise Want;
	FFaultFocus Focus;
	double Rpm = 0, Fuel = 0, Temp = 20, RpmWas = 0, Rising = 0;
	bool bRunning = false;
	// Levels now (eased toward what's wanted), phases of the crank and the camshaft, each hit's envelope.
	double KnockG = 0, TapG = 0, WhineG = 0, SlipG = 0, HissG = 0, PuffG = 0;
	double Crank = 0, Cam = 0, WhinePh = 0, SlipPh = 0, SlipWob = 0;
	double KnockEnv = 0, TapEnv = 0, PuffEnv = 0;
	FBiquad KnockLp, TapBp, HissBp, PuffBp, SlipBp;
};
} // namespace DeadIronSim
