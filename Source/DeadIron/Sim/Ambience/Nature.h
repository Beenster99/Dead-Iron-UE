// THE WORLD'S OWN SOUND (Docs/Sound.md): the wind, the trees in it, the rain and the birds, computed
// sample by sample as Dead Iron computes them (src/audio/ambienceModel.ts, natureProcessor.js "wind" and
// "trees", rainSound.ts and ambience.ts's bird calls, at 64766a9), so nothing recorded. Plain C++17, no
// Unreal types; the Unreal side (Ambience/DIAmbience.h) plays them.
//
//   How much   FAmbientEnv (the hour, the daylight, the weather, the trees round you, the lie of the land)
//              gives the wind's strength, how much the trees say, and how often birds and owls call.
//   Wind       turbulent air: three random drifts on each other (a gust's swell, the buffets in it, the
//              flutter in those); the stronger the moment, the louder and brighter. Each ear its own buffets.
//   Trees      leaves as grains (ticks of their own pitch, more the harder it blows), needles as a sigh.
//   Rain       a patter: noise whose loudness flickers as drops land, high passed; in a cab duller and louder
//              (the roof's drumming).
//   Birds      each call a run of notes: a pipe's or a flute's tone whose pitch follows a curve and whose
//              loudness swells and dies as a breath does; a little of the place's echo after it.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace DeadIronSim
{
// ---------------------------------------------------------------- how much of each (ambienceModel.ts)

struct FAmbientEnv
{
	double Hour = 10.0;       // 0..24
	double Daylight = 1.0;    // 0 night .. 1 day
	double Rain = 0.0, Cloud = 0.0, Fog = 0.0;   // the weather now, 0..1
	std::string Biome = "forest";   // forest, moor, valley, coast, ...
	double Cover = 0.0;       // tree cover round you, 0..1
	double Crest = 0.0;       // m above the ground round about (+ a crest, - a hollow)
};

struct FBiomeAmbience
{
	double Birds = 1.0, Wind = 1.0, Water = 1.0;
};
FBiomeAmbience BiomeAmbience(const std::string& Id);

// The wind, 0.03 still .. 1.6 a gale.
double WindLevel(const FAmbientEnv& E);
// How much the trees say in the wind.
double TreeHiss(const FAmbientEnv& E, double Wind);
// How near the first or last light it is, 0..1.
double Dawnness(double Hour);
// Bird calls a minute within hearing (none at night, in the rain or a gale), and an owl's at night.
double BirdRate(const FAmbientEnv& E);
double OwlRate(const FAmbientEnv& E);

enum class EBird : uint8_t { Chaffinch, Blackbird, Pigeon, Cuckoo, Curlew, Oystercatcher, Owl };
const char* BirdName(EBird B);
// Which bird calls (R a random number 0..1): Scotland's, by the trees and the open ground round you.
EBird PickBird(const FAmbientEnv& E, double R);

// ---------------------------------------------------------------- shared bits

struct FAmbNoise
{
	uint32_t Seed = 987654321u;
	double Rnd();
	double White() { return Rnd() * 2.0 - 1.0; }
};

struct FPinkState
{
	double P0 = 0, P1 = 0, P2 = 0;
	double Next(FAmbNoise& N);
};

// ---------------------------------------------------------------- the wind and the trees (natureProcessor.js)

// The soundscape's recordings of the outdoors (the person, 7 Dec 2026: recorded sound first, computed only for
// shaping): Data/Sounds/Nature/*.wav, read loose (NatureRecorded.cpp). Where they are read, the wind, the trees, the
// rain and each bird's call play them, the wind's gusts, the trees' share and the rain's strength still computed here;
// where they aren't, the computed voices play as before.
struct FRecordedNature
{
	std::vector<float> WindSoft, WindStrong, Leaves, Needles, RainLight, RainHeavy, RainRoof;
	std::vector<std::vector<float>> Birds[7];   // each kind's takes (EBird order)
	std::vector<std::vector<float>> Thunder;    // rolls of thunder (Weather/DISky.cpp plays them, filtered by distance)
	double Rate = 48000.0;
	bool AnyWind() const { return !WindSoft.empty() && !WindStrong.empty(); }
	bool AnyRain() const { return !RainLight.empty() && !RainHeavy.empty() && !RainRoof.empty(); }
};
bool LoadRecordedNature(const std::string& Dir, FRecordedNature& Out, std::string* Why = nullptr);

class FWindVoice
{
public:
	explicit FWindVoice(double InRate = 48000.0, uint32_t Seed = 987654321u, double Gust = 0.5);
	// How hard it blows (WindLevel), the cover (0..1) and how much of it conifers (0..1). Eased inside.
	void Set(double Wind, double Cover, double Needles);
	// N stereo frames, interleaved L R, written (not added) to Out; about -1..1.
	void Render(float* Out, int N);
	// The recordings to play in place of the computed wind and trees (null: computed). Kept, not copied.
	void SetRecorded(const FRecordedNature* R) { Rec = R; }

private:
	struct FDrift
	{
		double V = 0, To = 0, N = 0, Mean = 1;
	};
	struct FLeaf
	{
		double E = 0, Y1 = 0, Y2 = 0, C = 0, R2 = 0, B = 0;
	};
	struct FChan
	{
		FPinkState Pink;
		double L1 = 0, L2 = 0, Bl = 0, Bb = 0, Hl = 0, Hb = 0, Sl = 0, Sb = 0;
		FLeaf Leaf;
	};
	double Drift(FDrift& D, int Block);
	void TuneLeaf(FLeaf& L);
	double Rate;
	double Swing;
	FAmbNoise Noise;
	FDrift Swell, Note, Buffet[2], Flutter[2];
	FChan Ch[2];
	double SWind = 0.3, SCover = 0, SNeedles = 0.5;
	double TWind = 0.3, TCover = 0, TNeedles = 0.5;
	const FRecordedNature* Rec = nullptr;
	double RPos[2] = {0, 0};   // each ear's place in the loops (half a loop apart, for width)
};

// ---------------------------------------------------------------- the rain (rainSound.ts)

class FRainVoice
{
public:
	explicit FRainVoice(double InRate = 48000.0, uint32_t Seed = 13579u);
	// How hard it rains now (0..1) and whether you are under a roof (a cab). Eased inside (0.4 s).
	void Set(double Rain, bool bInCab);
	// The level Dead Iron gives the rain: 0.16 x rain^0.7 (x1.4 in a cab).
	static double LevelFor(double Rain, bool bInCab);
	// N stereo frames, interleaved, ADDED to Out.
	void Render(float* Out, int N);
	// The recordings to play in place of the computed patter (null: computed). Kept, not copied.
	void SetRecorded(const FRecordedNature* R) { Rec = R; }

private:
	double Rate;
	FAmbNoise Noise;
	const FRecordedNature* Rec = nullptr;
	double RainNow = 0, RPos[2] = {0, 0};
	bool bCab = false;
	double Flick[2] = {1, 1};
	int FlickAt = 0;
	double HsL[4] = {}, HsR[4] = {}, LsL[4] = {}, LsR[4] = {};   // each ear's filters (x1 x2 y1 y2)
	double Gain = 0, WantGain = 0, Tone = 6000, WantTone = 6000;
};

// ---------------------------------------------------------------- a bird's call (ambience.ts call/sing)

class FBirdSong
{
public:
	explicit FBirdSong(double InRate = 48000.0) : Rate(InRate) {}
	// Makes the call of a kind (R draws the random choices), at a level (Dead Iron's birds.gain 0.09 is 1).
	// Returns its length in seconds (the echo's tail included).
	double Start(EBird Kind, uint32_t Seed, double Level = 1.0);
	// N mono samples ADDED to Out. True while there is anything left to hear.
	bool Render(float* Out, int N);
	bool Sounding() const { return bSounding; }
	// The recorded calls to play in place of the computed ones (null: computed). Kept, not copied.
	void SetRecorded(const FRecordedNature* R) { Rec = R; }
	// How far off the perch should be for this kind (m): near .. far, and how high (m).
	static void PerchFor(EBird Kind, double& Near, double& Far, double& High);

private:
	struct FNote
	{
		double Start = 0, Dur = 0;   // s from the call's start
		std::vector<float> Hz, Amp;  // curves over the note
		bool bFlute = false;
	};
	void Sing(double& T, double Gap, double Dur, double Level, double Attack, bool bFlute, double Trem, double TremDepth, const std::vector<double>& HzCurve);
	double Rate;
	std::vector<FNote> Notes;
	double Clock = 0, Length = 0, Phase = 0;
	bool bSounding = false;
	FAmbNoise Noise;
	// The echo: a few single returns and a dying, darkening wash (a short feedback delay through a low pass).
	std::vector<float> Delay;
	int DelayAt = 0;
	double EchoLp = 0, Echo = 0.5;
	// A recorded call, when one is playing: its take, where it is, and its level.
	const FRecordedNature* Rec = nullptr;
	const std::vector<float>* Take = nullptr;
	double TakePos = 0, TakeLevel = 0;
};

// The birds' rate, as Dead Iron's Poisson clock: seconds to the next call (R 0..1).
double NextCallIn(double PerMinute, double R, double Floor);
} // namespace DeadIronSim
