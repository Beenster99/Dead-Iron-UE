// The world's own sound (Nature.h): Dead Iron's ambienceModel.ts, natureProcessor.js (wind and trees),
// rainSound.ts and ambience.ts's birds, in C++.
#include "Sim/Ambience/Nature.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
namespace
{
constexpr double Pi = 3.14159265358979323846;

double Clamp(double V, double Lo, double Hi) { return std::min(Hi, std::max(Lo, V)); }

// Dead Iron's CONFIG.audio.ambience.
namespace K
{
constexpr double WindBase = 0.3, WindRain = 0.35, WindCloud = 0.12, WindFog = 0.18, WindCrest = 25, WindShelter = 0.65;
constexpr double BirdRate = 3.5, BirdOpen = 0.4, BirdQuiet = 0.7, BirdWindy = 0.85, BirdDawn = 2, Owls = 0.8;
constexpr double Sunrise = 6, Sunset = 20;   // CONFIG.day
} // namespace K

// A biquad, Web Audio's (the RBJ cookbook).
struct FBq
{
	double B0 = 1, B1 = 0, B2 = 0, A1 = 0, A2 = 0;
	void Set(bool bLow, double Hz, double Q, double Rate)
	{
		const double W0 = 2.0 * Pi * Clamp(Hz, 10.0, Rate * 0.45) / Rate, C = std::cos(W0), Al = std::sin(W0) / (2.0 * std::max(Q, 0.05));
		const double A0 = 1.0 + Al;
		if (bLow)
		{
			B0 = (1.0 - C) / 2.0 / A0;
			B1 = (1.0 - C) / A0;
		}
		else
		{
			B0 = (1.0 + C) / 2.0 / A0;
			B1 = -(1.0 + C) / A0;
		}
		B2 = B0;
		A1 = -2.0 * C / A0;
		A2 = (1.0 - Al) / A0;
	}
	double Run(double X, double* S) const   // S: x1, x2, y1, y2
	{
		const double Y = B0 * X + B1 * S[0] + B2 * S[1] - A1 * S[2] - A2 * S[3];
		S[1] = S[0];
		S[0] = X;
		S[3] = S[2];
		S[2] = Y;
		return Y;
	}
};
} // namespace

// ---------------------------------------------------------------- how much of each

FBiomeAmbience BiomeAmbience(const std::string& Id)
{
	if (Id == "snow") return {0.0, 1.35, 0.35};
	if (Id == "moor") return {0.7, 1.3, 1.0};
	if (Id == "valley") return {1.2, 0.7, 1.2};
	if (Id == "quarry") return {0.3, 1.0, 0.8};
	if (Id == "base") return {0.3, 1.1, 0.8};
	if (Id == "coast") return {0.6, 1.3, 1.0};
	return {1.0, 1.0, 1.0};   // forest, and anything not named
}

double WindLevel(const FAmbientEnv& E)
{
	const double Base = K::WindBase + E.Rain * K::WindRain + E.Cloud * K::WindCloud - E.Fog * K::WindFog;
	const double Lie = 1.0 + 0.5 * Clamp(E.Crest / K::WindCrest, -1.0, 1.0);
	return Clamp(Base * BiomeAmbience(E.Biome).Wind * Lie * (1.0 - K::WindShelter * E.Cover), 0.03, 1.6);
}

double TreeHiss(const FAmbientEnv& E, double Wind) { return E.Cover * std::pow(Clamp(Wind, 0.0, 1.6), 1.5); }

double Dawnness(double Hour)
{
	auto Near = [Hour](double H, double Width) {
		const double D = std::min(std::fabs(Hour - H), 24.0 - std::fabs(Hour - H));
		return std::exp(-(D / Width) * (D / Width));
	};
	return std::max(Near(K::Sunrise, 1.3), Near(K::Sunset, 1.6));
}

