#include "Radio/CBVoice.h"

#include <algorithm>
#include <cmath>

namespace DeadIronRadio
{
namespace
{
constexpr double Pi = 3.14159265358979323846;

// RBJ biquad.
struct Biquad
{
	double B0 = 1, B1 = 0, B2 = 0, A1 = 0, A2 = 0, X1 = 0, X2 = 0, Y1 = 0, Y2 = 0;
	static Biquad Make(bool bHigh, double Hz, double Rate, double Q = 0.707)
	{
		const double W = 2 * Pi * Hz / Rate, C = std::cos(W), Al = std::sin(W) / (2 * Q), A0 = 1 + Al;
		Biquad F;
		if (bHigh)
		{
			F.B0 = (1 + C) / 2 / A0;
			F.B1 = -(1 + C) / A0;
			F.B2 = (1 + C) / 2 / A0;
		}
		else
		{
			F.B0 = (1 - C) / 2 / A0;
			F.B1 = (1 - C) / A0;
			F.B2 = (1 - C) / 2 / A0;
		}
		F.A1 = -2 * C / A0;
		F.A2 = (1 - Al) / A0;
		return F;
	}
	double Run(double X)
	{
		const double Y = B0 * X + B1 * X1 + B2 * X2 - A1 * Y1 - A2 * Y2;
		X2 = X1;
		X1 = X;
		Y2 = Y1;
		Y1 = Y;
		return Y;
	}
};

struct Noise
{
	uint32_t S;
	double Next() // -1..1
	{
		S ^= S << 13;
		S ^= S >> 17;
		S ^= S << 5;
		return double(S) / 2147483647.5 - 1.0;
	}
};

int16_t ToS16(double V) { return int16_t(std::lround(std::max(-1.0, std::min(1.0, V)) * 32767.0)); }
} // namespace

void CBFilter(std::vector<int16_t>& Pcm, int Rate, double Weak, uint32_t Seed)
{
	if (Rate <= 0) return;
	Weak = std::max(0.0, std::min(1.0, Weak));
	Noise N{Seed ? Seed : 0x9e3779b9u};
	const size_t Click = size_t(Rate * 0.04), Tail = size_t(Rate * 0.28);
	std::vector<double> X;
	X.reserve(Click + Pcm.size() + Tail);
	for (size_t I = 0; I < Click; ++I) X.push_back(0);
	for (int16_t S : Pcm) X.push_back(S / 32768.0);
	for (size_t I = 0; I < Tail; ++I) X.push_back(0);
	Biquad H1 = Biquad::Make(true, 320, Rate), H2 = Biquad::Make(true, 320, Rate);
	Biquad L1 = Biquad::Make(false, 2900, Rate), L2 = Biquad::Make(false, 2900, Rate);
	Biquad Nh = Biquad::Make(true, 400, Rate), Nl = Biquad::Make(false, 3500, Rate);
	const double Hiss = 0.012 + 0.05 * Weak;
	const double Drive = 2.2 + 1.5 * Weak;
	std::vector<int16_t> Out;
	Out.reserve(X.size());
	for (size_t I = 0; I < X.size(); ++I)
	{
		const double T = double(I) / Rate;
		// A weak signal fades in and out a little.
		const double Fade = 1.0 - Weak * 0.25 * (0.5 + 0.5 * std::sin(2 * Pi * 0.7 * T + Seed % 7));
		double V = L2.Run(L1.Run(H2.Run(H1.Run(X[I])))) * Fade;
		V = std::tanh(V * Drive) / std::tanh(Drive) * 0.8;
		double Hs = Nl.Run(Nh.Run(N.Next()));
		double Level = Hiss;
		if (I < Click) Level = I < Click / 4 ? 0.5 : 0.05;                                    // squelch opening
		else if (I >= X.size() - Tail) Level = 0.22 * (1.0 - double(I - (X.size() - Tail)) / Tail) + Hiss; // ... and its tail
		Out.push_back(ToS16(V + Hs * Level));
	}
	Pcm.swap(Out);
}

std::vector<int16_t> ToMono16(const float* Frames, int NumFrames, int Channels, int Rate, int OutRate)
{
	std::vector<int16_t> Out;
	if (!Frames || NumFrames <= 0 || Channels <= 0 || Rate <= 0 || OutRate <= 0) return Out;
	// Each out sample is the mean of the frames it covers (a box filter: plenty for speech).
	const double Step = double(Rate) / OutRate;
	const size_t Count = size_t(double(NumFrames) / Step);
	Out.reserve(Count);
	for (size_t I = 0; I < Count; ++I)
	{
		const int A = int(I * Step), B = std::max(A + 1, std::min(NumFrames, int((I + 1) * Step)));
		double Sum = 0;
		for (int F = A; F < B; ++F)
			for (int C = 0; C < Channels; ++C) Sum += Frames[size_t(F) * size_t(Channels) + size_t(C)];
		Out.push_back(ToS16(Sum / double((B - A) * Channels)));
	}
	return Out;
}

std::vector<uint8_t> Wav(const std::vector<int16_t>& Pcm, int Rate)
{
	std::vector<uint8_t> W;
	auto U32 = [&W](uint32_t V) {
		for (int I = 0; I < 4; ++I) W.push_back(uint8_t(V >> (8 * I)));
	};
	auto U16 = [&W](uint16_t V) {
		W.push_back(uint8_t(V));
		W.push_back(uint8_t(V >> 8));
	};
	auto Tag = [&W](const char* T) { W.insert(W.end(), T, T + 4); };
	const uint32_t Data = uint32_t(Pcm.size() * 2);
	Tag("RIFF");
	U32(36 + Data);
	Tag("WAVE");
	Tag("fmt ");
	U32(16);
	U16(1);
	U16(1);
	U32(uint32_t(Rate));
	U32(uint32_t(Rate) * 2);
	U16(2);
	U16(16);
	Tag("data");
	U32(Data);
	for (int16_t S : Pcm) U16(uint16_t(S));
	return W;
}

std::vector<uint8_t> MuLaw(const std::vector<int16_t>& Pcm)
{
	// (G.711: bias 132, clip 32635, sign and three exponent bits and four mantissa bits, all inverted.)
	std::vector<uint8_t> Out(Pcm.size());
	for (size_t I = 0; I < Pcm.size(); ++I)
	{
		int V = Pcm[I];
		const int Sign = V < 0 ? 0x80 : 0;
		if (V < 0) V = -V;
		V = std::min(V, 32635) + 132;
		int Exp = 7;
		for (int Mask = 0x4000; (V & Mask) == 0 && Exp > 0; Mask >>= 1) --Exp;
		const int Man = (V >> (Exp + 3)) & 0x0F;
		Out[I] = uint8_t(~(Sign | (Exp << 4) | Man));
	}
	return Out;
}

std::vector<int16_t> UnMuLaw(const uint8_t* Bytes, size_t Count)
{
	std::vector<int16_t> Out(Count);
	for (size_t I = 0; I < Count; ++I)
	{
		const int U = ~Bytes[I] & 0xFF;
		const int Exp = (U >> 4) & 0x07, Man = U & 0x0F;
		const int V = (((Man << 3) + 132) << Exp) - 132;
		Out[I] = int16_t((U & 0x80) ? -V : V);
	}
	return Out;
}

double Rms(const std::vector<int16_t>& Pcm, size_t From, size_t Count)
{
	const size_t End = std::min(Pcm.size(), Count == size_t(-1) ? Pcm.size() : From + Count);
	if (From >= End) return 0;
	double Sum = 0;
	for (size_t I = From; I < End; ++I) Sum += (Pcm[I] / 32768.0) * (Pcm[I] / 32768.0);
	return std::sqrt(Sum / double(End - From));
}
} // namespace DeadIronRadio
