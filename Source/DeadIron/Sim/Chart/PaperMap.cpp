#include "Chart/PaperMap.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronChart
{
namespace
{
// The ground's classes the sheet colours (Sim/Map/EstateGround.h EGroundClass).
bool IsWood(int C) { return C == 3 || C == 4; }
bool IsWater(int C) { return C == 9 || C == 11; }
bool IsHard(int C) { return C == 5 || C == 6 || C == 7 || C == 8 || C == 14; }

struct Ink
{
	double R, G, B;
};

void Stamp(Sheet& S, double Px, double Py, double Radius, const Ink& C, double A)
{
	const int R = int(std::ceil(Radius));
	for (int J = int(Py) - R; J <= int(Py) + R; ++J)
		for (int I = int(Px) - R; I <= int(Px) + R; ++I)
		{
			if (I < 0 || J < 0 || I >= S.Pixels || J >= S.Pixels) continue;
			const double D = std::hypot(I + 0.5 - Px, J + 0.5 - Py);
			const double Cover = std::clamp(Radius + 0.5 - D, 0.0, 1.0) * A;
			if (Cover <= 0) continue;
			uint8_t* P = &S.Rgba[(size_t(J) * size_t(S.Pixels) + size_t(I)) * 4];
			P[0] = uint8_t(std::lround(P[0] + (C.R - P[0]) * Cover));
			P[1] = uint8_t(std::lround(P[1] + (C.G - P[1]) * Cover));
			P[2] = uint8_t(std::lround(P[2] + (C.B - P[2]) * Cover));
		}
}

void DrawLine(Sheet& S, const DeadIronDirector::Line& L, double Width, const Ink& C, double A)
{
	const double Scale = S.Size / S.Pixels;
	for (size_t I = 1; I < L.Pts.size(); ++I)
	{
		double U0, V0, U1, V1;
		S.ToSheet(L.Pts[I - 1].X, L.Pts[I - 1].Z, U0, V0);
		S.ToSheet(L.Pts[I].X, L.Pts[I].Z, U1, V1);
		const double X0 = U0 * S.Pixels, Y0 = V0 * S.Pixels, X1 = U1 * S.Pixels, Y1 = V1 * S.Pixels;
		const double Len = std::hypot(X1 - X0, Y1 - Y0);
		const int Steps = std::max(1, int(std::ceil(Len / 0.5)));
		for (int K = 0; K <= Steps; ++K) Stamp(S, X0 + (X1 - X0) * K / Steps, Y0 + (Y1 - Y0) * K / Steps, std::max(0.6, Width / Scale * 0.5), C, A);
	}
}
// A line in dashes: Dash px drawn, Gap px left, carried on round the bends (the sheet's own pixels).
void DrawDashed(Sheet& S, const DeadIronDirector::Line& L, double Width, const Ink& C, double A, double Dash, double Gap)
{
	const double Scale = S.Size / S.Pixels;
	double Phase = 0;
	for (size_t I = 1; I < L.Pts.size(); ++I)
	{
		double U0, V0, U1, V1;
		S.ToSheet(L.Pts[I - 1].X, L.Pts[I - 1].Z, U0, V0);
		S.ToSheet(L.Pts[I].X, L.Pts[I].Z, U1, V1);
		const double X0 = U0 * S.Pixels, Y0 = V0 * S.Pixels, X1 = U1 * S.Pixels, Y1 = V1 * S.Pixels;
		const double Len = std::hypot(X1 - X0, Y1 - Y0);
		const int Steps = std::max(1, int(std::ceil(Len / 0.5)));
		for (int K = 0; K < Steps; ++K)
		{
			if (std::fmod(Phase, Dash + Gap) < Dash)
				Stamp(S, X0 + (X1 - X0) * K / Steps, Y0 + (Y1 - Y0) * K / Steps, std::max(0.5, Width / Scale * 0.5), C, A);
			Phase += Len / Steps;
		}
	}
}
} // namespace

void PrintTuning::Read(const DeadIronSim::Json& J)
{
	Pixels = int(J.Num("pixels", Pixels));
	Contour = J.Num("contour", Contour);
	TintTop = J.Num("tintTop", TintTop);
	WetFrom = J.Num("wetFrom", WetFrom);
}

void Print(const DeadIronDirector::IGround& G, const DeadIronDirector::Features& F, double X0, double Z0, double Size, const PrintTuning& T, Sheet& Out)
{
	const int N = std::max(16, T.Pixels);
	Out.Pixels = N;
	Out.X0 = X0;
	Out.Z0 = Z0;
	Out.Size = Size;
	Out.Rgba.assign(size_t(N) * size_t(N) * 4, 255);
	const double Scale = Size / N;
	// The heights at every pixel's middle (and one more each way, for the shading and contours).
	const int M = N + 2;
	std::vector<float> H(size_t(M) * size_t(M));
	for (int J = 0; J < M; ++J)
		for (int I = 0; I < M; ++I) H[size_t(J) * M + size_t(I)] = float(G.Height(X0 + (I - 0.5) * Scale, Z0 + (J - 0.5) * Scale));
	auto Hat = [&](int I, int J) { return double(H[size_t(J + 1) * M + size_t(I + 1)]); };
	const double Contour = std::max(1.0, T.Contour);
	for (int J = 0; J < N; ++J)
		for (int I = 0; I < N; ++I)
		{
			const double X = X0 + (I + 0.5) * Scale, Z = Z0 + (J + 0.5) * Scale;
			const double E = Hat(I, J);
			const int C = G.Class(X, Z);
			uint8_t* P = &Out.Rgba[(size_t(J) * size_t(N) + size_t(I)) * 4];
			if (E < F.SeaLevel || IsWater(C))
			{
				P[0] = 176;
				P[1] = 204;
				P[2] = 214;
				P[3] = 255;
				continue;
			}
			// Height tint.
			const double Tt = std::min(1.0, E / std::max(60.0, T.TintTop));
			double R = 214 + 22 * Tt - 30 * Tt * Tt, Gg = 222 - 30 * Tt - 30 * Tt * Tt, B = 180 - 60 * Tt;
			if (IsWood(C))
			{
				R *= 0.72;
				Gg *= 0.86;
				B *= 0.7;
			}
			// Wet ground: bluer the softer.
			const double Wet = std::clamp((G.Softness(X, Z) - T.WetFrom) / (0.9 - T.WetFrom), 0.0, 1.0);
			if (!IsHard(C))
			{
				R += (120 - R) * Wet * 0.45;
				Gg += (160 - Gg) * Wet * 0.45;
				B += (190 - B) * Wet * 0.45;
			}
			// Hill shading: the slope towards the north-west is lit.
			const double Light = ((Hat(I + 1, J) - Hat(I - 1, J)) + (Hat(I, J + 1) - Hat(I, J - 1))) / (2 * Scale);
			const double Shade = std::clamp(1 + Light * 0.9, 0.62, 1.18);
			R *= Shade;
			Gg *= Shade;
			B *= Shade;
			// Contours.
			const double L0 = std::floor(E / Contour), L1 = std::floor(Hat(I + 1, J) / Contour), L2 = std::floor(Hat(I, J + 1) / Contour);
			if (L0 != L1 || L0 != L2)
			{
				const double Top = std::max(L0, std::max(L1, L2));
				const double A = std::fmod(Top, 5.0) == 0 ? 0.55 : 0.28;
				R += (140 - R) * A;
				Gg += (96 - Gg) * A;
				B += (60 - B) * A;
			}
			P[0] = uint8_t(std::clamp(R, 0.0, 255.0));
			P[1] = uint8_t(std::clamp(Gg, 0.0, 255.0));
			P[2] = uint8_t(std::clamp(B, 0.0, 255.0));
			P[3] = 255;
		}
	// The trails under the burns (a footpath's dashes, a sheep trail's faint dots: Docs/Trails.md), then the burns, then
	// the ways over them.
	for (const DeadIronDirector::Line& L : F.Trails)
	{
		const bool bSheep = L.Kind == "sheep";
		DrawDashed(Out, L, bSheep ? 3.0 : 6.0, bSheep ? Ink{110, 80, 50} : Ink{40, 36, 30}, bSheep ? 0.4 : 0.9,
		           bSheep ? 1.2 : 3.0, bSheep ? 2.4 : 2.0);
	}
	for (const DeadIronDirector::Line& L : F.Streams) DrawLine(Out, L, std::max(L.Width, 3.0) * 1.6, {79, 143, 176}, 0.9);
	for (const DeadIronDirector::Line& L : F.Ways)
	{
		const bool bRoad = L.Kind == "secondary" || L.Kind == "unclassified" || L.Kind == "residential";
		DrawLine(Out, L, bRoad ? 14.0 : 9.0, bRoad ? Ink{176, 52, 40} : Ink{40, 36, 30}, 0.95);
	}
}
} // namespace DeadIronChart
