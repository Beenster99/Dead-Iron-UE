// THE GROUND UNDER HER AND THE REST OF THE TRUCK (Docs/Sound.md "Her tyres, springs and body"), computed sample by
// sample from what physically makes each noise, as Dead Iron computes them (src/audio/chassisModel.ts, chassisSound.ts
// and groundProcessor.js, config.audio.chassis, at 64766a9). Plain C++17, no Unreal.
//
//   FChassisTracker  pure: reads her wheels, springs and driveline each frame and says what happened (the blows: a
//                    spring up against its rubber, a wheel landing, a tyre meeting a stone, the driveline's slack taken
//                    up, a spring topping out) and how much of each continuous noise there is now (the feel).
//   FGroundVoice     turns those into sound: gravel as crunches of DRY clicks (never a hiss), earth and grass, the
//                    tread's lugs on the tyre's carcass, the road's rumble up her frame, tyres sliding, the mud's suck,
//                    blows rung into her body, steel and tin, loose things rattling, her belly scraping, the air past
//                    her; and her joints as stick-slip FRICTION (leaves, shackles, the body's and cab's mounts) that
//                    PLAY real recordings of squeaking metal and groaning steel, with the recorded bang, rattle and
//                    load over a hard hit (Data/Sounds/DeadIron/Chassis, given as FChassisPieces).
// Two outputs: what goes through the AIR (shut out by a cab) and what comes through her STRUCTURE (felt in the cab).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace DeadIronSim
{
// ---------------------------------------------------------------- what happened (chassisModel.ts)

enum class EBlow : uint8_t { Bump, Landing, Knock, Topout, Lash, Settle };
struct FBlow
{
	EBlow Kind = EBlow::Bump;
	double Mag = 0;   // 0..1.5 (1 a hard one)
	int Wheel = -1;
};

struct FChassisWheel
{
	double Length = 0, Load = 0, Slip = 0, Soft = 0;
	bool bContact = true;
	// Its hub's speed down toward the ground, m/s (up is below 0); read only with FChassisIn::bHubSpeed.
	double Drop = 0;
};
// Her, this frame, as the machine that draws her sees her.
struct FChassisIn
{
	std::vector<FChassisWheel> Wheels;
	double MinLength = 0.2, MaxLength = 0.5;   // her springs' travel, m
	bool bTracked = false;
	double Speed = 0;      // along her, m/s
	double Side = 0;       // across her heading, m/s
	double Torque = 0;     // through her clutch, Nm (when known)
	bool bLocked = false;  // her clutch in
	int Touching = 0;      // her body's points on the ground
	int Surface = 0;       // 0 grass, 1 gravel, 2 tarmac, 3 a track's bare earth
	double Age = 0.5;      // her joints' age (Dead Iron jointAge), 0 new .. 1 a wreck
	double CargoKg = 0;    // on her load floor
	double Loose = 0;      // how much of her is on but not bolted down, 0..1
	double Moved = 0;      // m since the last frame (a teleport says nothing)
	// Her wheels' Drop is known: a wheel coming back to the ground lands as hard as its hub came down. Without
	// it, a wheel off the ground long enough is taken to have fallen that long. (A truck hung on her own legs
	// with her tyres just kissing the ground banged every time one touched again, 0.18.0.)
	bool bHubSpeed = false;
};

struct FFeel
{
	std::vector<FBlow> Blows;
	double Speed = 0, On = 0;
	double Grass = 0, Gravel = 0, Earth = 0, Tarmac = 0;
	double Slide = 0, Squelch = 0, Rough = 0, Rattle = 0, Scrape = 0, Wind = 0;
	double LeafF = 0, LeafR = 0, LoadF = 1, LoadR = 1, Twist = 0;
	double Wear = 0.5, Cargo = 0, Loose = 0;
};

class FChassisTracker
{
public:
	void Reset() { bReady = false; }
	FFeel Update(const FChassisIn& T, double Dt);

private:
	std::vector<double> Length, Air, Share, AirDrop;
	std::vector<bool> Contact;
	double LastTorque = 0, Clock = 0, RoughNow = 0, LeafFNow = 0, LeafRNow = 0, TwistNow = 0, LastTwist = 0, LoadFNow = 1, LoadRNow = 1;
	double LastAt[6] = {-9, -9, -9, -9, -9, -9};
	double G[4] = {1, 0, 0, 0};   // grass gravel earth tarmac, eased
	bool bReady = false;
};
// How twisted her frame is (m): the front axle's tilt less the rear's (Dead Iron articulation).
double Articulation(const std::vector<FChassisWheel>& W);

// ---------------------------------------------------------------- the recordings

// One set of recorded pieces, one after another in Data (mono, at Rate), each its first sample, length and strength 0..1.
struct FPieceSet
{
	std::vector<float> Data;
	std::vector<int> At, N;
	std::vector<float> E;
	double Rate = 44100;
	bool Empty() const { return N.empty(); }
};
enum class EPieces : uint8_t { Leaf, Shackle, Frame, Bang, Rattle, Load, Count };
struct FChassisPieces
{
	FPieceSet Sets[int(EPieces::Count)];
	// Dead Iron's choice (config.audio.chassis.samples.sets): each use's set in Data/Sounds/DeadIron/sounds.json (empty: none).
	static const char* SetFor(EPieces P);
};

// ---------------------------------------------------------------- the sound (groundProcessor.js)

// The soundscape's recordings of tyres on the ground (Data/Sounds/Ground, read loose by LoadRecordedGround in
// Pieces.cpp): rolling over gravel, a dry earth track and rough grass, and churning mud. Where they are read they
// play in place of the computed crunches, clods, blades and the mud's suck, their level and speed still the sim's;
// the stones' knocks, the lugs, the rumble, her joints and the blows stay as they are.
// (10 Dec 2026, the person: every sound from ElevenLabs) the rest of what was computed is recorded too: the tread's
// lugs and a hard road's hiss (Lugs), the rumble up her frame (Rumble), tyres sliding (Howl), the air past her (Air),
// her belly scraping (Scrape), loops; stones knocking under her (Stones), blows into her body (Thud) and her steel and
// tin ringing (Clank), takes played whole. Any that isn't read is computed as before.
struct FRecordedGround
{
	std::vector<float> Gravel, Earth, Grass, Mud;
	std::vector<float> Lugs, Rumble, Howl, Air, Scrape;
	std::vector<std::vector<float>> Stones, Thud, Clank;
	double Rate = 48000.0;
	bool Any() const { return !Gravel.empty() || !Earth.empty() || !Grass.empty() || !Mud.empty(); }
};
bool LoadRecordedGround(const std::string& Dir, FRecordedGround& Out, std::string* Why = nullptr);

class FGroundVoice
{
public:
	// Size: her notes against the Ranger's (a heavier truck's lower); CreakSize: her joints' (cube root of her mass against
	// the Ranger's, 0.6..2); Pieces may be null (then her joints and hits are silent) and must outlive this.
	FGroundVoice(double InRate, double Size, double CreakSize, const FChassisPieces* Pieces, uint32_t Seed);
	// (It keeps pointers into itself: never copied.)
	FGroundVoice(const FGroundVoice&) = delete;
	FGroundVoice& operator=(const FGroundVoice&) = delete;
	// Each frame: the feel (its blows are struck now).
	void Set(const FFeel& F);
	void Strike(EBlow Kind, double Mag);
	// N samples of each output, WRITTEN (Structure may be null).
	void Render(float* AirOut, float* StructureOut, int N);
	// For the tests: how many times the joints have let go, and the voices playing.
	int Slips() const;
	int Voices() const;
	// The recordings to play in place of the computed surfaces (null: computed). Kept, not copied.
	void SetRecorded(const FRecordedGround* R) { Rec = R; }

private:
	struct FMode
	{
		double C = 0, R2 = 0, K = 0, Y1 = 0, Y2 = 0, Take = 1;
	};
	struct FBandS
	{
		double Y1 = 0, Y2 = 0, C = 0, R2 = 0, B = 0;
	};
	struct FGrain : FBandS
	{
		double Lo = 0, Ratio = 1, D = 0, E = 0;
	};
	struct FDry
	{
		double E = 0, D = 0, Lp = 0, Lk = 0.5, Hs = 0, Hk = 0;
	};
	struct FBurst
	{
		FDry* V = nullptr;
		int N = 0;
		double Next = 0, Gap = 0, Grow = 1, Amp = 0, Fall = 0.9, Tau0 = 0, Tau1 = 0, Bright0 = 0, Bright1 = 0;
	};
	struct FPulse
	{
		int Nn = 0, NN = 0;
		double Amp = 0, Body = 0, Steel = 0, Tin = 0;
	};
	struct FLater
	{
		int At = 0;
		double Mag = 0;
	};
	struct FCreak
	{
		int Left = 0;
		double Gap = 0, Drift = 1, Next = 0, Amp = 0;
	};
	struct FVoice;
	struct FJoint
	{
		int Param = 0, Load = -1;   // which feel drags it (0 leafF 1 leafR 2 twist), which presses it (0 loadF 1 loadR, -1 none)
		bool bFrame = false;
		double Gain = 1, W0 = 0, W2 = 0, Damp = 0, Zeta2 = 0, Xs = 0, Vs = 0, Play = 0, Z = 0;
		double K1 = 0, K2 = 0, P1 = 0, P2 = 0;
		double X = 0, Y = 0;
		bool bStuck = true;
		double Heal = 1, HealTo = 1, Pos = 0, V = 0, VT = 0, R = 0.9, RT = 0.9, Hold = 0, HoldT = 0, W2T = 0, Rough = 0, Live = 0, Amp = 0;
		int SlipCount = 0;
		EPieces Set = EPieces::Leaf;
		double Count = 0, RateNow = 0, Level = 0, Rest = 0;
		FVoice* Voice = nullptr;
	};
	struct FVoice
	{
		bool bOn = false;
		const FPieceSet* D = nullptr;
		double Pos = 0, End = 0, Step = 1, Gain = 0, G = 0, Fade = 0, FadeK = 1, Air = 1, Str = 0.5;
		int Wait = 0;
		FJoint* Joint = nullptr;
	};
	struct FCreakSpec
	{
		double Hz, Slip, Play, Damp, Stribeck, Gain;
	};

	double Rnd();
	FMode Mode(double Hz, double T60, double Share) const;
	void Band(FBandS& F, double Hz, double Wide) const;
	void TuneGrain(FGrain& V);
	FJoint Joint(const FCreakSpec& C, double Cs, int Param, int Load, bool bFrame);
	void Hit(double Mag);
	FVoice* Sound(EPieces Set, double E, double Gain, double Wait, double Len, double Air, double Str, FJoint* Joint);
	void LooseBlock(int N);
	void VoiceSample();
	bool CreakBlock();
	bool NearEnd(const FVoice* V) const;
	void CreakSample();
	void Crunch(FDry& V, double Amp, double N0, double N1, double Gap0, double Gap1, double Tau0, double Tau1, double Bright0, double Bright1);
	void RunBursts();
	void Click(FDry& V, double Amp, double Ms, double Hz) const;
	static double DrySample(FDry& V, double N);
	double GrainSample(FGrain& V, double P, double Amp);
	void Kick(std::vector<FMode>& Set, double Amp);
	void Block(float* AirOut, float* StrOut, int N);

	double Rate, SizeNow, CreakSize;
	const FChassisPieces* Pieces;
	uint32_t Seed;
	double Lug = 0.09;
	FGrain Ping;
	FDry GravelV, GritV, KnockV, EarthV, GrassV, RaspV;
	std::vector<FBurst> Bursts;
	struct
	{
		double E = 0, A = 0, Rise = 0, D = 1, Fc = 0, Fd = 1, Lo = 0, B = 0;
	} Suck;
	double Churn = 0;
	FMode Carcass[2];
	double LugA = 0, LugB = 0.37;
	FBandS Sizzle, Howl, Scrub;
	double HowlHz = 820, HowlTo = 820;
	int HowlN = 0;
	double R1 = 0, R2v = 0, W1 = 0, W2v = 0;
	std::vector<FMode> Body, Steel, Tin, Spring;
	std::vector<FPulse> Pulses;
	std::vector<FLater> Later;
	double Live = 0;
	std::vector<FCreak> Creaks;
	std::vector<FJoint> Joints;
	std::vector<FVoice> Voices_;
	int LastPiece[int(EPieces::Count)] = {-1, -1, -1, -1, -1, -1};
	double RelK = 0, CLive = 0, VAir = 0, VStr = 0, LooseWait = 0;
	// The feel now (eased a block at a time) and as last set.
	FFeel S, Want;
	const FRecordedGround* Rec = nullptr;
	double GPos[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
	// The recorded takes sounding: which, where, how loud into the air and through her frame.
	struct FTakeV
	{
		const std::vector<float>* S = nullptr;
		double Pos = 0, Air = 0, Str = 0;
	};
	std::vector<FTakeV> TakesV;
	int LastTake[3] = {-1, -1, -1};
	// Starts one of Set's takes (Which: 0 stones, 1 thud, 2 clank); false if there are none.
	bool Take(const std::vector<std::vector<float>>& Set, int Which, double Air, double Str);
	double RecLoop(const std::vector<float>& S, int Which, double Speed);
};
} // namespace DeadIronSim