double BirdRate(const FAmbientEnv& E)
{
	const double Wind = WindLevel(E);
	const double Density = K::BirdOpen + (1.0 - K::BirdOpen) * E.Cover;
	const double Dry = 1.0 - Clamp(E.Rain / K::BirdQuiet, 0.0, 1.0);
	const double Calm = 1.0 - Clamp((Wind - 0.5) / (K::BirdWindy - 0.5), 0.0, 1.0);
	const double Chorus = 1.0 + (K::BirdDawn - 1.0) * Dawnness(E.Hour);
	const double Day = Clamp(E.Daylight, 0.0, 1.0);
	return K::BirdRate * BiomeAmbience(E.Biome).Birds * Day * Day * Density * Dry * Calm * Chorus;
}

double OwlRate(const FAmbientEnv& E)
{
	const double Night = std::pow(1.0 - Clamp(E.Daylight * 1.6, 0.0, 1.0), 2.0);
	return K::Owls * BiomeAmbience(E.Biome).Birds * Night * (0.25 + 0.75 * E.Cover) * (1.0 - Clamp(E.Rain / 0.4, 0.0, 1.0)) *
		(1.0 - Clamp((WindLevel(E) - 0.6) / 0.6, 0.0, 1.0));
}

const char* BirdName(EBird B)
{
	switch (B)
	{
	case EBird::Chaffinch: return "chaffinch";
	case EBird::Blackbird: return "blackbird";
	case EBird::Pigeon: return "pigeon";
	case EBird::Cuckoo: return "cuckoo";
	case EBird::Curlew: return "curlew";
	case EBird::Oystercatcher: return "oystercatcher";
	case EBird::Owl: return "owl";
	}
	return "?";
}

EBird PickBird(const FAmbientEnv& E, double R)
{
	const double Open = 1.0 - E.Cover;
	const double Moor = (E.Biome == "moor" || E.Biome == "valley" || E.Biome == "coast") ? 1.0 : 0.3;
	const std::pair<EBird, double> W[] = {
		{EBird::Chaffinch, 0.1 + 0.6 * E.Cover},
		{EBird::Blackbird, 0.08 + 0.45 * E.Cover + 0.35 * Dawnness(E.Hour)},
		{EBird::Pigeon, 0.05 + 0.4 * E.Cover},
		{EBird::Cuckoo, 0.12 * (0.3 + E.Cover)},
		{EBird::Curlew, 0.6 * Open * Moor},
		{EBird::Oystercatcher, E.Biome == "coast" ? 0.8 : 0.0},
	};
	double Total = 0;
	for (const auto& X : W) Total += X.second;
	double Left = R * Total;
	for (const auto& X : W)
	{
		Left -= X.second;
		if (Left <= 0) return X.first;
	}
	return EBird::Chaffinch;
}

double NextCallIn(double PerMinute, double R, double Floor)
{
	return -std::log(std::max(1e-9, 1.0 - R)) * (60.0 / std::max(PerMinute, 1e-6)) + Floor;
}

// ---------------------------------------------------------------- shared bits

double FAmbNoise::Rnd()
{
	uint32_t X = Seed;
	X ^= X << 13;
	X ^= X >> 17;
	X ^= X << 5;
	Seed = X;
	return X / 4294967296.0;
}

double FPinkState::Next(FAmbNoise& N)
{
	const double W = N.White();
	P0 = 0.99765 * P0 + W * 0.099046;
	P1 = 0.963 * P1 + W * 0.2965164;
	P2 = 0.57 * P2 + W * 1.0526913;
	return (P0 + P1 + P2 + W * 0.1848) * 0.22;
}

// ---------------------------------------------------------------- the wind and the trees

FWindVoice::FWindVoice(double InRate, uint32_t Seed, double Gust) : Rate(InRate), Swing(Gust)
{
	Noise.Seed = Seed ? Seed : 987654321u;
	Swell.Mean = 5.5;
	Note.Mean = 2.2;
	for (int c = 0; c < 2; c++)
	{
		Buffet[c].Mean = 1.3;
		Flutter[c].Mean = 0.3;
		TuneLeaf(Ch[c].Leaf);
	}
}

void FWindVoice::Set(double Wind, double Cover, double Needles)
{
	TWind = std::isfinite(Wind) ? Clamp(Wind, 0.0, 2.0) : 0.0;
	TCover = std::isfinite(Cover) ? Clamp(Cover, 0.0, 1.0) : 0.0;
	TNeedles = std::isfinite(Needles) ? Clamp(Needles, 0.0, 1.0) : 0.5;
}

