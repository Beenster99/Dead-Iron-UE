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
// Plain C++17, no Unreal; TruckSound/DITruckSound mixes them into her engine voice after her own layers.
#pragma once

#include <cstdint>

namespace DeadIronSim
{
// How present each fault's noise is on her now, 0 none .. 1 worst (Fix/EngineTests.h FaultNoises reads it off her).
struct FFaultNoise
{
	double Knock = 0, Tap = 0, Whine = 0, Slip = 0, Hiss = 0, Puff = 0;
	bool Any() const { return Knock > 0 || Tap > 0 || Whine > 0 || Slip > 0 || Hiss > 0 || Puff > 0; }
};

class FFaultLayers
{
public:
	explicit FFaultLayers(double InRate = 48000.0, uint32_t Seed = 7331u);
	// Each frame: the faults' noises, her revs, the rack (0..1), whether she runs (turning on her own), her coolant (C).
	void Set(const FFaultNoise& N, double Rpm, double Fuel, bool bRunning, double Temp, double Dt);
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

	double Rate;
	uint32_t Seed;
	FFaultNoise Want;
	double Rpm = 0, Fuel = 0, Temp = 20, RpmWas = 0, Rising = 0;
	bool bRunning = false;
	// Levels now (eased toward what's wanted), phases of the crank and the camshaft, each hit's envelope.
	double KnockG = 0, TapG = 0, WhineG = 0, SlipG = 0, HissG = 0, PuffG = 0;
	double Crank = 0, Cam = 0, WhinePh = 0, SlipPh = 0, SlipWob = 0;
	double KnockEnv = 0, TapEnv = 0, PuffEnv = 0;
	FBiquad KnockLp, TapBp, HissBp, PuffBp, SlipBp;
};
} // namespace DeadIronSim
