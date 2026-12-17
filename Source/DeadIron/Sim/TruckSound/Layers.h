// THE SMALLER NOISES OF A TRUCK (Docs/Sound.md "Her engine bay"), each answering to the model, computed as Dead Iron
// computes them (src/audio/truckAudio.ts update / play / toolSound and brakeSqueal.ts, config.audio.layers, at
// 64766a9). Plain C++17, no Unreal; Fix/DITruckSound plays them, mixed with her pipes, from her engine's place.
//
//   whine     the axles and transfer box singing with road speed, louder with the torque through them
//   fan       a roar that rises with the revs and comes in as she gets hot
//   rattle    tin and glass buzzing with each firing stroke at a slow, lumpy idle
//   squeal    old drum brakes singing as a shoe rubs a slowly turning drum (two notes a little apart)
//   horn      an electric horn's buzz through its trumpet, flatter and weaker on flat batteries
//   fuel      the glass bowl's drain trickling, cracked injectors spurting with each cylinder, old oil running out
//   pour      a can glugging into a filler
//   ticks     the iron ticking as it cools, stopped and hot
// and one-off shots: the solenoid's click and clunk, a lever, a stall, the winch slipping, a knock on her body, and
// the hand tools' own computed sounds (a rusted thread's squeal, a bolt's tink, the oil can's squirt, the pump's
// wheeze, a probe's touch, a tool taken out or put away, the primer and what the bleed screw spits).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace DeadIronSim
{
// What her brakes are doing (Dead Iron brakeSqueal): how loud 0..1, how hard the loudest is on 0..1, its wheel's spin.
struct FSqueal
{
	double Level = 0, Effort = 0, Spin = 0;
};
// One wheel for the squeal: how hard its shoes are on (0..1: the pedal, the handbrake on the rear, a brake rusted on)
// and its spin (rad/s). Radius: her wheels', m.
struct FSquealWheel
{
	double On = 0, Omega = 0;
};
FSqueal BrakeSqueal(const std::vector<FSquealWheel>& Wheels, double Radius);

// How much of the horn there is: 0 off .. 1 sounding at full volts (Dead Iron hornShare).
double HornShare(bool bHorn, bool bMaster, double Volts, double FullVolts);
// (V4) Air horns: blown by the compressor's air, full while her engine runs, nothing when it doesn't
// (her batteries don't come into it).
double AirHornShare(bool bHorn, bool bMaster, bool bRunning);

// What the model says each frame (on every machine, from what it draws of her).
struct FLayerFeed
{
	double Rpm = 0, Fuel = 0, Rough = 0, Torque = 0;   // revs, the rack 0..1, how rough she runs, Nm through the driveline
	bool bRunning = false;
	int Cylinders = 6;
	double Speed = 0;              // m/s along her
	double ShaftPerMetre = 0;      // her propeller shaft's turns a metre (axle ratio / the wheel's circumference)
	double WhineLevel = 1;         // her gear whine against the usual (engines.json kinds' whine_db: louder on the military trucks)
	double Temp = 20;              // her coolant, deg C
	FSqueal Squeal;
	double Horn = 0;               // HornShare
	double HornLevel = 1, HornPitch = 1;   // (V4) her horn's loudness and note against her own (air horns: louder, lower)
	bool bBowl = false;            // the fuel bowl's drain open and running
	bool bCracked = false;         // her injectors cracked open while she turns
	bool bOilRun = false;          // her sump plug or filter off with oil in her
	double OilLevel = 0;
	bool bPouring = false;
	// (Docs/RunningGear.md) Her running gear's faults, each 0 (a sound truck: they add nothing at all) .. 1:
	// a worn wheel bearing's rumble, a dry gearbox's whine, a dry axle's whine, a worn release bearing's
	// squeal, worn shoes grinding on their drums. Extra layers over the rest; nothing else changes.
	double FaultRumble = 0, FaultGearWhine = 0, FaultAxleWhine = 0, FaultRelease = 0, FaultGrind = 0;
	// (V3 M8, Docs/V3.md) The Surveyor III's air brakes (zero on every other truck: they add nothing): a leaking line's
	// hiss 0..1 (RunningGear::AirHiss), the compressor's pumping 0..1 (AirPump: full while it fills the tank, a
	// little while the governor has it unloaded) at her revs, and the cab's low-air buzzer.
	double AirLeak = 0, AirPump = 0;
	// How much louder the air line's hiss and the compressor are to a listening rod held on them (Listen.h): 1 in the air.
	double AirLeakNear = 1, AirPumpNear = 1;
	// (V3 M8) A bent propeller shaft's thrum, 0..1 (RunningGear::ShaftShake), once a turn of the shaft.
	double FaultShaft = 0;
	bool bAirBuzzer = false;
};

// The soundscape's recordings of her continuous layers (the person, 7 Dec 2026: recorded sound first, computed only
// for shaping): Data/Sounds/Truck/*.wav, read loose. Where one is read, its layer plays the recording, looped, its
// speed following what the computed note would have been and its level the computed level; where it isn't, the
// computed layer plays as before. Since 10 Dec 2026 (the person: every sound from ElevenLabs) her engine bay's own
// layers are recorded too (the fan, the idle rattle, cracked injectors), and her one-offs (the solenoid's click and
// clunk, a stall, the cooling ticks) are takes played whole, a different one each time.
struct FRecordedLayers
{
	std::vector<float> GearWhine, BrakeSqueal, Horn, Rumble, GearWhineFault, AxleWhine, Release, Grind, OilRun, Trickle, Pour;
	std::vector<float> Fan, Rattle, Spurt;
	std::vector<std::vector<float>> Click, Clunk, Stall, Tick;
	// (V3 M8) The air brakes' (Data/Sounds/V3, beside Truck): the leak, the compressor, the buzzer; the governor's
	// blow-off and the brake valve's release puff.
	std::vector<float> AirLeak, AirPump, AirBuzzer;
	std::vector<float> ShaftThrum;   // (V3 M8, Data/Sounds/Truck) a bent shaft's drone
	std::vector<std::vector<float>> AirBlow, AirRelease;
	double Rate = 48000.0;
	bool Any() const;
};
// Reads what is there (false and which are missing if not all).
bool LoadRecordedLayers(const std::string& Dir, FRecordedLayers& Out, std::string* Why = nullptr);

enum class EShot : uint8_t
{
	Click, Clunk, Lever, Stall, WinchSlip, Crunch, Hook, Crack, Dig, Tick,
	Ratchet, Clink, Squeal, Tink, Squirt, Wheeze, Probe, Scrub, Spray, Prime, Take, SpitAir, SpitFroth, SpitFuel,
	PumpWhoosh,   // a stroke of the foot pump: the puff of air down its hose (16 Dec 2026: a whoosh, not the squeak)
	TyreHiss,     // a tyre's air escaping past its valve as it is let down; Mag: how hard (from its pressure)
	AirBlow,      // (V3 M8) the air governor cutting out: the dryer's sharp purge under her
	AirRelease,   // (V3 M8) the brake valve exhausting as the pedal comes up; Mag: how hard it was on
};

class FTruckLayers
{
public:
	explicit FTruckLayers(double InRate = 48000.0, uint32_t Seed = 4242u);
	// Each frame, Dt s after the last (the cooling ticks are timed here).
	void Set(const FLayerFeed& F, double Dt);
	// A one-off sound now. Mag: how hard (the tools': 1 usual; Crunch 0..3).
	void Shot(EShot Kind, double Mag = 1.0);
	// N mono samples ADDED to Out.
	void Render(float* Out, int N);
	// The recordings to play in place of the computed layers (null: all computed). Kept, not copied.
	void SetRecorded(const FRecordedLayers* R) { Rec = R; }
	// For the tests: shots under way, and the horn's level now.
	int ShotsSounding() const;
	double HornNow() const { return HornG; }

private:
	struct FBiquad
	{
		double B0 = 1, B1 = 0, B2 = 0, A1 = 0, A2 = 0, X1 = 0, X2 = 0, Y1 = 0, Y2 = 0;
		double Run(double X);
	};
	enum class EFilter : uint8_t { Low, High, Band };
	static void Tune(FBiquad& F, EFilter Kind, double Hz, double Q, double Rate);
	enum class EWave : uint8_t { Sine, Saw, Square, Triangle };
	double Wave(double& Phase, double Hz, EWave W) const;
	double White();
	double Rnd();

	// A one-off: a thump (noise through a lowpass, dying exponentially), a tone (a dying note, gliding), a hiss (noise
	// through a band sweeping, swelling and dying), a pop (a short band of noise after a wait).
	enum class EKind : uint8_t { Thump, Tone, Hiss, Pop };
	struct FOne
	{
		bool bOn = false;
		EKind Kind = EKind::Thump;
		EWave Wave = EWave::Sine;
		double T = 0, Dur = 0, Gain = 0, Hz = 0, To = 0, Q = 1, Wait = 0, Phase = 0;
		FBiquad F;
	};
	void Thump(double Hz, double Gain, double Dur);
	void Tone(double Hz, double Gain, double Dur, EWave W = EWave::Sine, double To = 0);
	void Hiss(double From, double To, double Gain, double Dur, double Q = 2);
	void Pop(double Hz, double Gain, double Wait);
	FOne* Free();
	double One(FOne& O);

	double Rate;
	uint32_t Seed;
	std::vector<FOne> Ones;
	FLayerFeed Feed;
	double Clock = 0, TickIn = 0;
	// The continuous layers: their oscillators' phases, filters and levels now (eased toward the feed's).
	double WhinePh = 0, WhineHz = 30, WhineG = 0;
	FBiquad WhineLp, FanBp, RattleHp, SquealBp, HornRing, HornBody, PourLp, TrickleBp, SpurtBp, OilBp;
	double FanHz = 400, FanG = 0, RattleG = 0, FirePh = 0;
	double SqPh[2] = {0, 0}, SqHz = 1850, SqG = 0, SquealTurn = 0;
	double HornPh = 0, HornHz = 410, HornG = 0;
	double PourG = 0, TrickleG = 0, TrickleWant = 0, SpurtG = 0, OilG = 0;
	// The running gear's fault layers.
	FBiquad RumbleLp, GrindBp, ReleaseBp;
	double RumbleG = 0, GearWhPh = 0, GearWhG = 0, AxleWhPh = 0, AxleWhG = 0, ReleasePh = 0, ReleaseG = 0, GrindG = 0;
	// The air brakes' loops (V3 M8).
	FBiquad AirLeakBp;
	double AirLeakG = 0, AirPumpG = 0, AirBuzzG = 0;
	double ShaftPh = 0, ShaftG = 0;
	FBiquad ShaftLp;
	// The recordings, and where each is in its loop.
	const FRecordedLayers* Rec = nullptr;
	double RecPos[18] = {};
	// The recorded one-offs sounding: which take, where in it, how loud.
	struct FTake
	{
		const std::vector<float>* S = nullptr;
		double Pos = 0, Gain = 0;
	};
	std::vector<FTake> Takes;
	// Starts one of Set's takes (never the same twice running); false if there are none (the computed one plays).
	bool PlayTake(const std::vector<std::vector<float>>& Set, double Gain);
	int LastTake = -1;
	// The next sample of a recorded loop, Speed times as fast as recorded (0 if it isn't there).
	double Loop(const std::vector<float>& S, int Which, double Speed);
};
} // namespace DeadIronSim