double FWindVoice::Drift(FDrift& D, int Block)
{
	D.N -= Block;
	if (D.N <= 0)
	{
		D.N = D.Mean * Rate * (0.4 + 1.2 * Noise.Rnd());
		D.To = Noise.Rnd() * 2.0 - 1.0;
	}
	D.V += (D.To - D.V) * std::min(1.0, (Block / Rate) * (2.4 / D.Mean));
	return D.V;
}

void FWindVoice::TuneLeaf(FLeaf& L)
{
	const double Hz = 2400.0 * std::pow(3.0, Noise.Rnd());
	const double R = std::exp(-Pi * Hz * 0.35 / Rate);
	L.C = 2.0 * R * std::cos(2.0 * Pi * Hz / Rate);
	L.R2 = R * R;
	L.B = 1.0 - R;
}

namespace
{
// The recordings' levels: each loop (levelled to -14 dBFS rms) or call (-20 dBFS while it sounds) times its level
// here is as loud as the computed voice was (SimTest nature_sound_test, "recorded outdoors").
namespace RecN
{
const double Wind = 0.382, Trees = 0.3, Rain = 1.29, Roof = 0.81;
const double Bird[7] = {1.40, 3.43, 6.84, 12.9, 4.84, 4.12, 6.03};   // EBird order
}
double LoopAt(const std::vector<float>& S, double& Pos, double Step)
{
	const size_t N = S.size();
	if (N < 2) return 0;
	const size_t I = size_t(Pos);
	const double A = Pos - double(I);
	const double Y = S[I % N] * (1 - A) + S[(I + 1) % N] * A;
	Pos += Step;
	if (Pos >= double(N)) Pos -= double(N);
	return Y;
}
} // namespace

