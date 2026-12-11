// V3 ENGINE SOUND, M4b (Docs/V3.md): the V3 pilot's running engine as recorded loops, played by Fix/DIEngineAudio.
// This is the plan of it, plain C++17 so SimTest checks it: which loops (Data/V3/audio.json, each with the revs its
// firing was measured at), how loud each is at the engine model's revs, and the two things that keep a held note from
// sounding like a loop:
//   - two read heads on a loop, half a loop apart, crossfaded slowly and at random (HeadMix), so its seam and its
//     pattern never come round at the same place twice;
//   - above WanderFrom rpm, the governor's small hunt (Wander): the pitch drifts a few tenths of a percent.
// Sample-led: everything heard is a recording; the numbers here only move volume and playback rate.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronV3
{
struct BedLoop
{
	std::string Name;    // the sound's name (/Game/Fix/Sounds/<Name>, from Data/Sounds/V3/<Name>.wav)
	double Rpm = 0;      // the revs it was recorded at (its firing rate in Hz x 20, six cylinders)
	double Gain = 1;
	double Seconds = 0;  // its length
	bool bTwoHeads = false;
};

struct Bed
{
	std::vector<BedLoop> Loops;  // slowest first
	double WanderFrom = 1300;    // rpm
	double WanderDepth = 0.004;  // of the pitch, at most
	double HeadMinS = 2.5, HeadMaxS = 6.0;  // how long a head crossfade holds before choosing again
	double HeadTau = 1.2;        // s: how fast it slides
	// (M5) One-shots, by sound name ("" where there is none): she catches and settles, she is shut off and runs
	// down, she stalls. While the catch plays, the loops come up under its tail.
	std::string Catch, Stop, Stall;
	double CatchSeconds = 0;
	bool Valid() const { return !Loops.empty(); }
};

// Data/V3/audio.json: {"loops": [{name, rpm, gain, seconds, two_heads}], "wander_from", "wander_depth",
// "shots": {catch, catch_seconds, stop, stall}}.
// Loops must have names and rising rpm; a bad file reads as an empty bed (and says why in Errors).
Bed ReadBed(const DeadIronSim::Json& J, std::vector<std::string>* Errors = nullptr);

// Each loop's share at these revs: the two either side of them at equal power, on a scale of ratios; below the
// first or above the last, that one alone. Out gets one weight per loop.
void Weights(const Bed& B, double Rpm, std::vector<double>& Out);
// (M5) How much of the loops is heard this far (s) into a catch: none at first, all by its end (the catch's
// own recording fades out as they come up). 1 with no catch.
double CatchShare(const Bed& B, double Elapsed);
// The same for a catch Seconds long (the recorded engines pick one of several, Sim/TruckSound/RecordedEngine).
double CatchShareOver(double Seconds, double Elapsed);
// The rate a loop plays at for these revs (Rpm / its own), clamped to Lo..Hi.
double RateOf(const BedLoop& L, double Rpm, double Lo = 0.25, double Hi = 1.6);

// A small deterministic random source (so the tests can replay it).
struct Rand
{
	uint32_t S = 0x9E3779B9u;
	explicit Rand(uint32_t Seed = 0x9E3779B9u) : S(Seed ? Seed : 1u) {}
	double Next();  // 0..1
};

// Two heads' share of a loop: X slides toward a target chosen at random every few seconds. Gains are equal power
// (cos, sin of X * pi/2), so the loop's loudness doesn't move as it slides.
struct HeadMix
{
	double X = 0.5, Target = 0.5, Hold = 0;
	void Step(const Bed& B, double Dt, Rand& R);
	double GainA() const;
	double GainB() const;
};

// The governor's hunt at speed: a slow random drift of the pitch, nothing below WanderFrom, full depth by 200 rpm
// above it. Factor() is the multiplier on every loop's rate.
struct Wander
{
	double Now = 0, Target = 0, Hold = 0;
	void Step(const Bed& B, double Rpm, double Dt, Rand& R);
	double Factor(const Bed& B, double Rpm) const;
};
} // namespace DeadIronV3
