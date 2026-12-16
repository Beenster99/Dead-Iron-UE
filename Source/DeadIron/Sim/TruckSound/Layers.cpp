#include "TruckSound/Layers.h"
#include "TruckSound/Pieces.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace DeadIronSim
{
namespace
{
const double Pi = 3.141592653589793;

double Clamp01(double V) { return std::min(1.0, std::max(0.0, V)); }
double Smooth(double X)
{
	const double U = Clamp01(X);
	return U * U * (3 - 2 * U);
}
// Web Audio's exponentialRampToValueAtTime between (0, From) and (Dur, To), at T.
double Ramp(double From, double To, double T, double Dur)
{
	if (Dur <= 0) return To;
	return From * std::pow(To / From, std::min(1.0, std::max(0.0, T / Dur)));
}
// An eased value's step toward a target over one sample (Web Audio's setTargetAtTime, time constant Tau s).
double Ease(double Tau, double Rate) { return Tau <= 0 ? 1.0 : 1.0 - std::exp(-1.0 / (Tau * Rate)); }

// config.audio.layers (Dead Iron), config.horn, config.audio.engine.click.
namespace L
{
const double WhineGain = 0.035, WhineTeeth = 13;
const double FanGain = 0.16, FanFrom = 90, FanFull = 108;
const double Rattle = 0.05, Pour = 0.12;
const double TickGain = 0.12, TickFrom = 75;
const double SquealGain = 0.045, SquealFrom = 0.12, SquealWorst = 1.4, SquealGone = 7, SquealPitch = 1850, SquealSharpen = 0.12, SquealWaver = 0.025;
const double Tools = 0.5;
const double Trickle = 0.09, Spurt = 0.12, Oil = 0.11;
const double HornDead = 0.55, HornHz = 410, HornFlat = 330, HornRing = 2400, HornLevel = 0.16;
const double Click = 0.6;
} // namespace L
// The recordings' notes against the computed ones', and their levels: each recording (levelled to -14 dBFS rms,
// Tools/sound/soundscape) times its level here sounds as loud as the computed layer did (SimTest truck_sound_test,
// "recorded layers").
namespace RecL
{
const double WhineRef = 250, SquealRef = L::SquealPitch, HornRef = L::HornHz, GearWhRef = 575, AxleWhRef = 210;
const double Whine = 7.1, Squeal = 2.12, Horn = 2.53, Rumble = 0.31, GearWh = 4.23, AxleWh = 2.89, Release = 2.5, Grind = 2.5, Oil = 1.35, Trickle = 1.33, Pour = 1.03;
// (10 Dec 2026) Her engine bay's (loops at -20 dBFS rms) and her one-offs (takes at -20 dBFS over their loudest 50 ms):
// the fan's note follows its computed band's centre against 670 Hz (its centre at 1,200 rpm).
const double FanRef = 670, Fan = 1.32, Rattle = 5.71, Spurt = 1.86, Click = 0.363, Clunk = 0.221, Stall = 0.24, Tick = 0.0612;
// (V3 M8) The air brakes': the blow-off's takes at -10 dBFS and the release puffs' at -16 over their loudest 50 ms, the
// loops at -20 rms. The leak and the compressor sit well under her engine (a hint to listen for, the workbook's F068/F069:
// the leak a steady hiss, the tired compressor only a long duty, no grinding); the buzzer in her cab is meant to be heard.
// The compressor's take pumps at 7.7 Hz; played at her revs over PumpRpm.
// A bent shaft's take drones at 35.7 Hz (the shaft's turns at about 65 km/h on the Surveyor).
const double ShaftRef = 35.7, Shaft = 5.95;
const double AirBlow = 0.15, AirRelease = 0.2, AirLeak = 0.12, AirPump = 0.12, AirBuzzer = 0.25, PumpRpm = 800;
}
double Speed(double Hz, double Ref) { return std::min(2.5, std::max(0.4, Hz / Ref)); }
} // namespace

FSqueal BrakeSqueal(const std::vector<FSquealWheel>& Wheels, double Radius)
{
	FSqueal Q;
	for (const FSquealWheel& W : Wheels)
	{
		const double On = Clamp01(W.On);
		if (On <= 0.02) continue;
		const double V = std::fabs(W.Omega) * Radius;
		const double Rise = Smooth((V - L::SquealFrom) / (L::SquealWorst - L::SquealFrom));
		const double Fall = 1 - Smooth((V - L::SquealWorst) / (L::SquealGone - L::SquealWorst));
		const double Lv = std::sqrt(On) * Rise * Fall;
		if (Lv > Q.Level)
		{
			Q.Level = Lv;
			Q.Effort = On;
			Q.Spin = W.Omega;
		}
	}
	return Q;
}

double HornShare(bool bHorn, bool bMaster, double Volts, double FullVolts)
{
	if (!bHorn || !bMaster || FullVolts <= 0) return 0;
	return Clamp01((Volts / FullVolts - L::HornDead) / (1 - L::HornDead));
}

double AirHornShare(bool bHorn, bool bMaster, bool bRunning)
{
	return bHorn && bMaster && bRunning ? 1.0 : 0.0;
}

double FTruckLayers::FBiquad::Run(double X)
{
	const double Y = B0 * X + B1 * X1 + B2 * X2 - A1 * Y1 - A2 * Y2;
	X2 = X1;
	X1 = X;
	Y2 = Y1;
	Y1 = std::fabs(Y) < 1e-15 ? 0 : Y;
	return Y;
}

void FTruckLayers::Tune(FBiquad& F, EFilter Kind, double Hz, double Q, double Rate)
{
	// Web Audio's BiquadFilterNode: a lowpass's and highpass's Q in dB, a bandpass's plain (its peak 0 dB).
	const double W = 2 * Pi * std::min(std::max(Hz, 10.0), Rate * 0.45) / Rate, C = std::cos(W), S = std::sin(W);
	const double Al = Kind == EFilter::Band ? S / (2 * std::max(Q, 1e-3)) : S / (2 * std::pow(10.0, Q / 20.0));
	const double A0 = 1 + Al;
	if (Kind == EFilter::Low)
	{
		F.B0 = (1 - C) / 2 / A0;
		F.B1 = (1 - C) / A0;
		F.B2 = F.B0;
	}
	else if (Kind == EFilter::High)
	{
		F.B0 = (1 + C) / 2 / A0;
		F.B1 = -(1 + C) / A0;
		F.B2 = F.B0;
	}
	else
	{
		F.B0 = Al / A0;
		F.B1 = 0;
		F.B2 = -Al / A0;
	}
	F.A1 = -2 * C / A0;
	F.A2 = (1 - Al) / A0;
}

double FTruckLayers::Rnd()
{
	uint32_t X = Seed;
	X ^= X << 13;
	X ^= X >> 17;
	X ^= X << 5;
	Seed = X;
	return double(X) / 4294967296.0;
}
double FTruckLayers::White() { return Rnd() * 2 - 1; }

double FTruckLayers::Wave(double& Phase, double Hz, EWave W) const
{
	const double Dt = std::min(0.45, std::max(0.0, Hz / Rate));
	Phase += Dt;
	if (Phase >= 1) Phase -= 1;
	// (The saw and square band-limited at their steps, polyBLEP, as Web Audio's oscillators are band-limited.)
	auto Blep = [Dt](double T) {
		if (Dt <= 0) return 0.0;
		if (T < Dt)
		{
			T /= Dt;
			return T + T - T * T - 1;
		}
		if (T > 1 - Dt)
		{
			T = (T - 1) / Dt;
			return T * T + T + T + 1;
		}
		return 0.0;
	};
	switch (W)
	{
	case EWave::Sine: return std::sin(2 * Pi * Phase);
	case EWave::Saw: return 2 * Phase - 1 - Blep(Phase);
	case EWave::Square:
	{
		double V = Phase < 0.5 ? 1 : -1;
		V += Blep(Phase);
		double P2 = Phase + 0.5;
		if (P2 >= 1) P2 -= 1;
		V -= Blep(P2);
		return V;
	}
	case EWave::Triangle: return Phase < 0.5 ? 4 * Phase - 1 : 3 - 4 * Phase;
	}
	return 0;
}

FTruckLayers::FTruckLayers(double InRate, uint32_t InSeed) : Rate(InRate), Seed(InSeed ? InSeed : 4242u)
{
	Ones.resize(32);
	Tune(WhineLp, EFilter::Low, 1400, 0.7, Rate);
	Tune(FanBp, EFilter::Band, 400, 0.8, Rate);
	Tune(RattleHp, EFilter::High, 2600, 0.7, Rate);
	Tune(SquealBp, EFilter::Band, L::SquealPitch * 1.5, 2.5, Rate);
	Tune(HornRing, EFilter::Band, L::HornRing, 1.6, Rate);
	Tune(HornBody, EFilter::Low, L::HornHz * 3, 1, Rate);
	Tune(PourLp, EFilter::Low, 700, 1.2, Rate);
	Tune(TrickleBp, EFilter::Band, 2300, 2.5, Rate);
	Tune(SpurtBp, EFilter::Band, 1500, 1.4, Rate);
	Tune(OilBp, EFilter::Band, 620, 1.6, Rate);
	Tune(AirLeakBp, EFilter::Band, 5200, 1.4, Rate);
	Tune(ShaftLp, EFilter::Low, 120, 0.7, Rate);
	Tune(RumbleLp, EFilter::Low, 140, 0.9, Rate);
	Tune(GrindBp, EFilter::Band, 1100, 1.2, Rate);
	Tune(ReleaseBp, EFilter::Band, 2900, 3.0, Rate);
	TickIn = 0.5;
}

void FTruckLayers::Set(const FLayerFeed& F, double Dt)
{
	Feed = F;
	if (!(Dt > 0) || Dt > 0.5) return;
	// Her brake's note wavers once a turn of the wheel.
	SquealTurn += F.Squeal.Spin * Dt;
	// The trickle's level is drawn again each frame (Dead Iron's), so it is never steady.
	TrickleWant = F.bBowl ? L::Trickle * (0.55 + 0.45 * Rnd()) : 0;
	// Stopped and hot, the iron ticks as it cools: the hotter, the faster.
	if (!F.bRunning && F.Temp > L::TickFrom)
	{
		TickIn -= Dt;
		if (TickIn <= 0)
		{
			TickIn = (0.25 + Rnd() * 1.2) / std::min(3.0, (F.Temp - L::TickFrom) / 20 + 0.3);
			Shot(EShot::Tick);
		}
	}
}

FTruckLayers::FOne* FTruckLayers::Free()
{
	for (FOne& O : Ones)
		if (!O.bOn) return &O;
	return nullptr;
}

void FTruckLayers::Thump(double Hz, double Gain, double Dur)
{
	FOne* O = Free();
	if (!O || Gain <= 0) return;
	*O = FOne();
	O->bOn = true;
	O->Kind = EKind::Thump;
	O->Hz = Hz;
	O->Gain = Gain;
	O->Dur = Dur;
	Tune(O->F, EFilter::Low, Hz, 1, Rate);
}

void FTruckLayers::Tone(double Hz, double Gain, double Dur, EWave W, double To)
{
	FOne* O = Free();
	if (!O || Gain <= 0) return;
	*O = FOne();
	O->bOn = true;
	O->Kind = EKind::Tone;
	O->Wave = W;
	O->Hz = Hz;
	O->To = To > 0 ? To : Hz;
	O->Gain = Gain;
	O->Dur = Dur;
}

void FTruckLayers::Hiss(double From, double To, double Gain, double Dur, double Q)
{
	FOne* O = Free();
	if (!O || Gain <= 0) return;
	*O = FOne();
	O->bOn = true;
	O->Kind = EKind::Hiss;
	O->Hz = From;
	O->To = To;
	O->Gain = Gain;
	O->Dur = Dur;
	O->Q = Q;
	Tune(O->F, EFilter::Band, From, Q, Rate);
}

void FTruckLayers::Pop(double Hz, double Gain, double Wait)
{
	FOne* O = Free();
	if (!O) return;
	*O = FOne();
	O->bOn = true;
	O->Kind = EKind::Pop;
	O->Hz = Hz;
	O->Gain = Gain;
	O->Wait = Wait;
	O->Dur = 0.035;
	Tune(O->F, EFilter::Band, Hz, 6, Rate);
}

bool FTruckLayers::PlayTake(const std::vector<std::vector<float>>& Set, double Gain)
{
	const int N = int(Set.size());
	if (N == 0 || Gain <= 0) return false;
	int I = int(Rnd() * N) % N;
	if (N > 1 && I == LastTake) I = (I + 1) % N;
	LastTake = I;
	for (FTake& T : Takes)
		if (!T.S)
		{
			T = {&Set[size_t(I)], 0.0, Gain};
			return true;
		}
	if (Takes.size() < 16) Takes.push_back({&Set[size_t(I)], 0.0, Gain});
	return true;
}

void FTruckLayers::Shot(EShot Kind, double Mag)
{
	const double G = L::Tools * Mag;
	const double B = L::Tools;
	// Her own one-offs, recorded (each take's pitch a little different through its speed, Render).
	if (Rec)
	{
		switch (Kind)
		{
		case EShot::Click: if (PlayTake(Rec->Click, RecL::Click)) return; break;
		case EShot::Clunk: if (PlayTake(Rec->Clunk, RecL::Clunk * std::max(0.3, Mag))) return; break;
		case EShot::Stall: if (PlayTake(Rec->Stall, RecL::Stall)) return; break;
		case EShot::Tick: if (PlayTake(Rec->Tick, RecL::Tick * (0.5 + Rnd() * 0.5))) return; break;
		case EShot::AirBlow: if (PlayTake(Rec->AirBlow, RecL::AirBlow * (0.85 + 0.15 * Rnd()))) return; break;
		case EShot::AirRelease: if (PlayTake(Rec->AirRelease, RecL::AirRelease * std::min(1.0, std::max(0.35, Mag)))) return; break;
		default: break;
		}
	}
	switch (Kind)
	{
	case EShot::Click:   // the starter's solenoid on flat batteries: a sharp click
		Thump(3800, L::Click, 0.035);
		Thump(700, L::Click * 0.7, 0.05);
		break;
	case EShot::Clunk:   // the solenoid pulling the pinion in: a dull, heavy clunk
		Thump(420, L::Click * 1.1, 0.07);
		Thump(1500, L::Click * 0.4, 0.03);
		break;
	case EShot::Lever: Thump(1400, 0.35, 0.06); break;
	case EShot::AirBlow: Hiss(2600, 1200, 0.3, 0.9, 1.2); break;   // (computed only without the recordings)
	case EShot::AirRelease: Hiss(3400, 2000, 0.18 * std::min(1.0, std::max(0.35, Mag)), 0.35, 1.5); break;
	case EShot::Stall: Thump(220, 0.9, 0.3); break;
	case EShot::WinchSlip: Thump(1800, 0.4, 0.12); break;
	case EShot::Crunch:   // sheet steel folding: a deep crump and the tearing rattle over it
	{
		const double M = std::min(3.0, Mag);
		Thump(170, std::min(1.2, 0.5 + 0.25 * M), 0.25 + 0.1 * M);
		Thump(1400, 0.25 + 0.12 * M, 0.1 + 0.05 * M);
		Thump(3200, 0.12 * M, 0.06);
		break;
	}
	case EShot::Hook: Thump(2600, 0.45 * Mag, 0.07); break;
	case EShot::Crack:
		Thump(2400, 0.9, 0.05);
		Thump(260, 0.6, 0.22);
		break;
	case EShot::Dig: Thump(520, 0.3, 0.14); break;
	case EShot::Tick: Thump(5200, L::TickGain * (0.5 + Rnd() * 0.5), 0.012); break;
	case EShot::Ratchet:
		Thump(4600, 0.32 * Mag, 0.016);
		Thump(1600, 0.16 * Mag, 0.03);
		break;
	case EShot::Clink:   // the spanner's jaws seating on the flats: a knock and the ring of the steel
		Thump(5200, 0.5 * G, 0.02);
		Tone(2950, 0.12 * G, 0.12);
		Tone(4400, 0.06 * G, 0.07);
		break;
	case EShot::Squeal:   // a rusted thread giving: a harsh wavering screech
		Tone(1050 + Rnd() * 300, 0.07 * G, 0.32, EWave::Saw, 820 + Rnd() * 200);
		Hiss(2600, 1800, 0.12 * G, 0.3, 6);
		break;
	case EShot::Tink:   // the bolt coming free and dropping: a light ring
		Tone(3500, 0.14 * G, 0.18);
		Tone(5200, 0.05 * G, 0.1);
		break;
	case EShot::Squirt:   // the oil can's pump: a short wet spit
		Hiss(3200, 1900, 0.35 * G, 0.11, 1.5);
		Thump(700, 0.15 * G, 0.04);
		break;
	case EShot::PumpWhoosh:   // a stroke of the foot pump: a soft breathy rush of air, no squeak
		Hiss(900, 1400, 0.4 * G, 0.45, 1.6);
		break;
	case EShot::TyreHiss:   // a tyre's air hissing out past its valve: brighter and louder the more pressure is in it
		Hiss(1800 + 2600 * std::min(Mag, 1.2), 2200, 0.25 * G, 0.4, 1.4);
		break;
	case EShot::Wheeze:   // the jack's valve letting down
		Hiss(700, 2100, 0.45 * G, 0.3, 1.2);
		Thump(240, 0.25 * G, 0.08);
		break;
	case EShot::Probe:   // a probe's point on a terminal, or the chuck snapped on a valve
		Thump(6200, 0.4 * G, 0.012);
		Thump(1800, 0.2 * G, 0.03);
		break;
	case EShot::Scrub:
		Hiss(5200 + Rnd() * 1500, 3800, 0.22 * G, 0.16, 0.9);
		Thump(1600, 0.06 * G, 0.02);
		break;
	case EShot::Spray: Hiss(4200, 3600, 0.18 * G, 0.22, 0.7); break;
	case EShot::Prime:   // a stroke of the priming lever: the diaphragm's thunk, and the pump drawing in
		Thump(160, 0.5 * G, 0.07);
		Thump(900, 0.12 * G, 0.03);
		Hiss(500, 300, 0.08 * G, 0.18, 1.5);
		break;
	case EShot::Take:   // a tool out of the pack or put away: a soft knock of steel in canvas
		Thump(900, 0.3 * G, 0.07);
		Tone(1900, 0.03 * G, 0.06);
		break;
	case EShot::SpitAir: Hiss(1800, 900, 0.12 * B, 0.12, 1); break;
	case EShot::SpitFroth:
	{
		const double Flow = std::min(0.79, std::max(0.05, Mag * 0.5));
		const int K = 3 + int(std::lround(4 * Flow));
		for (int k = 0; k < K; k++) Pop(1400 + Rnd() * 1800, 0.3 * B, k * (0.03 + Rnd() * 0.04));
		break;
	}
	case EShot::SpitFuel: Hiss(2600, 1700, 0.28 * B, 0.3, 1.2); break;
	}
}

int FTruckLayers::ShotsSounding() const
{
	int N = 0;
	for (const FOne& O : Ones) N += O.bOn ? 1 : 0;
	for (const FTake& T : Takes) N += T.S ? 1 : 0;
	return N;
}

double FTruckLayers::One(FOne& O)
{
	const double Dt = 1.0 / Rate;
	double Y = 0;
	switch (O.Kind)
	{
	case EKind::Thump:
		Y = O.F.Run(White()) * Ramp(O.Gain, 0.001, O.T, O.Dur);
		if (O.T >= O.Dur) O.bOn = false;
		break;
	case EKind::Tone:
	{
		const double Hz = O.To != O.Hz ? Ramp(O.Hz, O.To, O.T, O.Dur) : O.Hz;
		const double G = O.T < 0.004 ? Ramp(0.0001, O.Gain, O.T, 0.004) : Ramp(O.Gain, 0.0001, O.T - 0.004, O.Dur - 0.004);
		Y = Wave(O.Phase, Hz, O.Wave) * G;
		if (O.T >= O.Dur + 0.02) O.bOn = false;
		break;
	}
	case EKind::Hiss:
	{
		const int Step = int(O.T * Rate);
		if ((Step & 31) == 0) Tune(O.F, EFilter::Band, Ramp(O.Hz, O.To, O.T, O.Dur), O.Q, Rate);
		const double Up = O.Dur * 0.35;
		const double G = O.T < Up ? Ramp(0.0001, O.Gain, O.T, Up) : Ramp(O.Gain, 0.0001, O.T - Up, O.Dur - Up);
		Y = O.F.Run(White()) * G;
		if (O.T >= O.Dur) O.bOn = false;
		break;
	}
	case EKind::Pop:
	{
		const double T = O.T - O.Wait;
		const double G = T < 0 ? 0.0001 : (T < 0.004 ? Ramp(0.0001, O.Gain, T, 0.004) : Ramp(O.Gain, 0.0001, T - 0.004, O.Dur - 0.004));
		Y = O.F.Run(White()) * G;
		if (T >= O.Dur + 0.005) O.bOn = false;
		break;
	}
	}
	O.T += Dt;
	return Y;
}


bool FRecordedLayers::Any() const
{
	return !GearWhine.empty() || !BrakeSqueal.empty() || !Horn.empty() || !Rumble.empty() || !GearWhineFault.empty() || !AxleWhine.empty() ||
		   !Release.empty() || !Grind.empty() || !OilRun.empty() || !Trickle.empty() || !Pour.empty() || !Fan.empty() || !Rattle.empty() ||
		   !Spurt.empty() || !Click.empty() || !Clunk.empty() || !Stall.empty() || !Tick.empty() || !AirLeak.empty() || !AirPump.empty() ||
		   !AirBuzzer.empty() || !AirBlow.empty() || !AirRelease.empty() || !ShaftThrum.empty();
}

bool LoadRecordedLayers(const std::string& Dir, FRecordedLayers& Out, std::string* Why)
{
	const std::pair<const char*, std::vector<float>*> Files[] = {
		{"gear_whine", &Out.GearWhine}, {"brake_squeal", &Out.BrakeSqueal}, {"horn", &Out.Horn}, {"bearing_rumble", &Out.Rumble},
		{"gear_whine_fault", &Out.GearWhineFault}, {"axle_whine", &Out.AxleWhine}, {"release_squeal", &Out.Release}, {"brake_grind", &Out.Grind},
		{"oil_run", &Out.OilRun}, {"trickle", &Out.Trickle}, {"pour", &Out.Pour}, {"fan", &Out.Fan}, {"idle_rattle", &Out.Rattle},
		{"spurt", &Out.Spurt}, {"../V3/air_leak", &Out.AirLeak}, {"../V3/air_compressor", &Out.AirPump}, {"../V3/air_buzzer", &Out.AirBuzzer},
		{"shaft_thrum", &Out.ShaftThrum}};
	bool bAll = true;
	// The one-offs' takes: <name>_00.wav, _01 ... (at least one each).
	const std::pair<const char*, std::vector<std::vector<float>>*> Sets[] = {
		{"solenoid_click", &Out.Click}, {"solenoid_clunk", &Out.Clunk}, {"stall", &Out.Stall}, {"cool_tick", &Out.Tick},
		{"../V3/air_blow", &Out.AirBlow}, {"../V3/air_release", &Out.AirRelease}};
	for (const auto& T : Sets)
	{
		T.second->clear();
		for (int k = 0; k < 32; k++)
		{
			char Name[64];
			std::snprintf(Name, sizeof(Name), "%s_%02d.wav", T.first, k);
			std::vector<float> One;
			double R = 0;
			if (!ReadWav16(Dir + "/" + Name, One, R) || One.empty()) break;
			T.second->push_back(std::move(One));
		}
		if (T.second->empty())
		{
			bAll = false;
			if (Why) *Why += std::string(Why->empty() ? "" : ", ") + T.first + "_00.wav unreadable";
		}
	}
	for (const auto& F : Files)
	{
		double R = 0;
		if (!ReadWav16(Dir + "/" + F.first + ".wav", *F.second, R) || F.second->empty())
		{
			F.second->clear();
			bAll = false;
			if (Why) *Why += std::string(Why->empty() ? "" : ", ") + F.first + ".wav unreadable";
			continue;
		}
		Out.Rate = R;
	}
	return bAll;
}

double FTruckLayers::Loop(const std::vector<float>& S, int Which, double Speed)
{
	const size_t N = S.size();
	if (N < 2) return 0;
	double& P = RecPos[Which];
	const size_t I = size_t(P);
	const double A = P - double(I);
	const double Y = S[I % N] * (1 - A) + S[(I + 1) % N] * A;
	P += Speed * (Rec ? Rec->Rate : Rate) / Rate;
	if (P >= double(N)) P -= double(N);
	return Y;
}

void FTruckLayers::Render(float* Out, int N)
{
	const FLayerFeed& F = Feed;
	const double Rpm = std::fabs(F.Rpm);
	const double Sr = Rate;
	// This block's targets (Dead Iron sets them each frame; a block of a few ms is finer).
	const double Shaft = std::fabs(F.Speed) * F.ShaftPerMetre;
	const double WhineHzT = std::max(30.0, Shaft * L::WhineTeeth);
	const double WhineGT = L::WhineGain * F.WhineLevel * std::min(1.0, std::fabs(F.Speed) / 2) * (0.25 + 0.75 * std::min(1.0, std::fabs(F.Torque) / 400));
	const double Hot = Clamp01((F.Temp - L::FanFrom) / (L::FanFull - L::FanFrom));
	const double FanHzT = 250 + Rpm * 0.35;
	const double FanGT = F.bRunning ? L::FanGain * Hot * std::min(1.0, Rpm / 1600 + 0.3) : 0;
	const double Note = L::SquealPitch * (1 + L::SquealSharpen * F.Squeal.Effort + L::SquealWaver * std::sin(SquealTurn));
	const double SqGT = L::SquealGain * F.Squeal.Level;
	const double HornGT = F.Horn > 0 ? L::HornLevel * F.HornLevel * (0.35 + 0.65 * F.Horn) : 0;
	const double HornHzT = F.Horn > 0 ? (L::HornFlat + (L::HornHz - L::HornFlat) * F.Horn) * F.HornPitch : HornHz;
	const bool bRattle = F.bRunning && Rpm < 900;
	const double RattleBase = bRattle ? L::Rattle * (0.3 + 0.7 * F.Rough + 0.4 * F.Fuel) * (1 - Rpm / 900) : 0;
	const bool bSpurt = F.bCracked && Rpm > 40;
	const double Beat = (Rpm / 60) * (F.Cylinders / 2.0);
	Tune(FanBp, EFilter::Band, FanHz, 0.8, Sr);
	const double KWhineHz = Ease(0.05, Sr), KWhine = Ease(0.1, Sr), KFanHz = Ease(0.1, Sr), KFan = Ease(0.2, Sr), KRattle = Ease(0.012, Sr);
	const double KSqHz = Ease(0.02, Sr), KSq = Ease(0.04, Sr), KHorn = Ease(HornGT > 0 ? 0.012 : 0.03, Sr), KHornHz = Ease(0.02, Sr);
	const double KTrickle = Ease(0.02, Sr), KSpurt = Ease(0.01, Sr), KOil = Ease(0.03, Sr), KPour = Ease(0.03, Sr);
	// (Docs/RunningGear.md) The running gear's faults: zero on a sound truck, so these add nothing to her.
	const double Wheel = std::fabs(F.Speed);
	const double RumbleGT = 0.45 * F.FaultRumble * std::min(1.0, Wheel / 6);
	const double GearWhGT = 0.035 * F.FaultGearWhine * std::min(1.0, Wheel / 3) * (0.5 + 0.5 * std::min(1.0, std::fabs(F.Torque) / 300));
	const double AxleWhGT = 0.045 * F.FaultAxleWhine * std::min(1.0, Wheel / 4) * (std::fabs(F.Torque) < 60 ? 1.0 : 0.55);
	const double ReleaseGT = 0.025 * F.FaultRelease;
	const double GrindGT = 0.06 * F.FaultGrind;
	const double ShaftGT = 0.06 * Clamp01(F.FaultShaft);
	const double ShaftHz = std::max(4.0, Shaft);
	const bool bFaultQuiet = RumbleG < 1e-5 && RumbleGT <= 0 && GearWhG < 1e-5 && GearWhGT <= 0 && AxleWhG < 1e-5 && AxleWhGT <= 0 && ReleaseG < 1e-5 &&
							 ReleaseGT <= 0 && GrindG < 1e-5 && GrindGT <= 0 && ShaftG < 1e-5 && ShaftGT <= 0;
	const double KFault = Ease(0.08, Sr);
	// (V3 M8) The air brakes: the leak's hiss, the compressor pumping at her revs, the buzzer.
	const double AirLeakGT = RecL::AirLeak * Clamp01(F.AirLeak) * F.AirLeakNear;
	const double AirPumpGT = F.bRunning ? RecL::AirPump * Clamp01(F.AirPump) * F.AirPumpNear : 0;
	const double AirBuzzGT = F.bAirBuzzer ? RecL::AirBuzzer : 0;
	const double PumpSpeed = std::min(2.2, std::max(0.6, Rpm / RecL::PumpRpm));
	const bool bAirQuiet = AirLeakG < 1e-5 && AirLeakGT <= 0 && AirPumpG < 1e-5 && AirPumpGT <= 0 && AirBuzzG < 1e-5 && AirBuzzGT <= 0;
	const double KAir = Ease(0.15, Sr), KBuzz = Ease(0.01, Sr);
	const bool bQuiet = WhineG < 1e-5 && WhineGT <= 0 && FanG < 1e-5 && FanGT <= 0 && SqG < 1e-5 && SqGT <= 0 && HornG < 1e-5 && HornGT <= 0 && RattleG < 1e-5 &&
						RattleBase <= 0 && TrickleG < 1e-5 && TrickleWant <= 0 && SpurtG < 1e-5 && !bSpurt && OilG < 1e-5 && !F.bOilRun && PourG < 1e-5 && !F.bPouring;
	for (int i = 0; i < N; i++)
	{
		const double Now = Clock;
		Clock += 1.0 / Sr;
		double Y = 0;
		if (!bQuiet)
		{
			// Gear whine.
			WhineHz += (WhineHzT - WhineHz) * KWhineHz;
			WhineG += (WhineGT - WhineG) * KWhine;
			if (WhineG > 1e-6) Y += (Rec && !Rec->GearWhine.empty() ? Loop(Rec->GearWhine, 0, Speed(WhineHz, RecL::WhineRef)) * RecL::Whine : WhineLp.Run(Wave(WhinePh, WhineHz, EWave::Triangle))) * WhineG;
			// The fan's roar.
			FanHz += (FanHzT - FanHz) * KFanHz;
			FanG += (FanGT - FanG) * KFan;
			if (FanG > 1e-6) Y += (Rec && !Rec->Fan.empty() ? Loop(Rec->Fan, 11, Speed(FanHz, RecL::FanRef)) * RecL::Fan : FanBp.Run(White())) * FanG;
			// Rattle at a slow idle, in time with her firing.
			FirePh += Beat / Sr;
			if (FirePh >= 1) FirePh -= 1;
			const double RattleT = RattleBase * std::fabs(std::sin(FirePh * Pi));
			RattleG += (RattleT - RattleG) * KRattle;
			if (RattleG > 1e-6) Y += (Rec && !Rec->Rattle.empty() ? Loop(Rec->Rattle, 12, 1.0) * RecL::Rattle : RattleHp.Run(White())) * RattleG;
			// The brakes' squeal: two notes that beat, through a narrow band.
			SqHz += (Note - SqHz) * KSqHz;
			SqG += (SqGT - SqG) * KSq;
			if (SqG > 1e-6) Y += (Rec && !Rec->BrakeSqueal.empty() ? Loop(Rec->BrakeSqueal, 1, Speed(SqHz, RecL::SquealRef)) * RecL::Squeal : SquealBp.Run(Wave(SqPh[0], SqHz, EWave::Saw) + Wave(SqPh[1], SqHz * 1.013, EWave::Saw))) * SqG;
			// The horn: its buzz through the trumpet's ring and a little of its own body.
			HornG += (HornGT - HornG) * KHorn;
			HornHz += (HornHzT - HornHz) * KHornHz;
			if (HornG > 1e-6 && Rec && !Rec->Horn.empty()) Y += Loop(Rec->Horn, 2, Speed(HornHz, RecL::HornRef)) * RecL::Horn * HornG;
			else if (HornG > 1e-6)
			{
				const double Sq = Wave(HornPh, HornHz, EWave::Square);
				Y += (HornRing.Run(Sq) + 0.5 * HornBody.Run(Sq)) * HornG;
			}
			// The fuel bowl's trickle, cracked injectors' spurts, old oil running out, a can pouring.
			TrickleG += (TrickleWant - TrickleG) * KTrickle;
			if (TrickleG > 1e-6) Y += (Rec && !Rec->Trickle.empty() ? Loop(Rec->Trickle, 9, 1.0) * RecL::Trickle : TrickleBp.Run(White())) * TrickleG;
			const double SpurtT = bSpurt ? L::Spurt * std::min(1.0, Rpm / 200) * (0.5 + 0.5 * std::max(0.0, std::sin(Now * 2 * Pi * Beat))) : 0;
			SpurtG += (SpurtT - SpurtG) * KSpurt;
			if (SpurtG > 1e-6) Y += (Rec && !Rec->Spurt.empty() ? Loop(Rec->Spurt, 13, 1.0) * RecL::Spurt : SpurtBp.Run(White())) * SpurtG;
			const double OilT = F.bOilRun ? L::Oil * (0.4 + 0.6 * std::min(1.0, F.OilLevel)) * (0.6 + 0.4 * std::sin(Now * 11) * std::sin(Now * 4.7)) : 0;
			OilG += (OilT - OilG) * KOil;
			if (OilG > 1e-6) Y += (Rec && !Rec->OilRun.empty() ? Loop(Rec->OilRun, 8, 1.0) * RecL::Oil : OilBp.Run(White())) * OilG;
			const double PourT = F.bPouring ? L::Pour * (0.6 + 0.4 * std::sin(Now * 19) * std::sin(Now * 7.3)) : 0;
			PourG += (PourT - PourG) * KPour;
			if (PourG > 1e-6) Y += (Rec && !Rec->Pour.empty() ? Loop(Rec->Pour, 10, 1.0) * RecL::Pour : PourLp.Run(White())) * PourG;
		}
		if (!bFaultQuiet)
		{
			// A worn wheel bearing: a low rumble, rising and falling once a turn of the wheel.
			RumbleG += (RumbleGT - RumbleG) * KFault;
			if (RumbleG > 1e-6) Y += (Rec && !Rec->Rumble.empty() ? Loop(Rec->Rumble, 3, 0.7 + 0.6 * std::min(1.0, Wheel / 10)) * RecL::Rumble : RumbleLp.Run(White())) * RumbleG * (0.7 + 0.3 * std::sin(Now * 2 * Pi * Wheel / 2.4));
			// A gearbox or axle short of oil: a thin whine at the gears' tooth rate, the axle's lower.
			GearWhG += (GearWhGT - GearWhG) * KFault;
			if (GearWhG > 1e-6) Y += (Rec && !Rec->GearWhineFault.empty() ? Loop(Rec->GearWhineFault, 4, Speed(std::max(60.0, Shaft * L::WhineTeeth * 2.3), RecL::GearWhRef)) * RecL::GearWh : Wave(GearWhPh, std::max(60.0, Shaft * L::WhineTeeth * 2.3), EWave::Sine)) * GearWhG;
			AxleWhG += (AxleWhGT - AxleWhG) * KFault;
			if (AxleWhG > 1e-6) Y += (Rec && !Rec->AxleWhine.empty() ? Loop(Rec->AxleWhine, 5, Speed(std::max(50.0, Shaft * L::WhineTeeth * 0.85), RecL::AxleWhRef)) * RecL::AxleWh : Wave(AxleWhPh, std::max(50.0, Shaft * L::WhineTeeth * 0.85), EWave::Triangle)) * AxleWhG;
			// A worn release bearing: a dry, wavering squeal.
			ReleaseG += (ReleaseGT - ReleaseG) * KFault;
			if (ReleaseG > 1e-6) Y += (Rec && !Rec->Release.empty() ? Loop(Rec->Release, 6, 1.0) * RecL::Release : ReleaseBp.Run(Wave(ReleasePh, 2700 + 120 * std::sin(Now * 9), EWave::Saw))) * ReleaseG;
			// Worn shoes: metal grinding on the drum.
			GrindG += (GrindGT - GrindG) * KFault;
			// (V3 M8) A bent propeller shaft: a deep drone once a turn of the shaft, its wub as the bend comes round.
			ShaftG += (ShaftGT - ShaftG) * KFault;
			if (ShaftG > 1e-6) Y += (Rec && !Rec->ShaftThrum.empty() ? Loop(Rec->ShaftThrum, 17, Speed(ShaftHz, RecL::ShaftRef)) * RecL::Shaft : ShaftLp.Run(Wave(ShaftPh, ShaftHz, EWave::Triangle))) * ShaftG;
			if (GrindG > 1e-6) Y += (Rec && !Rec->Grind.empty() ? Loop(Rec->Grind, 7, 0.8 + 0.4 * std::min(1.0, Wheel / 10)) * RecL::Grind : GrindBp.Run(White())) * GrindG * (0.6 + 0.4 * std::fabs(std::sin(Now * 2 * Pi * Wheel / 2.0)));
		}
		if (!bAirQuiet)
		{
			AirLeakG += (AirLeakGT - AirLeakG) * KAir;
			if (AirLeakG > 1e-6)
			{
				if (Rec && !Rec->AirLeak.empty()) Y += Loop(Rec->AirLeak, 14, 1.0) * AirLeakG;
				else Y += AirLeakBp.Run(White()) * AirLeakG * 0.25;
			}
			AirPumpG += (AirPumpGT - AirPumpG) * KAir;
			if (AirPumpG > 1e-6 && Rec && !Rec->AirPump.empty()) Y += Loop(Rec->AirPump, 15, PumpSpeed) * AirPumpG;
			AirBuzzG += (AirBuzzGT - AirBuzzG) * KBuzz;
			if (AirBuzzG > 1e-6 && Rec && !Rec->AirBuzzer.empty()) Y += Loop(Rec->AirBuzzer, 16, 1.0) * AirBuzzG;
		}
		for (FOne& O : Ones)
			if (O.bOn) Y += One(O);
		for (FTake& T : Takes)
			if (T.S)
			{
				const size_t I = size_t(T.Pos);
				if (I + 1 >= T.S->size())
				{
					T.S = nullptr;
					continue;
				}
				const double A = T.Pos - double(I);
				Y += T.Gain * ((*T.S)[I] * (1 - A) + (*T.S)[I + 1] * A);
				T.Pos += (Rec ? Rec->Rate : Rate) / Rate;
			}
		Out[i] += float(Y);
	}
}
} // namespace DeadIronSim