void FWindVoice::Render(float* Out, int N)
{
	if (Rec && Rec->AnyWind())
	{
		// The recordings: soft and strong blowing crossfaded by how hard it blows, the leaves and the pines by the
		// cover, each swelling with the gusts (the computed drifts).
		constexpr int Block = 128;
		const double Step = Rec->Rate / Rate;
		if (RPos[1] == 0 && RPos[0] == 0) RPos[1] = double(Rec->WindSoft.size()) * 0.5;
		for (int Start = 0; Start < N; Start += Block)
		{
			const int M = std::min(Block, N - Start);
			SWind += (TWind - SWind) * 0.2;
			SCover += (TCover - SCover) * 0.2;
			SNeedles += (TNeedles - SNeedles) * 0.2;
			const double SwellV = Drift(Swell, M);
			Drift(Note, M);
			float Y[2][Block];
			for (int c = 0; c < 2; c++)
			{
				const double G = std::max(0.08, 1.0 + Swing * (0.55 * SwellV + 0.3 * Drift(Buffet[c], M) + 0.15 * Drift(Flutter[c], M)) * 1.6);
				const double W = SWind * G;
				const double Strong = std::min(1.0, std::max(0.0, (W - 0.3) / 0.9));
				const double WindA = RecN::Wind * std::pow(W, 1.4);
				const double Trees = SCover * std::pow(std::min(1.6, W), 1.6);
				const double LeafA = RecN::Trees * Trees * (1.0 - 0.6 * SNeedles), PineA = RecN::Trees * Trees * SNeedles;
				for (int i = 0; i < M; i++)
				{
					double P = RPos[c];
					double Soft = LoopAt(Rec->WindSoft, P, Step);
					P = RPos[c];
					double Hard = LoopAt(Rec->WindStrong, P, Step);
					double V = WindA * (Soft * std::sqrt(1 - Strong) + Hard * std::sqrt(Strong));
					if (LeafA > 1e-5 && !Rec->Leaves.empty()) { P = RPos[c]; V += LeafA * LoopAt(Rec->Leaves, P, Step); }
					if (PineA > 1e-5 && !Rec->Needles.empty()) { P = RPos[c]; V += PineA * LoopAt(Rec->Needles, P, Step); }
					RPos[c] = P;
					Y[c][i] = float(V);
				}
			}
			for (int i = 0; i < M; i++)
			{
				const float A = Y[0][i], B = Y[1][i];
				Out[2 * (Start + i)] = A + 0.35f * B;
				Out[2 * (Start + i) + 1] = B + 0.35f * A;
			}
		}
		return;
	}
	// In Web Audio's blocks of 128 (the drifts move once a block, as Dead Iron's).
	constexpr int Block = 128;
	for (int Start = 0; Start < N; Start += Block)
	{
		const int M = std::min(Block, N - Start);
		SWind += (TWind - SWind) * 0.2;
		SCover += (TCover - SCover) * 0.2;
		SNeedles += (TNeedles - SNeedles) * 0.2;
		const double SwellV = Drift(Swell, M), Wander = Drift(Note, M);
		float Y[2][Block];
		for (int c = 0; c < 2; c++)
		{
			FChan& St = Ch[c];
			const double G = std::max(0.08, 1.0 + Swing * (0.55 * SwellV + 0.3 * Drift(Buffet[c], M) + 0.15 * Drift(Flutter[c], M)) * 1.6);
			const double W = SWind * G;
			const double Amp = std::pow(W, 1.4);
			const double LowK = 1.0 - std::exp(-2.0 * Pi * (110.0 + 190.0 * W) / Rate);
			const double Bf = 2.0 * std::sin(Pi * std::min(3000.0, 420.0 + 620.0 * W) / Rate), BAmp = Amp * W * 0.55;
			const double HAmp = std::max(0.0, W - 0.85) * 0.5, Hf = 2.0 * std::sin(Pi * (430.0 + 190.0 * Wander + 60.0 * G) / Rate);
			const double Trees = SCover * std::pow(std::min(1.6, W), 1.6);
			const double SAmp = Trees * SNeedles * 0.5, Sf = 2.0 * std::sin(Pi * (520.0 + 420.0 * W) / Rate);
			const double LeafP = SCover > 0.01 ? (SCover * (1.0 - 0.6 * SNeedles) * (120.0 + 2600.0 * std::min(1.5, W) * W)) / Rate : 0.0;
			const double LeafA = 0.5 * std::pow(std::min(1.5, W), 0.8);
			FLeaf& Leaf = St.Leaf;
			for (int i = 0; i < M; i++)
			{
				const double P = St.Pink.Next(Noise);
				St.L1 += (P * Amp - St.L1) * LowK;
				St.L2 += (St.L1 - St.L2) * LowK;
				double V = St.L2 * 2.6;
				St.Bl += Bf * St.Bb;
				const double Hp = P * BAmp - St.Bl - 1.3 * St.Bb;
				St.Bb += Bf * Hp;
				V += St.Bb * 0.8;
				if (HAmp > 0.001 || std::fabs(St.Hb) > 1e-6)
				{
					St.Hl += Hf * St.Hb;
					const double H2 = P * HAmp - St.Hl - 0.06 * St.Hb;
					St.Hb += Hf * H2;
					V += St.Hb * 0.05;
				}
				if (SAmp > 0.0005 || std::fabs(St.Sb) > 1e-6)
				{
					St.Sl += Sf * St.Sb;
					const double H3 = P * SAmp - St.Sl - 0.8 * St.Sb;
					St.Sb += Sf * H3;
					V += St.Sb * 0.6;
				}
				if (LeafP > 0 || Leaf.E > 1e-5)
				{
					if (LeafP > 0 && Noise.Rnd() < LeafP)
					{
						TuneLeaf(Leaf);
						const double U = Noise.Rnd();
						Leaf.E += LeafA * U * U * 3.0;
					}
					const double Z = Leaf.C * Leaf.Y1 - Leaf.R2 * Leaf.Y2 + Leaf.B * Noise.White() * Leaf.E;
					Leaf.E *= 0.9925;
					Leaf.Y2 = Leaf.Y1;
					Leaf.Y1 = Z;
					V += Z * 0.35;
				}
				Y[c][i] = float(V * 0.1);
			}
		}
		// (A little of each ear's wind in the other.)
		for (int i = 0; i < M; i++)
		{
			const float A = Y[0][i], B = Y[1][i];
			Out[2 * (Start + i)] = A + 0.35f * B;
			Out[2 * (Start + i) + 1] = B + 0.35f * A;
		}
	}
}

// ---------------------------------------------------------------- the rain

