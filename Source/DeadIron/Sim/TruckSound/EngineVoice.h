// THE ENGINE VOICE (15 Dec 2026, after the 0.17.0 playtest; Docs/EngineSound.md): one truck's whole engine sound, made
// live from the engine model's numbers, so nothing it plays can rev, start or idle by itself.
//
// The person, 15 Dec: (1) recordings were simply played (a cold start played its whole long take after the buttons were
// let go; revving played the recorded revving), they wanted them "blended into the user input"; (2) every start was the
// same, they wanted the recordings to be "an influence to the sound and not the only type"; (3) the driving sounds did
// not match the rev counter, revved very high, too little bass; and the synthesised engines in the game too, with a
// switch in Settings between synthesised and real.
//
// So the voice has two SOURCES behind one set of inputs (the engine model's, every frame):
//  RECORDED   single firing strokes cut from the person's own recordings (Tools/sound/make_strokes.py: a steady
//             stretch of each engine family's idle, one stroke per cylinder firing, each with its tail), fired at the
//             firing rate of the revs asked (rpm x cylinders / 120: on the rev counter exactly), overlapped and added.
//             Throttle and load bring them up and open their tone; a sub layer at the firing rate and half of it keeps
//             the bass (deeper for bigger engines).
//  SIMULATED  Engine Simulator's renders (the EngineSoundSimulator bench's clips: steady loops at known revs and loads),
//             crossfaded by revs and load and played at rate rpm / loop rpm (never stretched past MaxStretch).
// Both: the starter turns only while the model cranks (its own recorded turning, at the model's crank speed), the
// first firings stumble in (this start's own misses and how soon it settles, by coolant and mixture), and then it is
// the running voice at the model's revs. Each TRUCK has its own character for life (Seed: tone, cylinder unevenness,
// tappet tick, exhaust colour, a hair of pitch), and each START its own rolls.
//
// Plain C++17 (SimTest/EngineVoice: engine_voice_test); rendered in the game by the MetaSound node "DI Engine Voice"
// (Fix/DIEngineVoiceNode.cpp) on the audio thread; offline previews with the same code (SimTest/EngineVoice/render).
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace DeadIronSim
{
enum class EVoiceSource : uint8_t
{
	Recorded = 0,
	Simulated = 1,
};

// What the engine model says, every frame (written on the game thread, read by the audio thread's next block).
struct VoiceInput
{
	double Rpm = 0;        // crank revs now (the rev counter)
	double Throttle = 0;   // 0..1, the pedal (the rack)
	double Load = 0;       // 0..1, how hard she is pulling (0 coasting or free revving in neutral)
	bool Cranking = false; // the starter is turning her
	bool Running = false;  // she is firing on her own
	double CrankRpm = 0;   // the starter's speed (the model's: ~165 healthy, ~80 flat)
	double CoolantC = 20;  // cold catch is slow and rough, hot is quick
	double Rough = 0;      // 0..1 misfire and roughness from faults
};

// One engine family's sounds (shared by every truck of its kinds, read once): Data/Sounds/Engines/voice/<set>.json + wavs.
struct VoiceSet;

// A kind's place in the sets (Data/Sounds/Engines/voice/voice.json "kinds"): which set for each source, its cylinders,
// idle and max revs (the model's, from Data/Sim/Vehicles), how deep (Pitch under 1 = bigger engine), its bass.
struct VoiceKind
{
	std::string Recorded, Simulated;  // set names
	int Cylinders = 6;
	double IdleRpm = 600, MaxRpm = 2600;
	double Pitch = 1;     // the strokes' tone (not their rate: that is always the revs')
	double Sub = 0.5;     // the sub layer's level (0..1)
	double BodyHz = 200, BodyDb = 0;   // the recorded take's body put back where it is hollow (a peak, dB)
	double GainDb = 0;    // the kind's whole voice, up or down
	double RevDb = 0;     // more rise from idle to the governed top, on both sources
	double RevPitch = 0;  // the recorded take's tone rising with the revs: (rpm / idle) ^ this, at most 1.9x
	double SubHz = 48;    // its thump's note (deeper for bigger engines)
	double WhineDb = 0;   // (kept with the gear whine as before: Layers)
};

class VoiceLibrary
{
public:
	// Reads voice.json and every set it names from Dir (Data/Sounds/Engines/voice). False and Error if any is missing.
	bool Load(const std::string& Dir, std::string* Error = nullptr);
	const VoiceKind* Kind(const std::string& Name) const;
	const VoiceSet* Set(const std::string& Name) const;
	~VoiceLibrary();
	VoiceLibrary();
	VoiceLibrary(const VoiceLibrary&) = delete;
	VoiceLibrary& operator=(const VoiceLibrary&) = delete;

private:
	struct Impl;
	std::unique_ptr<Impl> P;
};

class EngineVoice
{
public:
	EngineVoice();
	~EngineVoice();
	// Which truck (its kind) from which library, its lifelong Seed (the truck's own: e.g. a hash of its id), the source.
	// False if the kind or its set for that source is missing (the game then keeps its old loops).
	bool Setup(const VoiceLibrary& Lib, const std::string& Kind, uint32_t Seed, EVoiceSource Source);
	void SetSource(EVoiceSource Source);   // the Settings switch, live: a short crossfade between the two
	void Set(const VoiceInput& In);        // this frame's model numbers
	void Render(float* Out, int N, int Rate);   // mono, adds nothing outside -1..1 by design (no limiter)

	// For tests and the log: the firing rate heard now (Hz) and what the voice thinks it is doing.
	double FiringHz() const;
	const char* Phase() const;   // "off", "crank", "catch", "run", "die"

private:
	struct Impl;
	std::unique_ptr<Impl> P;
};
} // namespace DeadIronSim
