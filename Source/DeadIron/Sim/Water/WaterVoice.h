// THE WATER'S SOUNDS (water stage W3, Docs/Water.md): computed sample by sample as Dead Iron computes
// them (src/audio/natureProcessor.js "the burn", src/audio/truckAudio.ts "water" and plunge, at 64766a9),
// with the soundscape's recordings (FRecordedWater) in their place where read. Plain C++17, mono floats; the Unreal side (Water/DIWaterSound.h) plays them.
//
//   Burn   running water's voice is BUBBLES: each bubble of air the water traps rings at a note set by
//          its size (small high, big low) and dies in hundredths of a second, a good third rising as it
//          comes up. Dozens a second, more the swifter; in spate bigger ones and the low roar of the bed
//          under them; from far off the single bubbles are lost and only their wash is left.
//   Wash   the water round a truck's wheels (or a player's legs): a broad hiss and slosh, louder and
//          brighter the harder she goes through it (Dead Iron's band pass at 600 + 900 x wash Hz).
//   Plunge a wheel or a body running into water fast: a deep thump and the crash of the spray (two
//          bursts of noise, a 240 Hz low pass over 0.3 s and a 1500 Hz band over 0.55 s).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace DeadIronSim
{
// Small helpers the voices share.
struct FVoiceNoise
{
	uint32_t Seed = 987654321u;
	double Rnd();             // 0..1 (Dead Iron's xorshift)
	double White() { return Rnd() * 2.0 - 1.0; }
	// Pink noise, as natural noise is: three smoothings of white summed (Dead Iron's pink()).
	double P0 = 0, P1 = 0, P2 = 0;
	double Pink();
};

// A biquad (Web Audio's own: the RBJ cookbook), for the band and low passes Dead Iron's sounds go through.
struct FBiquad
{
	double B0 = 1, B1 = 0, B2 = 0, A1 = 0, A2 = 0, X1 = 0, X2 = 0, Y1 = 0, Y2 = 0;
	void LowPass(double Hz, double Q, double Rate);
	void BandPass(double Hz, double Q, double Rate);   // 0 dB at its middle (Web Audio's 'bandpass')
	double Run(double X);
};

// The soundscape's recordings of the water (Data/Sounds/Water, read loose by LoadRecordedWater in
// WaterRecorded.cpp): a burn babbling and one in spate (crossfaded), the wash round a truck's wheels, and
// plunges. Where they are read they play in place of the computed bubbles, hiss and bursts; the sim still sets
// how swift, how big, how far, how hard and when.
struct FRecordedWater
{
	std::vector<float> BurnCalm, BurnSpate, Wash;
	std::vector<std::vector<float>> Plunges;
	double Rate = 48000.0;
	bool AnyBurn() const { return !BurnCalm.empty() && !BurnSpate.empty(); }
};
bool LoadRecordedWater(const std::string& Dir, FRecordedWater& Out, std::string* Why = nullptr);

class FBurnVoice
{
public:
	explicit FBurnVoice(double InRate = 44100.0, uint32_t Seed = 987654321u);
	// What there is to hear (eased by the caller): On 0 nothing (no work), Swift 0..1 (its current over
	// 1.2 m/s), Spate 0..1, Far 0..1 (distance over 45 m).
	void Set(bool bOn, double Swift, double Spate, double Far);
	// N samples, written (not added) to Out, about -1..1 at full level.
	void Render(float* Out, int N);
	// The recordings to play in place of the computed bubbles (null: computed). Kept, not copied.
	void SetRecorded(const FRecordedWater* R) { Rec = R; }

private:
	struct FBubble
	{
		double A = 0, Ph = 0, W = 0, Up = 1, D = 1;
	};
	void NewBubble(double Lo, double Hi, double Amp);
	double Ring();
	double Rate;
	FVoiceNoise Noise;
	FBubble Bubbles[22];
	double BedL = 0, BedB = 0, Roar = 0;
	bool bOn = false;
	double Swift = 0.5, Spate = 0, Far = 0;
	const FRecordedWater* Rec = nullptr;
	double RPos = 0, RLp = 0, RLp2 = 0;
};

class FWashVoice
{
public:
	explicit FWashVoice(double InRate = 44100.0, uint32_t Seed = 12345u);
	// How much she is going through water: Dead Iron's swash, the sum over her wheels of depth x speed
	// (m x m/s), 0 none; Level the voice's own (Dead Iron's 0.32 for a truck).
	void Set(double Swash, double Level = 0.32);
	// A plunge: Mag 0..1 (Dead Iron's: depth x speed over 1.2, at most 1).
	void Plunge(double Mag, double Level = 0.8);
	// N samples, written to Out.
	void Render(float* Out, int N);
	// True while there is anything to hear (the caller can stop playing when it is not).
	bool Sounding() const;
	// The recordings to play in place of the computed wash and plunges (null: computed). Kept, not copied.
	void SetRecorded(const FRecordedWater* R) { Rec = R; }

private:
	struct FBurst
	{
		FBiquad F;
		double Level = 0, Fall = 1;   // the level now, its fall a sample (to 0.001 over its length)
		int Left = 0;
	};
	double Rate;
	FVoiceNoise Noise;
	FBiquad Band;
	double WantGain = 0, Gain = 0, WantHz = 600, Hz = 600, T = 0;
	int Retune = 0;
	FBurst Bursts[6];
	const FRecordedWater* Rec = nullptr;
	double WPos = 0;
	struct FTake
	{
		const std::vector<float>* S = nullptr;
		double Pos = 0, Level = 0;
	} Takes[2];
};
} // namespace DeadIronSim