FRainVoice::FRainVoice(double InRate, uint32_t Seed) : Rate(InRate) { Noise.Seed = Seed ? Seed : 13579u; }

// (Under a roof: 0.55, was 1.4 until 0.15.1. The ElevenLabs roof drumming at 1.4 buried a truck's engine, doors and
// tools: "with rain on the roof the engine goes silent". It now sits under them.)
double FRainVoice::LevelFor(double Rain, bool bInCab) { return 0.16 * std::pow(std::max(0.0, Rain), 0.7) * (bInCab ? 0.55 : 1.0); }

void FRainVoice::Set(double Rain, bool bInCab)
{
	RainNow = std::isfinite(Rain) ? Clamp(Rain, 0.0, 1.0) : 0.0;
	bCab = bInCab;
	WantGain = LevelFor(RainNow, bInCab);
	WantTone = bInCab ? 1400.0 : 6000.0;
}

void FRainVoice::Render(float* Out, int N)
{
	if (WantGain < 1e-5 && Gain < 1e-5)
	{
		Gain = 0;
		return;
	}
	const double GEase = 1.0 - std::exp(-1.0 / (0.4 * Rate)), TEase = 1.0 - std::exp(-1.0 / (0.2 * Rate));
	if (Rec && Rec->AnyRain())
	{
		// The recordings: on the cab's roof under a roof, otherwise light and heavy rain crossfaded by how hard it
		// rains; the computed level (0.16 x rain^0.7) still sets how loud, eased as before.
		const double Step = Rec->Rate / Rate;
		const double Heavy = Clamp((RainNow - 0.25) / 0.6, 0.0, 1.0);
		if (RPos[0] == 0 && RPos[1] == 0) RPos[1] = double(Rec->RainLight.size()) * 0.5;
		for (int i = 0; i < N; i++)
		{
			Gain += (WantGain - Gain) * GEase;
			for (int c = 0; c < 2; c++)
			{
				double P = RPos[c], V;
				if (bCab) V = LoopAt(Rec->RainRoof, P, Step);
				else
				{
					const double A = LoopAt(Rec->RainLight, P, Step);
					P = RPos[c];
					V = A * std::sqrt(1 - Heavy) + LoopAt(Rec->RainHeavy, P, Step) * std::sqrt(Heavy);
				}
				RPos[c] = P;
				Out[2 * i + c] += float(V * Gain * (bCab ? RecN::Roof : RecN::Rain));
			}
		}
		return;
	}
	FBq High;
	High.Set(false, 400.0, 0.7071, Rate);
	// (The tone is re-set once a block: it eases slowly.)
	Tone += (WantTone - Tone) * std::min(1.0, TEase * N);
	FBq Low;
	Low.Set(true, Tone, 0.7071, Rate);
	for (int i = 0; i < N; i++)
	{
		if (FlickAt-- <= 0)
		{
			FlickAt = 63;
			Flick[0] = 0.55 + 0.45 * Noise.Rnd();
			Flick[1] = 0.55 + 0.45 * Noise.Rnd();
		}
		Gain += (WantGain - Gain) * GEase;
		for (int c = 0; c < 2; c++)
		{
			double* HS = c == 0 ? HsL : HsR;
			double* LS = c == 0 ? LsL : LsR;
			const double X = Noise.White() * Flick[c];
			const double Y = Low.Run(High.Run(X, HS), LS);
			Out[2 * i + c] += float(Y * Gain);
		}
	}
}

// ---------------------------------------------------------------- a bird's call

namespace
{
// The birds' voices: a pipe's tone (nearly pure, a little of three overtones) and a flute's (rounder).
double Voice(bool bFlute, double Ph)
{
	const double A = 2.0 * Pi * Ph;
	if (bFlute) return (std::sin(A) + 0.32 * std::sin(2 * A) + 0.05 * std::sin(3 * A) + 0.07 * std::sin(4 * A) + 0.01 * std::sin(5 * A)) / 1.45;
	return (std::sin(A) + 0.16 * std::sin(2 * A) + 0.06 * std::sin(3 * A) + 0.02 * std::sin(4 * A)) / 1.24;
}
} // namespace

