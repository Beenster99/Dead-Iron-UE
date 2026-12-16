// THE GRANULAR ENGINE (engine plan E2/E3, 14 Dec 2026; Docs/EngineSound.md): one real engine's recording, cut into its own
// engine cycles, played back cycle by cycle at whatever revs the engine model says.
//
// The plan's principle: "the engine conducts, the recordings play". Tools/sound/engine_extract.py tracks the revs through
// a recording of one engine (a slow sweep, some revving, a start), cuts it at its firing pulses into GRAINS of one whole
// engine cycle each (two turns of the crank: as many firings as she has cylinders), tags each with its own rpm and whether
// the revs were rising (PULLING, under throttle) or falling (COASTING, foot off), and writes a BANK:
// Data/Sounds/Engines/<bank>_grains.wav (the grains end to end, each with a few ms of what followed it, for the join) and
// <bank>_grains.json (where each starts, how long, its rpm, pull or coast, its level).
//
// Played (GranularEngine), every cycle heard is a real cycle of that engine recorded at (nearly) the revs asked for: the
// next grain is one of the few recorded nearest the revs now, never the one just played, joined to the last with a short
// equal-power crossfade, and played a few percent faster or slower to land exactly on them. Pulling and coasting are two
// streams of grains blended by how hard she pulls. Nothing is looped and nothing is stretched far, so a rev never sounds
// like a recording sped up, and nothing changes but what the model asks (no recording can rev by itself).
//
// Plain C++17 (SimTest/EngineVoice checks it, granular_test); played in the game by the MetaSound node DI Granular Engine
// (Fix/DIGranularNode.cpp), which renders it on the audio thread.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;

struct GrainBank
{
	struct Grain
	{
		uint32_t Start = 0, Len = 0;   // samples into Pcm; Len is the cycle (Xfade more follow it in Pcm)
		float Rpm = 0;
		float Gain = 1;                // to the bank's smoothed level at its revs (so neighbours never jump)
	};
	std::string Name;
	int Rate = 48000, Cylinders = 4;
	uint32_t Xfade = 96;
	double IdleRpm = 0, TopRpm = 0;
	// Louder up the revs (the person's rule, 11 Dec 2026: "higher revs = louder"): RevDb more at TopRpm than at IdleRpm,
	// on a log scale of revs, half under and half over the recording's own level ("rev_db" in the plan).
	double RevDb = 10;
	std::vector<float> Pcm;
	std::vector<Grain> Pull, Coast;   // each by rpm, slowest first
	// (14 Dec 2026) A TAKE bank ("mode": "take"): one recording kept whole, its cycles in the order recorded. The engine
	// then plays it forward as recorded and only moves within it when the revs asked for are elsewhere (Follow).
	bool Take = false;
	struct Mark
	{
		uint32_t Start = 0, Len = 0;
		float Rpm = 0;
		bool Pull = true;
		int Next = -1;   // the cycle straight after it on the recording (-1: a gap there)
		int Run = 0;     // how many cycles follow it on the recording within 8 % of its revs
		float Gain = 1;  // brings its stretch of the recording most of the way to the take's middle level
	};
	std::vector<Mark> Seq;
	bool Valid() const { return Rate > 0 && !Pcm.empty() && (!Pull.empty() || !Coast.empty()); }
	double Lowest() const;
	double Highest() const;
};

// A bank from its plan (<bank>_grains.json) and its sound (mono 16-bit PCM wav). Errors say why not.
bool ReadGrainBank(const Json& Plan, const std::vector<float>& Pcm, int PcmRate, GrainBank& Out, std::string* Error = nullptr);
bool LoadGrainBank(const std::string& JsonPath, const std::string& WavPath, GrainBank& Out, std::string* Error = nullptr);
// A mono or stereo 16-bit PCM wav file into -1..1 floats (stereo mixed down).
bool ReadWav16(const std::string& Path, std::vector<float>& Out, int& Rate, std::string* Error = nullptr);

class GranularEngine
{
public:
	// The bank (must outlive this) and this voice's own random rolls.
	void SetBank(const GrainBank* Bank, uint32_t Seed = 1);
	const GrainBank* Bank() const { return B; }
	// The revs to play at, in the bank's own terms, and how hard she pulls (0 coasting .. 1 pulling).
	void Set(double Rpm, double Load);
	// N samples at OutRate into Out (overwritten).
	void Render(float* Out, int N, int OutRate);
	// The last grain's playback rate against its recorded revs (1: exactly as recorded), for the sweep test: how far the
	// recording is being stretched to meet the revs asked for.
	double Stretch() const { return LastStretch; }
	// The grains started so far (the test's: every one a real cycle).
	uint64_t GrainsPlayed() const { return Played; }
	// The loudness the revs give now (1 at the bank's middle revs; RevDb from idle to top).
	double RevGain() const;
	// Never further from the recording's own speed than this, either way (past the bank's slowest or fastest grain the
	// sound stays there and stops following).
	static constexpr double MaxStretch = 1.6, MinStretch = 0.6;

private:
	struct Stream
	{
		int Grain = -1, Prev = -1;
		double Pos = 0;
		int Old = -1;          // the grain fading out under the new one
		double OldPos = 0;
		uint32_t Fade = 0;     // samples of the crossfade done (Xfade: none running)
	};
	const GrainBank* B = nullptr;
	Stream S[2];   // pulling, coasting
	double Rpm = 0, Load = 1;
	float Loud = -1;   // the rev loudness now (eased per sample, so a jump in revs never clicks)
	uint32_t Rng = 1;
	double LastStretch = 1;
	uint64_t Played = 0;
	double Next01();
	int Pick(const std::vector<GrainBank::Grain>& L, int Prev);
	float StreamSample(Stream& St, const std::vector<GrainBank::Grain>& L, double Step);
	// A take bank: the recording played forward, one read head (and the one fading out after a move).
	struct Follow
	{
		int Cur = -1;
		double Pos = 0;
		int Old = -1;
		double OldPos = 0;
		uint32_t Fade = 0, FadeLen = 1;
		double G = -1;   // the level gain heard, eased toward the cycle's own (-1: not started)
	} F;
	int Move(int From);
	float FollowSample(double Step);
public:
	// The take's read head moved somewhere else in the recording this many times (the test: a steady speed holds still).
	uint64_t Moves() const { return MovesMade; }
private:
	uint64_t MovesMade = 0;
};
} // namespace DeadIronSim
