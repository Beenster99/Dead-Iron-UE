#include "Kit/Fluids.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <functional>

namespace DeadIronFluid
{
namespace
{
constexpr double Pi = 3.14159265358979323846;

Vec Sub(const Vec& A, const Vec& B) { return {A.X - B.X, A.Y - B.Y, A.Z - B.Z}; }
Vec AddV(const Vec& A, const Vec& B) { return {A.X + B.X, A.Y + B.Y, A.Z + B.Z}; }
Vec Mul(const Vec& A, double K) { return {A.X * K, A.Y * K, A.Z * K}; }
double Dot(const Vec& A, const Vec& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
Vec Cross(const Vec& A, const Vec& B) { return {A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X}; }
double Len(const Vec& A) { return std::sqrt(Dot(A, A)); }
Vec Unit(const Vec& A, const Vec& Else = {0, 0, 1})
{
	const double L = Len(A);
	return L > 1e-9 ? Mul(A, 1.0 / L) : Else;
}
double Lerp(double A, double B, double T) { return A + (B - A) * T; }
double Clamp(double V, double Lo, double Hi) { return V < Lo ? Lo : (V > Hi ? Hi : V); }
double Sign(double V) { return V > 0 ? 1.0 : (V < 0 ? -1.0 : 0.0); }

using LabelFn = std::function<float(const Vec&)>;
float NoLabel(const Vec&) { return 0.0f; }

// A lofted surface through Rings (bottom first), Seg segments round; closed at the bottom and top with
// flat caps if asked. Normals point out (in, if bInside: the inside of an open pan).
void Loft(Geo& G, const std::vector<Ring>& Rings, int Seg, bool bInside, bool bCapBottom, bool bCapTop, const LabelFn& LabelOf)
{
	const int NR = int(Rings.size());
	if (NR < 2) return;
	const int Base = int(G.P.size());
	std::vector<Vec> Grid(size_t(NR * Seg));
	for (int I = 0; I < NR; ++I)
		for (int J = 0; J < Seg; ++J)
		{
			double X, Y;
			SuperPoint(Rings[size_t(I)], 2.0 * Pi * J / Seg, X, Y);
			Grid[size_t(I * Seg + J)] = {X, Y, Rings[size_t(I)].Z};
		}
	auto At = [&Grid, Seg](int I, int J) { return Grid[size_t(I * Seg + ((J % Seg) + Seg) % Seg)]; };
	const double Height = std::max(Rings.back().Z - Rings.front().Z, 1.0);
	for (int I = 0; I < NR; ++I)
		for (int J = 0; J <= Seg; ++J) // (the seam twice, for the UVs)
		{
			const Vec Pos = At(I, J);
			const Vec Du = Sub(At(I, J + 1), At(I, J - 1));
			const Vec Dv = Sub(At(std::min(I + 1, NR - 1), J), At(std::max(I - 1, 0), J));
			Vec Nrm = Unit(Cross(Du, Dv), {0, 0, I == 0 ? -1.0 : 1.0});
			// Out from the ring's middle (a degenerate ring's cross product can come out either way).
			const Vec Mid{Rings[size_t(I)].OffX, Rings[size_t(I)].OffY, Pos.Z};
			const Vec Out = Sub(Pos, Mid);
			if (Dot(Nrm, Out) < 0.0 && Dot(Out, Out) > 0.01) Nrm = Mul(Nrm, -1.0);
			if (bInside) Nrm = Mul(Nrm, -1.0);
			G.Add(Pos, Nrm, float(J) / float(Seg), float((Pos.Z - Rings.front().Z) / Height), LabelOf(Pos));
		}
	const int Row = Seg + 1;
	for (int I = 0; I + 1 < NR; ++I)
		for (int J = 0; J < Seg; ++J)
		{
			const int A = Base + I * Row + J, B = A + 1, C = A + Row, D = C + 1;
			G.Tri(A, B, D);
			G.Tri(A, D, C);
		}
	auto CapEnd = [&](int I, double Up) {
		const Vec Nrm{0.0, 0.0, bInside ? -Up : Up};
		const Ring& R = Rings[size_t(I)];
		const Vec MidP{R.OffX, R.OffY, R.Z};
		const int Mid = G.Add(MidP, Nrm, 0.5f, 0.5f, LabelOf(MidP));
		const int First = int(G.P.size());
		for (int J = 0; J < Seg; ++J)
		{
			const Vec Pos = At(I, J);
			G.Add(Pos, Nrm, 0.5f + float(Pos.X - R.OffX) * 0.02f, 0.5f + float(Pos.Y - R.OffY) * 0.02f, LabelOf(Pos));
		}
		for (int J = 0; J < Seg; ++J) G.Tri(Mid, First + J, First + (J + 1) % Seg);
	};
	if (bCapBottom) CapEnd(0, -1.0);
	if (bCapTop) CapEnd(NR - 1, 1.0);
}

void Loft(Geo& G, const std::vector<Ring>& Rings, int Seg, bool bInside = false, bool bCapBottom = true, bool bCapTop = true)
{
	Loft(G, Rings, Seg, bInside, bCapBottom, bCapTop, NoLabel);
}

// A round tube of Radius along Points (a handle), its ends capped.
void Tube(Geo& G, const std::vector<Vec>& Points, double Radius, int Sides = 12)
{
	const int NP = int(Points.size());
	if (NP < 2) return;
	const int Base = int(G.P.size());
	// Frames carried along the line (parallel transport), so the tube doesn't twist.
	const Vec Along = Unit(Sub(Points[1], Points[0]));
	Vec Side = Unit(Cross(Along, std::fabs(Along.Z) < 0.9 ? Vec{0, 0, 1} : Vec{1, 0, 0}));
	for (int I = 0; I < NP; ++I)
	{
		const Vec Next = I + 1 < NP ? Sub(Points[size_t(I + 1)], Points[size_t(I)]) : Sub(Points[size_t(I)], Points[size_t(I - 1)]);
		const Vec Prev = I > 0 ? Sub(Points[size_t(I)], Points[size_t(I - 1)]) : Next;
		const Vec Dir = Unit(AddV(Unit(Next), Unit(Prev)));
		Side = Unit(Sub(Side, Mul(Dir, Dot(Side, Dir))));
		const Vec Up = Cross(Dir, Side);
		for (int K = 0; K <= Sides; ++K)
		{
			const double A = 2.0 * Pi * K / Sides;
			const Vec Nrm = AddV(Mul(Side, std::cos(A)), Mul(Up, std::sin(A)));
			G.Add(AddV(Points[size_t(I)], Mul(Nrm, Radius)), Nrm, float(K) / float(Sides), float(I) / float(NP - 1));
		}
	}
	const int Row = Sides + 1;
	for (int I = 0; I + 1 < NP; ++I)
		for (int K = 0; K < Sides; ++K)
		{
			const int A = Base + I * Row + K, B = A + 1, C = A + Row, D = C + 1;
			G.Tri(A, B, D);
			G.Tri(A, D, C);
		}
	for (int End = 0; End < 2; ++End)
	{
		const int I = End == 0 ? 0 : NP - 1;
		const Vec Dir = Unit(End == 0 ? Sub(Points[0], Points[1]) : Sub(Points[size_t(NP - 1)], Points[size_t(NP - 2)]));
		const int Mid = G.Add(Points[size_t(I)], Dir, 0.5f, 0.5f);
		const int First = int(G.P.size());
		for (int K = 0; K < Sides; ++K)
		{
			const Vec V = G.P[size_t(Base + I * Row + K)]; // (copied first: Add grows P)
			G.Add(V, Dir, 0.0f, 0.0f);
		}
		for (int K = 0; K < Sides; ++K) G.Tri(Mid, First + K, First + (K + 1) % Sides);
	}
}

// A plain cylinder (a cap, a neck) standing on Bottom, Height tall, its edges rounded a little.
void Cylinder(Geo& G, const Vec& Bottom, double Radius, double Height, int Seg = 24, double TopRadius = -1.0)
{
	Ring A;
	A.Z = Bottom.Z;
	A.A = A.B = Radius;
	A.OffX = Bottom.X;
	A.OffY = Bottom.Y;
	Ring B = A;
	B.Z = Bottom.Z + Height;
	if (TopRadius > 0.0) B.A = B.B = TopRadius;
	Ring A1 = A, B1 = B;
	A1.Z += std::min(0.15, Height * 0.1);
	B1.Z -= std::min(0.15, Height * 0.1);
	Ring A0 = A, B2 = B;
	A0.A = A0.B = Radius - 0.12;
	B2.A = B2.B = B.A - 0.12;
	Loft(G, {A0, A1, B1, B2}, Seg);
}

// A body with a rounded foot: rings up from the floor round a bevel of radius Bevel, then Above.
std::vector<Ring> Footed(double A, double B, double Exp, double Bevel, const std::vector<Ring>& Above)
{
	std::vector<Ring> Out;
	for (int K = 0; K <= 3; ++K)
	{
		const double Phi = 0.5 * Pi * K / 3.0;
		Ring R;
		R.Z = Bevel * (1.0 - std::cos(Phi));
		const double In = Bevel * (1.0 - std::sin(Phi));
		R.A = A - In;
		R.B = B - In;
		R.Exp = Exp;
		Out.push_back(R);
	}
	Out.insert(Out.end(), Above.begin(), Above.end());
	return Out;
}

// The inside of a lofted body, Wall in from it everywhere (on a rounded foot or shoulder too: each
// ring is in from the narrowest of the body within Wall of its height), from Bottom up to Top.
std::vector<Ring> Inset(const std::vector<Ring>& Rings, double Wall, double Bottom, double Top)
{
	std::vector<Ring> Out;
	if (Rings.empty() || Top <= Bottom) return Out;
	std::vector<double> Zs{Bottom};
	for (const Ring& R0 : Rings)
		if (R0.Z > Bottom + 0.05 && R0.Z < Top - 0.05) Zs.push_back(R0.Z);
	Zs.push_back(Top);
	for (const double Z : Zs)
	{
		Ring R = RingAt(Rings, Z);
		double MinA = R.A, MinB = R.B;
		for (const double Dz : {-Wall, -Wall * 0.5, Wall * 0.5, Wall})
		{
			const Ring Near = RingAt(Rings, Z + Dz);
			MinA = std::min(MinA, Near.A);
			MinB = std::min(MinB, Near.B);
		}
		R.A = std::max(MinA - Wall, 0.2);
		R.B = std::max(MinB - Wall, 0.2);
		Out.push_back(R);
	}
	return Out;
}

Ring MakeRing(double Z, double A, double B, double Exp, double OffX = 0.0)
{
	Ring R;
	R.Z = Z;
	R.A = A;
	R.B = B;
	R.Exp = Exp;
	R.OffX = OffX;
	return R;
}

void JerryCan(double Litres, Vessel& V)
{
	// L:W:H 0.85:0.42:1, a plastic diesel can: flat sides, a bridge handle on top, the spout at the front.
	const double Vol = Litres * 1000.0 * 1.35;
	const double H = std::cbrt(Vol / (0.85 * 0.42)), A = 0.85 * H * 0.5, B = 0.42 * H * 0.5;
	std::vector<Ring> Up{MakeRing(H * 0.5, A, B, 5.0), MakeRing(H - 3.0, A, B, 5.0), MakeRing(H - 1.3, A - 0.6, B - 0.6, 5.0),
		MakeRing(H - 0.4, A - 1.6, B - 1.4, 5.0), MakeRing(H, A - 2.8, B - 2.3, 5.0)};
	V.Body = Footed(A, B, 5.0, 1.4, Up);
	Loft(V.Shell, V.Body, 64);
	std::vector<Vec> Handle;
	const double HX0 = -A * 0.62, HX1 = A * 0.05, Rise = std::max(3.2, H * 0.12);
	for (int K = 0; K <= 10; ++K)
	{
		const double U = K / 10.0;
		Handle.push_back({Lerp(HX0, HX1, U), 0.0, H - 0.6 + Rise * std::pow(std::sin(Pi * U), 0.45)});
	}
	Tube(V.Shell, Handle, std::max(0.9, H * 0.032));
	const Vec Spout{A * 0.58, 0.0, H - 1.2};
	const double NeckR = std::max(1.6, H * 0.055);
	Cylinder(V.Shell, Spout, NeckR, 2.6);
	Cylinder(V.Cap, {Spout.X, Spout.Y, Spout.Z + 2.4}, std::max(1.9, H * 0.065), 2.2);
	V.Spout = {Spout.X, Spout.Y, Spout.Z + 2.6};
	V.SpoutRadius = NeckR - 0.3;
	V.Inner = Inset(V.Body, 0.3, 0.3, H - 0.8);
	Loft(V.Liquid, V.Inner, 64);
}

void WaterBottle(double Litres, Vessel& V)
{
	// A big square bottle (L:W:H 0.7:0.7:1, Torque Shed UE's race jug), its neck at the front, a handle
	// moulded in at the back.
	// (Room for the air at the top and the plastic: what it holds fits under its shoulder.)
	const double Vol = Litres * 1000.0 * 1.42;
	const double H = std::cbrt(Vol / (0.7 * 0.7)), A = 0.35 * H, B = 0.35 * H;
	const double NeckX = A * 0.45, NeckR = std::max(2.0, H * 0.06);
	std::vector<Ring> Up{MakeRing(H * 0.6, A, B, 3.5), MakeRing(H * 0.78, A, B, 3.5), MakeRing(H * 0.86, A * 0.82, B * 0.82, 3.2, NeckX * 0.2),
		MakeRing(H * 0.93, A * 0.5, B * 0.5, 2.6, NeckX * 0.6), MakeRing(H * 0.97, NeckR + 0.6, NeckR + 0.6, 2.0, NeckX), MakeRing(H, NeckR, NeckR, 2.0, NeckX)};
	V.Body = Footed(A, B, 3.5, 1.5, Up);
	Loft(V.Shell, V.Body, 64);
	std::vector<Vec> Handle;
	for (int K = 0; K <= 10; ++K)
	{
		const double U = K / 10.0;
		Handle.push_back({-A * 0.55 - std::sin(Pi * U) * H * 0.12, 0.0, H * 0.62 + (H * 0.28) * U});
	}
	Tube(V.Shell, Handle, std::max(1.0, H * 0.03));
	Cylinder(V.Cap, {NeckX, 0.0, H - 0.2}, NeckR + 0.35, 2.4);
	V.Spout = {NeckX, 0.0, H};
	V.SpoutRadius = NeckR - 0.3;
	V.Inner = Inset(V.Body, 0.3, 0.3, H * 0.86);
	Loft(V.Liquid, V.Inner, 64);
}

void OilBottle(double Litres, Vessel& V)
{
	// L:W:H 0.68:0.42:1: a label round the middle with a clear strip down its left side, a shoulder rising
	// to the neck at the front, and the handle moulded into the back.
	const double Vol = Litres * 1000.0 * 1.45;
	const double H = std::cbrt(Vol / (0.68 * 0.42)), A = 0.34 * H, B = 0.21 * H;
	const double NeckX = A * 0.5, NeckR = std::max(1.6, H * 0.065);
	std::vector<Ring> Up{MakeRing(H * 0.5, A, B, 4.5), MakeRing(H * 0.74, A, B, 4.5), MakeRing(H * 0.82, A * 0.86, B * 0.9, 4.0, NeckX * 0.15),
		MakeRing(H * 0.9, A * 0.55, B * 0.7, 3.0, NeckX * 0.5), MakeRing(H * 0.955, NeckR + 0.8, NeckR + 0.6, 2.2, NeckX * 0.92), MakeRing(H, NeckR, NeckR, 2.0, NeckX)};
	V.Body = Footed(A, B, 4.5, 1.2, Up);
	const double LabelLo = H * 0.12, LabelHi = H * 0.68;
	Loft(V.Shell, V.Body, 72, false, true, true, [=](const Vec& P) {
		if (P.Z < LabelLo || P.Z > LabelHi) return 0.0f;
		// The clear strip: down the left side (-y), a fifth of the bottle's length wide.
		if (P.Y < 0.0 && std::fabs(P.X) < A * 0.22) return 0.0f;
		return 1.0f;
	});
	std::vector<Vec> Handle;
	for (int K = 0; K <= 12; ++K)
	{
		const double U = K / 12.0;
		Handle.push_back({-A + 0.6 - std::sin(Pi * U) * H * 0.11, 0.0, H * 0.5 + H * 0.3 * U});
	}
	Tube(V.Shell, Handle, std::max(1.0, H * 0.034));
	Cylinder(V.Cap, {NeckX, 0.0, H - 0.3}, NeckR + 0.35, 2.4);
	V.Spout = {NeckX, 0.0, H};
	V.SpoutRadius = NeckR - 0.3;
	V.Inner = Inset(V.Body, 0.25, 0.25, H * 0.82);
	Loft(V.Liquid, V.Inner, 72);
}

void DrainTub(double Litres, Vessel& V)
{
	// A round tub (as wide as about four times its height) that slides under a sump: gently sloped sides,
	// open at the top, a rolled lip round it. What it holds fits below the lip with a hand's breadth to spare.
	const double Vol = Litres * 1000.0 * 1.45;
	const double R = std::cbrt(Vol / (Pi * 0.56)), H = 0.56 * R;
	std::vector<Ring> Up{MakeRing(H * 0.5, R * 0.95, R * 0.95, 2.0), MakeRing(H, R, R, 2.0)};
	V.Body = Footed(R * 0.9, R * 0.9, 2.0, 1.6, Up);
	Loft(V.Shell, V.Body, 64, false, true, false);
	// The lip, rolled round its top.
	std::vector<Vec> Lip;
	for (int K = 0; K <= 64; ++K)
	{
		const double T = 2.0 * Pi * K / 64.0;
		Lip.push_back({(R + 0.5) * std::cos(T), (R + 0.5) * std::sin(T), H});
	}
	Tube(V.Shell, Lip, 0.7, 8);
	// Its inside: a wall facing in and a floor a few millimetres up from its bottom, so that looking into
	// the open tub you see its own floor, never its underside in the floor's plane (0.11.0: the ground
	// flickered through it). A little outside the fluid's own surface, so the two never meet.
	Loft(V.Shell, Inset(V.Body, 0.25, 0.25, H), 64, true, true, false);
	V.Spout = {R + 0.5, 0.0, H + 0.4};
	V.SpoutRadius = 3.0;
	V.Inner = Inset(V.Body, 0.5, 0.5, H - 1.5);
	Loft(V.Liquid, V.Inner, 64);
}

void WasteDrum(double Litres, Vessel& V)
{
	// An upright drum (a little taller than twice as wide) with a broad funnel moulded into its top, off
	// to its front, and a bung beside it; two ribs round its middle to hold it by.
	const double Vol = Litres * 1000.0 * 1.12;
	const double R = std::cbrt(Vol / (Pi * 2.3)), H = 2.3 * R;
	std::vector<Ring> Up{MakeRing(H * 0.32, R, R, 2.0), MakeRing(H * 0.335, R + 0.6, R + 0.6, 2.0), MakeRing(H * 0.35, R, R, 2.0),
		MakeRing(H * 0.65, R, R, 2.0), MakeRing(H * 0.665, R + 0.6, R + 0.6, 2.0), MakeRing(H * 0.68, R, R, 2.0), MakeRing(H - 1.5, R, R, 2.0),
		MakeRing(H, R - 1.5, R - 1.5, 2.0)};
	V.Body = Footed(R, R, 2.0, 1.5, Up);
	Loft(V.Shell, V.Body, 64);
	// The funnel: a cone opening upward from its neck in the top.
	const Vec Neck{R * 0.35, 0.0, H - 0.2};
	const double NeckR = std::max(2.5, R * 0.14), Mouth = std::max(6.0, R * 0.42);
	Cylinder(V.Shell, Neck, NeckR, 4.0, 32, Mouth);
	// The bung, at the back.
	Cylinder(V.Shell, {-R * 0.5, 0.0, H - 0.2}, std::max(1.8, R * 0.09), 1.2, 16);
	V.Spout = {Neck.X, 0.0, Neck.Z + 4.0};
	V.SpoutRadius = Mouth - 0.5;
	V.Inner = Inset(V.Body, 0.35, 0.35, H - 1.6);
	Loft(V.Liquid, V.Inner, 64);
}

// The fill to surface height curve of a lofted inside (equal volumes between samples); its volume (cm^3).
double FillCurve(const std::vector<Ring>& Inner, std::vector<double>& Out)
{
	Out.clear();
	if (Inner.size() < 2) return 0.0;
	std::vector<double> Z{Inner[0].Z}, Vol{0.0};
	double Sum = 0.0;
	for (size_t I = 1; I < Inner.size(); ++I)
	{
		const double H = Inner[I].Z - Inner[I - 1].Z;
		if (H <= 0.0) continue;
		Sum += 0.5 * (RingArea(Inner[I]) + RingArea(Inner[I - 1])) * H;
		Z.push_back(Inner[I].Z);
		Vol.push_back(Sum);
	}
	const int Steps = 32;
	size_t Seg = 1;
	for (int S = 0; S <= Steps; ++S)
	{
		const double Want = Sum * S / Steps;
		while (Seg < Vol.size() - 1 && Vol[Seg] < Want) ++Seg;
		const size_t Hi = std::min(Seg, Vol.size() - 1);
		const double V0 = Vol[Seg - 1], V1 = Vol[Hi];
		const double T = V1 > V0 ? Clamp((Want - V0) / (V1 - V0), 0.0, 1.0) : 1.0;
		Out.push_back(Lerp(Z[Seg - 1], Z[Hi], T));
	}
	return Sum;
}
} // namespace

int Geo::Add(const Vec& Pos, const Vec& Nrm, float Uu, float Vv, float L)
{
	P.push_back(Pos);
	N.push_back(Nrm);
	U.push_back(Uu);
	V.push_back(Vv);
	Label.push_back(L);
	return int(P.size()) - 1;
}

void Geo::Tri(int A, int B, int C)
{
	if (A == B || B == C || A == C) return;
	const Vec& Pa = P[size_t(A)];
	// Unreal's front face is -(P1 - P0) x (P2 - P0): turn each triangle to face the way its normals do.
	const Vec Face = Mul(Cross(Sub(P[size_t(B)], Pa), Sub(P[size_t(C)], Pa)), -1.0);
	if (Dot(Face, Face) < 1e-12) return;
	const Vec Ns = AddV(AddV(N[size_t(A)], N[size_t(B)]), N[size_t(C)]);
	if (Dot(Face, Ns) < 0.0) std::swap(B, C);
	T.push_back(A);
	T.push_back(B);
	T.push_back(C);
}

void SuperPoint(const Ring& R, double T, double& X, double& Y)
{
	const double C = std::cos(T), S = std::sin(T);
	const double E = 2.0 / std::max(R.Exp, 1.0);
	X = R.OffX + R.A * Sign(C) * std::pow(std::fabs(C), E);
	Y = R.OffY + R.B * Sign(S) * std::pow(std::fabs(S), E);
}

double RingArea(const Ring& R)
{
	const int K = 96;
	double Area = 0.0, Px, Py;
	SuperPoint(R, 0.0, Px, Py);
	Px -= R.OffX;
	Py -= R.OffY;
	for (int I = 1; I <= K; ++I)
	{
		double Qx, Qy;
		SuperPoint(R, 2.0 * Pi * I / K, Qx, Qy);
		Qx -= R.OffX;
		Qy -= R.OffY;
		Area += 0.5 * (Px * Qy - Qx * Py);
		Px = Qx;
		Py = Qy;
	}
	return std::fabs(Area);
}

Ring RingAt(const std::vector<Ring>& Rings, double Z)
{
	if (Rings.empty()) return Ring();
	if (Z <= Rings.front().Z)
	{
		Ring R = Rings.front();
		R.Z = Z;
		return R;
	}
	for (size_t I = 0; I + 1 < Rings.size(); ++I)
	{
		const Ring& Lo = Rings[I];
		const Ring& Hi = Rings[I + 1];
		if (Z > Hi.Z) continue;
		const double T = Hi.Z - Lo.Z > 1e-6 ? (Z - Lo.Z) / (Hi.Z - Lo.Z) : 1.0;
		Ring R = Lo;
		R.Z = Z;
		R.A = Lerp(Lo.A, Hi.A, T);
		R.B = Lerp(Lo.B, Hi.B, T);
		R.Exp = Lerp(Lo.Exp, Hi.Exp, T);
		R.OffX = Lerp(Lo.OffX, Hi.OffX, T);
		R.OffY = Lerp(Lo.OffY, Hi.OffY, T);
		return R;
	}
	Ring R = Rings.back();
	R.Z = Z;
	return R;
}

EShape ShapeOf(const std::string& Kind)
{
	// (Any case: an Unreal name keeps the case it was first made with, "Water" as like as "water".)
	std::string K = Kind;
	for (char& C : K) C = char(std::tolower(static_cast<unsigned char>(C)));
	if (K == "jerry" || K == "petrol") return EShape::JerryCan;
	if (K == "water") return EShape::WaterBottle;
	if (K == "engineoil") return EShape::OilBottle;
	// (Gear oil and brake fluid come in smaller bottles of the same shape: Docs/RunningGear.md.)
	if (K == "gearoil" || K == "brakefluid") return EShape::OilBottle;
	if (K == "draintub") return EShape::DrainTub;
	if (K == "wastedrum") return EShape::WasteDrum;
	return EShape::None;
}

bool Build(const std::string& Kind, double Litres, Vessel& Out)
{
	Out = Vessel();
	Out.Shape = ShapeOf(Kind);
	Out.Litres = Litres;
	if (Out.Shape == EShape::None || Litres <= 0.0) return false;
	switch (Out.Shape)
	{
	case EShape::JerryCan: JerryCan(Litres, Out); break;
	case EShape::WaterBottle: WaterBottle(Litres, Out); break;
	case EShape::DrainTub: DrainTub(Litres, Out); break;
	case EShape::WasteDrum: WasteDrum(Litres, Out); break;
	default: OilBottle(Litres, Out); break;
	}
	Out.InnerLitres = FillCurve(Out.Inner, Out.HeightAt) / 1000.0;
	if (!Out.Inner.empty())
	{
		Out.AxisX = Out.Inner.front().OffX;
		Out.AxisY = Out.Inner.front().OffY;
	}
	// A wide can swings slower than a little bottle (f ~ 1 / sqrt of its size).
	double Width = 10.0;
	for (const Ring& R : Out.Inner) Width = std::max(Width, 2.0 * std::max(R.A, R.B));
	Out.Freq = Clamp(5.5 / std::sqrt(Width), 0.7, 2.2);
	return !Out.Shell.Empty() && !Out.Liquid.Empty() && Out.HeightAt.size() == 33;
}

double SurfaceHeight(const Vessel& V, double Fill)
{
	if (V.HeightAt.size() < 2) return 0.0;
	const double F = Clamp(Fill, 0.0, 1.0) * double(V.HeightAt.size() - 1);
	const size_t I = std::min(size_t(std::floor(F)), V.HeightAt.size() - 2);
	return Lerp(V.HeightAt[I], V.HeightAt[I + 1], F - double(I));
}

double CapHeight(double Radius) { return std::max(2.4, Radius * 0.7) + std::max(1.0, Radius * 0.28); }

void CapShape(double Radius, Geo& Out)
{
	// A drum, knurled by many segments, and the bar across its top to grip it by (liveParts.ts: the
	// drum 3.4 cm tall, the bar 2.3 radii long, 1.4 cm tall and 2.4 wide).
	const double Drum = std::max(2.4, Radius * 0.7);
	Cylinder(Out, {0.0, 0.0, 0.0}, Radius, Drum, 32);
	const double BarH = std::max(1.0, Radius * 0.28), BarL = Radius * 2.3, BarW = std::max(1.2, Radius * 0.5);
	// The bar: a rounded box along x on top of the drum (rounded rectangles stacked up).
	std::vector<Ring> Bar;
	auto R = [&](double Z, double A, double B) { return MakeRing(Z, A, B, 6.0); };
	Bar.push_back(R(Drum - 0.05, BarL * 0.5 - 0.2, BarW * 0.5 - 0.2));
	Bar.push_back(R(Drum + 0.15, BarL * 0.5, BarW * 0.5));
	Bar.push_back(R(Drum + BarH - 0.15, BarL * 0.5, BarW * 0.5));
	Bar.push_back(R(Drum + BarH, BarL * 0.5 - 0.2, BarW * 0.5 - 0.2));
	Loft(Out, Bar, 24);
}

Vec StepSlosh(Slosh& S, const Vec& Pos, double Dt, double Freq)
{
	const double Step = Clamp(Dt, 1.0 / 240.0, 0.05);
	S.Clock += Step;
	if (!S.bStarted)
	{
		S.bStarted = true;
		S.LastPos = Pos;
		S.LastVel = Vec();
	}
	// Feel it accelerate: the surface leans against it (its normal along gravity less the acceleration),
	// a damped swing that overshoots and settles.
	const Vec Vel = Mul(Sub(Pos, S.LastPos), 1.0 / Step);
	Vec Acc = Mul(Sub(Vel, S.LastVel), 1.0 / Step);
	S.LastPos = Pos;
	S.LastVel = Vel;
	if (Len(Vel) > 2000.0) Acc = Vec(); // (teleported: put down somewhere, picked up across the shed)
	const double AL = Len(Acc);
	if (AL > 1500.0) Acc = Mul(Acc, 1500.0 / AL);
	const double TX = Acc.X / 980.0, TY = Acc.Y / 980.0;
	const double W = 2.0 * Pi * Freq;
	const double Damp = 2.0 * 0.11 * W;
	S.RateX += (W * W * (TX - S.TiltX) - Damp * S.RateX) * Step;
	S.RateY += (W * W * (TY - S.TiltY) - Damp * S.RateY) * Step;
	S.TiltX = Clamp(S.TiltX + S.RateX * Step, -0.7, 0.7);
	S.TiltY = Clamp(S.TiltY + S.RateY * Step, -0.7, 0.7);
	// A faint shiver on the surface while it settles.
	const double Shiver = std::min(Swinging(S), 1.0) * 0.015;
	return Unit({S.TiltX + std::sin(S.Clock * 9.1) * Shiver, S.TiltY + std::cos(S.Clock * 7.3) * Shiver, 1.0});
}

double Swinging(const Slosh& S) { return std::sqrt(S.RateX * S.RateX + S.RateY * S.RateY); }

void BoxShape(Geo& Out)
{
	// Six faces, each its own four corners so its edges stay sharp.
	const double H = 50.0;
	const Vec Axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
	for (int a = 0; a < 3; ++a)
		for (const double Sgn : {1.0, -1.0})
		{
			const Vec Nn = Mul(Axes[a], Sgn), U = Axes[(a + 1) % 3], V = Axes[(a + 2) % 3];
			int I[4];
			for (int k = 0; k < 4; ++k)
			{
				const double Su = (k == 1 || k == 2) ? 1.0 : -1.0, Sv = (k >= 2) ? 1.0 : -1.0;
				const Vec P = AddV(AddV(Mul(Nn, H), Mul(U, Su * H)), Mul(V, Sv * H));
				I[k] = Out.Add(P, Nn, float(0.5 + 0.5 * Su), float(0.5 + 0.5 * Sv));
			}
			Out.Tri(I[0], I[1], I[2]);
			Out.Tri(I[0], I[2], I[3]);
		}
}

void CylinderShape(int Sides, Geo& Out)
{
	const double R = 50.0, H = 50.0, Tau = 6.283185307179586;
	Sides = std::max(6, Sides);
	// The side, smooth.
	const int Base = int(Out.P.size());
	for (int i = 0; i <= Sides; ++i)
	{
		const double A = Tau * i / Sides, C = std::cos(A), S = std::sin(A);
		Out.Add({R * C, R * S, -H}, {C, S, 0}, float(i) / Sides, 0.f);
		Out.Add({R * C, R * S, H}, {C, S, 0}, float(i) / Sides, 1.f);
	}
	for (int i = 0; i < Sides; ++i)
	{
		const int A = Base + 2 * i;
		Out.Tri(A, A + 2, A + 3);
		Out.Tri(A, A + 3, A + 1);
	}
	// The two ends, flat.
	for (const double Sgn : {1.0, -1.0})
	{
		const Vec Nn{0, 0, Sgn};
		const int Mid = Out.Add({0, 0, Sgn * H}, Nn, 0.5f, 0.5f);
		const int First = int(Out.P.size());
		for (int i = 0; i <= Sides; ++i)
		{
			const double A = Tau * i / Sides;
			Out.Add({R * std::cos(A), R * std::sin(A), Sgn * H}, Nn, float(0.5 + 0.5 * std::cos(A)), float(0.5 + 0.5 * std::sin(A)));
		}
		for (int i = 0; i < Sides; ++i) Out.Tri(Mid, First + i, First + i + 1);
	}
}

void TorusShape(double Big, double Small, int Around, int Round, Geo& Out)
{
	const double Tau = 6.283185307179586;
	Around = std::max(8, Around), Round = std::max(4, Round);
	const int Base = int(Out.P.size());
	// About y: the ring lies in the x-z plane.
	for (int i = 0; i <= Around; ++i)
	{
		const double A = Tau * i / Around;
		const Vec Dir{std::cos(A), 0, std::sin(A)};
		for (int j = 0; j <= Round; ++j)
		{
			const double B = Tau * j / Round;
			const Vec Nn = AddV(Mul(Dir, std::cos(B)), Vec{0, std::sin(B), 0});
			Out.Add(AddV(Mul(Dir, Big), Mul(Nn, Small)), Nn, float(i) / Around, float(j) / Round);
		}
	}
	const int Row = Round + 1;
	for (int i = 0; i < Around; ++i)
		for (int j = 0; j < Round; ++j)
		{
			const int A = Base + i * Row + j, B = A + Row;
			Out.Tri(A, B, B + 1);
			Out.Tri(A, B + 1, A + 1);
		}
}

void NeckShape(double Inner, double Outer, double Height, double Skirt, int Sides, Geo& Rim, Geo& Throat, Geo& Floor)
{
	const double Tau = 6.283185307179586;
	Sides = std::max(8, Sides);
	const double Lip = std::min(0.25, Height * 0.2);
	// A band of quads between two rings (radius, height) round the axis, its normal from the ring's slope.
	auto Band = [&](Geo& G, double R0, double Z0, double R1, double Z1, bool) {
		const int Base = int(G.P.size());
		const double Dr = R1 - R0, Dz = Z1 - Z0;
		for (int i = 0; i <= Sides; ++i)
		{
			const double A = Tau * i / Sides, C = std::cos(A), S = std::sin(A);
			// (Off the band, to the left of its way from the first ring to the second: so a band going up faces
			// out, one coming down faces in toward the axis.)
			const Vec Nn = Unit(Vec{C * Dz, S * Dz, -Dr});
			G.Add({R0 * C, R0 * S, Z0}, Nn, float(i) / Sides, 0.f);
			G.Add({R1 * C, R1 * S, Z1}, Nn, float(i) / Sides, 1.f);
		}
		for (int i = 0; i < Sides; ++i)
		{
			const int A = Base + 2 * i;
			G.Tri(A, A + 2, A + 3);
			G.Tri(A, A + 3, A + 1);
		}
	};
	// The rim: its outside (Skirt below the floor, into whatever it stands on), its top, the chamfer in.
	Band(Rim, Outer, -std::max(0.0, Skirt), Outer, Height - Lip, false);
	Band(Rim, Outer, Height - Lip, Outer - Lip, Height, false);
	Band(Rim, Outer - Lip, Height, Inner + Lip, Height, false);
	Band(Rim, Inner + Lip, Height, Inner, Height - Lip, false);
	// The throat: the bore's wall down to the floor, facing in; and the floor (its own mesh, so it can show her
	// water while the wall stays dark).
	Band(Throat, Inner, Height - Lip, Inner, 0.0, false);
	const Vec Up{0, 0, 1};
	const int Mid = Floor.Add({0, 0, 0}, Up, 0.5f, 0.5f);
	const int First = int(Floor.P.size());
	for (int i = 0; i <= Sides; ++i)
	{
		const double A = Tau * i / Sides;
		Floor.Add({Inner * std::cos(A), Inner * std::sin(A), 0}, Up, float(0.5 + 0.5 * std::cos(A)), float(0.5 + 0.5 * std::sin(A)));
	}
	for (int i = 0; i < Sides; ++i) Floor.Tri(Mid, First + i, First + i + 1);
}
} // namespace DeadIronFluid