void FBirdSong::PerchFor(EBird Kind, double& Near, double& Far, double& High)
{
	constexpr double N = 12, F = 90;   // birds.near, birds.far
	switch (Kind)
	{
	case EBird::Chaffinch: Near = N; Far = F; High = 7; return;
	case EBird::Blackbird: Near = N * 1.5; Far = F; High = 9; return;
	case EBird::Pigeon: Near = N * 2; Far = F; High = 10; return;
	case EBird::Cuckoo: Near = F * 0.8; Far = F * 2.5; High = 12; return;
	case EBird::Curlew: Near = N * 3; Far = F * 2.2; High = 25; return;
	case EBird::Oystercatcher: Near = N * 3; Far = F * 2; High = 12; return;
	case EBird::Owl: Near = 40; Far = F * 2.5; High = 9; return;
	}
	Near = N;
	Far = F;
	High = 7;
}

void FBirdSong::Sing(double& T, double Gap, double Dur, double Level, double Attack, bool bFlute, double Trem, double TremDepth, const std::vector<double>& HzCurve)
{
	T += Gap;
	FNote No;
	No.Start = T;
	No.Dur = Dur;
	No.bFlute = bFlute;
	const int Steps = int(HzCurve.size());
	No.Hz.resize(Steps);
	No.Amp.resize(Steps);
	const double Lv = Level * (0.8 + 0.4 * Noise.Rnd());
	double Wobble = 0;
	for (int i = 0; i < Steps; i++)
	{
		const double U = double(i) / (Steps - 1);
		Wobble += (Noise.Rnd() - 0.5) * 0.004 - Wobble * 0.2;
		No.Hz[i] = float(std::max(40.0, HzCurve[i] * (1.0 + Wobble)));
		// A breath: up over the attack (half a cosine), then down to nothing over the rest.
		const double Env = U < Attack ? 0.5 - 0.5 * std::cos(Pi * U / Attack) : 0.5 + 0.5 * std::cos(Pi * (U - Attack) / (1.0 - Attack));
		const double Tr = TremDepth > 0 ? 1.0 - TremDepth * (0.5 - 0.5 * std::cos(2.0 * Pi * Trem * U * Dur)) : 1.0;
		No.Amp[i] = float(Lv * std::pow(std::max(0.0, Env), 0.8) * Tr);
	}
	No.Amp[0] = 0;
	No.Amp[Steps - 1] = 0;
	Notes.push_back(std::move(No));
	T += Dur;
}

