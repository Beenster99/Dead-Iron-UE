// THE LISTENING ROD, HEARD (the person, 16 Dec 2026: "when used it does need to make the sound so that we can hear the
// difference. This is how we will learn what we are hearing"). A mechanic's rod held on a running engine carries that
// spot's noise to the ear and shuts the rest out. So while this machine's player holds the rod on one of her parts:
//   - her own engine (every recorded voice and layer) goes quieter and dull, as heard down a steel rod;
//   - the faults that live at that spot come up loud and clear (a knock low on the block, a tap at the rocker
//     cover, the pump's whine, a puff at the exhaust, the clutch's and the air line's noises);
//   - the faults that live elsewhere fade back.
// A healthy spot gives only her muffled engine: the plain sound to learn the faults against. Nothing is added that
// she hasn't got (the focus multiplies how present a fault is, so a fault she hasn't stays silent).
// Only the listener's own machine hears it so (TruckSound/DITruckSound NoteListening). Plain C++17, no Unreal.
#pragma once

#include "TruckSound/FaultLayers.h"

#include <string>

namespace DeadIronSim
{
enum class EListen
{
	None,
	Bottom,    // low on the block, the sump: the bearings
	Top,       // the head, the rocker cover: the valves, the gasket, the injectors
	Pump,      // the water pump: its bearing, the belt beside it
	Exhaust,   // the manifold, the pipe: each cylinder's beat
	Clutch,    // the bell housing, the gearbox: the release bearing, the gears
	Air,       // the air line, tank and compressor (air-braked trucks)
};

// Where the rod is, from the fault-finding board's place for it (Diagnosis/Recorder.h PartTest with the rod in hand):
// "listen-bottom", "listen-top", "listen-pump", "exhaust" (or "listen-exhaust"), "check:clutch-listen", "check:air-listen". None otherwise.
EListen ListenAt(const std::string& Place);
const char* ListenName(EListen L);

// How it all sounds to the listener with the rod at L.
struct FListenMix
{
	double Engine = 1.0;      // her own engine's level (every recorded voice and loop: Fix/DIEngineAudio)
	double Tone = 0.0;        // a low-pass on her own engine, Hz (0: none)
	double Layers = 1.0;      // her computed and recorded layers (TruckSound/Layers: the bay, the running gear) ...
	double LayersTone = 0.0;  // ... and their low-pass (0: none). Left open at the clutch and the air line, whose noises are there.
	FFaultFocus Faults;       // the engine faults' layers
	double Release = 1.0, GearWhine = 1.0;   // the running gear's (Sim/Vehicle/RunningGear.h, through FLayerFeed)
	double AirLeak = 1.0, AirPump = 1.0;
};
FListenMix ListenMix(EListen L);

// Easing from one mix to the next (a rod put on or taken off), by Dt seconds; the rate is a quarter second.
FListenMix ListenToward(const FListenMix& From, const FListenMix& To, double Dt);

// Her own engine heard down the rod: a level and a two-pole low-pass over computed samples (the recorded voices take
// the same Tone on their own filters). Tone 0: passes as it is.
class FRodMuffle
{
public:
	explicit FRodMuffle(double InRate = 48000.0) : Rate(InRate) {}
	void Set(double Gain, double Tone) { G = Gain, Hz = Tone; }
	void Run(float* Buf, int N);

private:
	double Rate, G = 1.0, Hz = 0.0;
	double Y1 = 0, Y2 = 0;
};
} // namespace DeadIronSim
