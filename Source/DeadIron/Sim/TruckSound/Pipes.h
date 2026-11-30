// THE DIESEL'S PIPES (Docs/Sound.md "Her engine"): her engine's voice computed from its cylinders and its exhaust,
// sample by sample, as Dead Iron computes it (src/audio/pipesProcessor.js and truckAudio.ts exhaustVoice, at 64766a9;
// Dead Iron's default "blend": these over the recordings, which lie under them quieter). Plain C++17, no Unreal.
//
//   exhaust     each cylinder's blow-down a pressure pulse sized by the fuel burnt, through two pipes (manifold and
//               stack: delay lines closed at the engine, open at the tip, so each rings as an organ pipe does) and a
//               silencer whose cut-off opens with load. Cylinders differ a little and every cycle varies, more at idle.
//               With no fuel burning only compression chuffs through.
//   combustion  diesel knock ringing the block (fixed notes) once per firing, and the injectors' tick.
//   intake      a low resonance and rushing air.  turbo: a whistle whose pitch follows boost (a kind with one).
//   fan         blade-pass tone and roar, with speed squared.
// Driven by four numbers set each frame from the engine model: revs, load (the governor's fuel), boost, fire (how
// much of her is firing). The starter is NOT here: Dead Iron keeps the recorded one (Fix/DIEngineAudio).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace DeadIronSim
{
// Her exhaust as the pipes take it (Dead Iron exhaustVoice: her drawn pipe against the Ranger's).
struct FExhaustVoice
{
	double Pipe = 1.87, Manifold = 0.58;   // the stack's and the manifold's length as they ring, m
	double Reflect = 0.62, Damp = 0.42;    // how strongly and how dully they reflect
	double Muffle = 1, Chuff = 1;          // her silencer's cut-off against the Ranger's; the stack's chuff
	double BankLag = 0;                    // a vee's second bank's pulses late by (s)
	double Clatter = 1;                    // how hard combustion rings her block
};
FExhaustVoice ExhaustVoice(const std::string& Kind);
// How big her engine sounds (config.audio.engine.pipes.size): everything tuned lower for a bigger one.
double PipesSize(const std::string& Kind);

class FPipesVoice
{
public:
	FPipesVoice(double InRate, int Cylinders, double MaxRpm, double Size, const FExhaustVoice& X, uint32_t Seed = 22222u);
	// From the engine model, each frame: revs, the fuel (0..1, running), boost (0..1, the turbo's), how much is firing (0..1).
	void Set(double Rpm, double Load, double Boost, double Fire);
	// N mono samples written to Out (about -0.72..0.72).
	void Render(float* Out, int N);

private:
	struct FPipe
	{
		std::vector<float> Buf;
		int N = 8, I = 0;
		double G = 0, Damp = 0, Lp = 0;
	};
	struct FBand
	{
		double B0 = 0, A1 = 0, A2 = 0, G = 1, X1 = 0, X2 = 0, Y1 = 0, Y2 = 0;
	};
	FBand Bp(double F, double Q, double G) const;
	static double Run(FBand& R, double X);
	double Noise();
	static double PipeRun(FPipe& P, double X);
	void Block(float* Out, int N);

	double Rate;
	int Cyl;
	double MaxRpm;
	std::vector<int> Order, Lag;
	std::vector<double> CylGain;
	FPipe Stack, Manifold;
	double Muffle, Chuff, Clatter;
	std::vector<float> Pending;
	int Pi = 0;
	std::vector<FBand> BlockModes;
	FBand IntakeRes, IntakeAir, FanBand, TurboAir;
	double M[9] = {};   // the silencer (x1 x2 y1 y2 b0 b1 b2 a1 a2)
	double RpmNow = 0, LoadNow = 0, BoostNow = 0, FireNow = 0;
	double RpmT = 0, LoadT = 0, BoostT = 0, FireT = 0;
	double CycleAt = 0;
	int Next = 0;
	double E1 = 0, E2 = 0, Knock = 0, Tick = 0, Dc = 0, NLp = 0, NLp2 = 0, Rough = 0, TurboPh = 0, FanPh = 0;
	uint32_t Seed;
	int Silent = 0;
};
} // namespace DeadIronSim