double FBirdSong::Start(EBird Kind, uint32_t Seed, double Level)
{
	Noise.Seed = Seed ? Seed : 24681u;
	Notes.clear();
	Clock = 0;
	Phase = 0;
	EchoLp = 0;
	Delay.assign(size_t(0.11 * Rate), 0.f);
	DelayAt = 0;
	Take = nullptr;
	if (Rec && !Rec->Birds[int(Kind)].empty())
	{
		// A recorded call: one of the kind's takes, chosen by the seed, at the computed call's level.
		const auto& Takes = Rec->Birds[int(Kind)];
		Noise.Rnd();
		Take = &Takes[size_t(Noise.Rnd() * Takes.size()) % Takes.size()];
		TakePos = 0;
		TakeLevel = Level * RecN::Bird[int(Kind)];
		Length = double(Take->size()) / Rec->Rate + 1.3;
		bSounding = !Take->empty();
		return Length;
	}
	auto R = [this]() { return Noise.Rnd(); };
	auto Curve = [](double Dur, auto F) {
		const int Steps = std::max(8, std::min(96, int(std::lround(Dur * 220.0))));
		std::vector<double> C(Steps);
		for (int i = 0; i < Steps; i++) C[i] = F(double(i) / (Steps - 1));
		return C;
	};
	auto Glide = [](double A, double B, double Bend = 1.0) { return [=](double U) { return A * std::pow(B / A, std::pow(U, Bend)); }; };
	auto Arch = [](double A, double Top, double B, double Where = 0.4) {
		return [=](double U) {
			return U < Where ? A * std::pow(Top / A, std::sin((Pi / 2) * (U / Where))) : Top * std::pow(B / Top, 1.0 - std::cos((Pi / 2) * ((U - Where) / (1.0 - Where))));
		};
	};
	const double L = Level;
	double T = 0;
	switch (Kind)
	{
	case EBird::Chaffinch:
	{
		double Hz = 4700 + 900 * R();
		const int N = 8 + int(R() * 5);
		for (int i = 0; i < N; i++)
		{
			const double Dur = 0.06 - 0.0015 * i;
			Sing(T, i == 0 ? 0 : 0.045 - 0.002 * i, Dur, L * 0.7 * (0.55 + 0.45 * (double(i) / N)), 0.25, false, 0, 0, Curve(Dur, Glide(Hz * 1.12, Hz * 0.84, 0.7)));
			Hz *= 0.955 - 0.02 * R();
		}
		Sing(T, 0.03, 0.13, L * 0.7, 0.18, false, 0, 0, Curve(0.13, Arch(Hz * 0.85, Hz * 1.5, Hz * 0.7, 0.45)));
		Sing(T, 0.015, 0.07, L * 0.7 * 0.7, 0.18, false, 0, 0, Curve(0.07, Glide(Hz * 1.3, Hz * 0.8)));
		break;
	}
	case EBird::Blackbird:
	{
		double Hz = 1900 + 500 * R();
		const int N = 3 + int(R() * 3);
		for (int i = 0; i < N; i++)
		{
			const double Next = std::min(3100.0, std::max(1500.0, Hz * (0.75 + 0.6 * R())));
			const double Dur = 0.16 + 0.22 * R();
			const double Gap = i == 0 ? 0 : 0.05 + 0.08 * R();
			if (R() < 0.5) Sing(T, Gap, Dur, L, 0.18, false, 0, 0, Curve(Dur, Glide(Hz, Next, 0.5 + R())));
			else Sing(T, Gap, Dur, L, 0.18, false, 0, 0, Curve(Dur, Arch(Hz, std::max(Hz, Next) * 1.08, Next)));
			Hz = Next;
		}
		const double Tw = 4200 + 1400 * R();
		Sing(T, 0.09, 0.07, L * 0.3, 0.18, false, 0, 0, Curve(0.07, Glide(Tw, Tw * 1.25)));
		Sing(T, 0.03, 0.09, L * 0.28, 0.18, false, 0, 0, Curve(0.09, Arch(Tw * 1.2, Tw * 1.5, Tw * 0.9)));
		break;
	}
	case EBird::Pigeon:
	{
		const double Base = 440 + 50 * R();
		auto Coo = [&](double Dur, double Lv, double Gap) { Sing(T, Gap, Dur, L * 1.5 * Lv, 0.35, true, 0, 0, Curve(Dur, Arch(Base * 0.93, Base * 1.05, Base * 0.9, 0.35))); };
		const int Times = 2 + int(R() * 2);
		for (int k = 0; k < Times; k++)
		{
			Coo(0.3, 0.7, k == 0 ? 0 : 0.5);
			Coo(0.52, 1, 0.1);
			Coo(0.3, 0.8, 0.12);
			Coo(0.24, 0.65, 0.22);
			Coo(0.26, 0.7, 0.08);
		}
		break;
	}
	case EBird::Cuckoo:
	{
		const double Hi = 650 + 40 * R();
		const int Times = 3 + int(R() * 6);
		for (int k = 0; k < Times; k++)
		{
			Sing(T, k == 0 ? 0 : 0.62, 0.2, L * 2.2, 0.25, true, 0, 0, Curve(0.2, Arch(Hi * 0.97, Hi, Hi * 0.985, 0.3)));
			Sing(T, 0.11, 0.3, L * 2.2 * 0.9, 0.25, true, 0, 0, Curve(0.3, Arch(Hi * 0.79, Hi * 0.8, Hi * 0.77, 0.25)));
		}
		break;
	}
	case EBird::Curlew:
	{
		const double Base = 1050 + 150 * R();
		const int Calls = 2 + int(R() * 2);
		for (int i = 0; i < Calls; i++)
		{
			const double Dur = 0.5 + 0.1 * R();
			Sing(T, i == 0 ? 0 : 0.2, Dur, L * 1.3, 0.3, false, 0, 0, Curve(Dur, Glide(Base, Base * 1.75, 2.2)));
		}
		double Gap = 0.075, Hz = Base * 1.45;
		for (int i = 0; i < 18; i++)
		{
			const double Kk = i / 17.0;
			Sing(T, i == 0 ? 0.25 : Gap, 0.06, L * 1.3 * (0.5 + 0.5 * std::sin(Pi * Kk)), 0.3, false, 0, 0, Curve(0.06, Glide(Hz * 0.92, Hz * 1.1, 1.5)));
			Gap = Kk < 0.5 ? Gap * 0.9 : Gap * 1.1;
			Hz *= Kk < 0.4 ? 1.012 : 0.985;
		}
		break;
	}
	case EBird::Oystercatcher:
	{
		const double Hz = 3100 + 400 * R();
		const int N = 5 + int(R() * 8);
		double Gap = 0.16;
		for (int i = 0; i < N; i++)
		{
			Sing(T, i == 0 ? 0 : Gap, 0.09, L * 1.5, 0.12, false, 0, 0, Curve(0.09, Arch(Hz * 0.86, Hz * 1.1, Hz * 0.8, 0.3)));
			Gap = std::max(0.05, Gap * 0.87);
		}
		break;
	}
	case EBird::Owl:
	{
		// A tawny owl: a long hoot, a wait, a short one, then the long quavering one.
		const double Hz = 350 + 50 * R();
		Sing(T, 0, 0.6, L * 2.4, 0.2, true, 0, 0, Curve(0.6, Arch(Hz * 0.9, Hz * 1.06, Hz * 0.97, 0.25)));
		Sing(T, 1.5 + 0.8 * R(), 0.14, L * 2.4 * 0.6, 0.3, true, 0, 0, Curve(0.14, Arch(Hz * 0.95, Hz * 1.02, Hz * 0.95)));
		Sing(T, 0.16, 1.0, L * 2.4, 0.12, true, 8.5, 0.6, Curve(1.0, [Hz](double U) { return Hz * (1.04 - 0.1 * U) * (1.0 + 0.012 * std::sin(2.0 * Pi * 8.0 * U)); }));
		break;
	}
	}
	Length = T + 1.3;   // birds.echoTime
	bSounding = !Notes.empty();
	return Length;
}

bool FBirdSong::Render(float* Out, int N)
{
	if (!bSounding) return false;
	const double Dt = 1.0 / Rate;
	const double EchoK = 1.0 - std::exp(-2.0 * Pi * 2500.0 / Rate);
	size_t At = 0;
	for (int i = 0; i < N; i++)
	{
		double Y = 0;
		while (At < Notes.size() && Clock > Notes[At].Start + Notes[At].Dur) ++At;
		if (At < Notes.size() && Clock >= Notes[At].Start)
		{
			const FNote& No = Notes[At];
			const double U = (Clock - No.Start) / No.Dur * (No.Hz.size() - 1);
			const size_t I0 = std::min(size_t(U), No.Hz.size() - 2);
			const double F = U - I0;
			const double Hz = No.Hz[I0] + (No.Hz[I0 + 1] - No.Hz[I0]) * F;
			const double Amp = No.Amp[I0] + (No.Amp[I0 + 1] - No.Amp[I0]) * F;
			Phase += Hz * Dt;
			Phase -= std::floor(Phase);
			Y = Amp * Voice(No.bFlute, Phase);
		}
		if (Take)
		{
			const size_t I = size_t(TakePos);
			if (I + 1 < Take->size())
			{
				const double F = TakePos - double(I);
				Y = TakeLevel * ((*Take)[I] * (1 - F) + (*Take)[I + 1] * F);
				TakePos += Rec->Rate / Rate;
			}
		}
		// The place's echo: a feedback delay that darkens each time round (dies over about 1.3 s).
		float& D = Delay[DelayAt];
		EchoLp += (double(D) - EchoLp) * EchoK;
		const double Wet = EchoLp;
		D = float(Y * 0.35 + Wet * 0.6);
		DelayAt = (DelayAt + 1) % int(Delay.size());
		Out[i] += float(Y + Wet * Echo);
		Clock += Dt;
	}
	if (Clock >= Length) bSounding = false;
	return bSounding;
}
} // namespace DeadIronSim
