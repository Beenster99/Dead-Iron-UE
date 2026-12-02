#include "Fix/Dipstick.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace DeadIronFix
{
using DeadIronSim::Clamp;
using DeadIronFluid::Geo;
using DeadIronFluid::Vec;

double WetLength(double OilMark) { return Clamp(OilMark, 0.0, 1.15) * Dip::Full; }

const char* MarkWords(double OilMark)
{
	const double W = WetLength(OilMark);
	if (W < 0.2) return "Dry: no oil on the stick";
	if (W < Dip::Low) return "Under the low mark";
	if (W < Dip::Full - 0.6) return "Between the marks";
	if (W <= Dip::Full + 0.6) return "At the full mark";
	return "Over the full mark";
}

void OilColour(double Dirt, double& R, double& G, double& B)
{
	// Dead Iron's FRESH 0x9a6a1c to OLD 0x120d07, by the square root of its age.
	const double T = std::sqrt(Clamp(Dirt, 0.0, 1.0));
	R = DeadIronSim::Lerp(0x9a / 255.0, 0x12 / 255.0, T);
	G = DeadIronSim::Lerp(0x6a / 255.0, 0x0d / 255.0, T);
	B = DeadIronSim::Lerp(0x1c / 255.0, 0x07 / 255.0, T);
}

double OilOpacity(double Dirt) { return DeadIronSim::Lerp(0.5, 0.94, std::sqrt(Clamp(Dirt, 0.0, 1.0))); }

double StepOut(double Out, bool bWantOut, double Dt)
{
	const double Step = std::max(0.0, Dt) / Dip::PullTime;
	return Clamp(bWantOut ? Out + Step : Out - Step, 0.0, 1.0);
}

double OutHeight() { return Dip::Length + Dip::Clear; }

namespace
{
double Smooth(double T)
{
	T = Clamp(T, 0.0, 1.0);
	return T * T * (3.0 - 2.0 * T);
}

// One cross-section of a lofted piece along z: an ellipse of half sizes A (across, x) and B (through, y).
struct Sec
{
	double Z, A, B;
};

// Sections joined round Sides, each end closed (a point where its size is nought, else a flat cap).
void Loft(const std::vector<Sec>& S, int Sides, Geo& G)
{
	const double Tau = 6.283185307179586;
	const int N = int(S.size());
	if (N < 2) return;
	const int Base = int(G.P.size());
	for (int k = 0; k < N; ++k)
	{
		// (The slope of its side along z, for the normals: how the size changes between its neighbours.)
		const Sec& Lo = S[size_t(std::max(0, k - 1))];
		const Sec& Hi = S[size_t(std::min(N - 1, k + 1))];
		const double Dz = Hi.Z - Lo.Z;
		const double Slope = std::fabs(Dz) > 1e-9 ? ((Hi.A + Hi.B) - (Lo.A + Lo.B)) * 0.5 / Dz : 0.0;
		for (int i = 0; i <= Sides; ++i)
		{
			const double T = Tau * i / Sides, C = std::cos(T), Sn = std::sin(T);
			const double A = std::max(S[size_t(k)].A, 1e-4), B = std::max(S[size_t(k)].B, 1e-4);
			Vec Nn{C / A, Sn / B, 0.0};
			const double L = std::sqrt(Nn.X * Nn.X + Nn.Y * Nn.Y);
			Nn = {Nn.X / L, Nn.Y / L, -Slope};
			const double NL = std::sqrt(Nn.X * Nn.X + Nn.Y * Nn.Y + Nn.Z * Nn.Z);
			G.Add({S[size_t(k)].A * C, S[size_t(k)].B * Sn, S[size_t(k)].Z}, {Nn.X / NL, Nn.Y / NL, Nn.Z / NL}, float(i) / Sides, float(k) / (N - 1));
		}
	}
	const int Row = Sides + 1;
	for (int k = 0; k + 1 < N; ++k)
		for (int i = 0; i < Sides; ++i)
		{
			const int A = Base + k * Row + i;
			G.Tri(A, A + 1, A + Row + 1);
			G.Tri(A, A + Row + 1, A + Row);
		}
	// The ends: a flat cap where the section has a size (facing out of the piece along z).
	for (int End = 0; End < 2; ++End)
	{
		const Sec& E = End == 0 ? S.front() : S.back();
		if (E.A < 1e-6 && E.B < 1e-6) continue;
		const Vec Out{0, 0, End == 0 ? -1.0 : 1.0};
		const int Mid = G.Add({0, 0, E.Z}, Out, 0.5f, 0.5f);
		const int First = int(G.P.size());
		for (int i = 0; i <= Sides; ++i)
		{
			const double T = Tau * i / Sides;
			G.Add({E.A * std::cos(T), E.B * std::sin(T), E.Z}, Out, 0.5f, 0.5f);
		}
		for (int i = 0; i < Sides; ++i) G.Tri(Mid, First + i, First + i + 1);
	}
}

// Src's points moved by Off, added to Dst.
void Append(Geo& Dst, const Geo& Src, const Vec& Off)
{
	const int Base = int(Dst.P.size());
	for (size_t i = 0; i < Src.P.size(); ++i)
		Dst.Add({Src.P[i].X + Off.X, Src.P[i].Y + Off.Y, Src.P[i].Z + Off.Z}, Src.N[i], Src.U[i], Src.V[i], Src.Label[i]);
	for (size_t t = 0; t + 2 < Src.T.size(); t += 3) Dst.Tri(Base + Src.T[t], Base + Src.T[t + 1], Base + Src.T[t + 2]);
}

// The blade's half sizes at Z (its own frame): full width up its length, drawn to a point at its tip.
void BladeAt(double Z, double& A, double& B)
{
	const double Up = Z + Dip::Length; // from the tip
	const double U = Clamp(Up / Dip::TipLength, 0.0, 1.0);
	A = DeadIronSim::Lerp(0.04, Dip::BladeWide * 0.5, std::sqrt(U));
	B = DeadIronSim::Lerp(0.03, Dip::BladeThick * 0.5, std::sqrt(U));
}
} // namespace

DipPose PoseAt(double Out, const V3& Top, const V3& InUp, const V3& ToViewer)
{
	const V3 Up = InUp.Normalized();
	// Toward the viewer, level (across Up); no viewer, any level way.
	V3 To = ToViewer - Up * ToViewer.Dot(Up);
	if (To.LengthSq() < 1e-6) To = std::fabs(Up.x) < 0.9 ? V3(1, 0, 0) - Up * Up.x : V3(0, 1, 0) - Up * Up.y;
	// Straight up out of its tube and straight back down, its flat side to the one looking all the way.
	DipPose P;
	P.Root = Top + Up * (OutHeight() * Smooth(Out));
	P.Along = Up;
	P.Face = To.Normalized();
	return P;
}

bool AimsAt(const V3& Eye, const V3& Dir, const V3& Top, const V3& InUp, double Out, double Radius, double Spread, double& T)
{
	const V3 Up = InUp.Normalized();
	// The stick from the tube's mouth (or its tip, once it's out) to the top of its ring.
	const double Lift = OutHeight() * Smooth(Out);
	const V3 A = Top + Up * std::max(0.0, Lift - Dip::Length);
	const V3 B = Top + Up * (Lift + Dip::RingLift + Dip::RingBig * 2.0 + Dip::RingSmall);
	// The nearest the look comes to that line (two lines' nearest points, the stick's clamped to its ends).
	const V3 Ab = B - A, W = Eye - A;
	const double Aa = Ab.Dot(Ab), Bd = Ab.Dot(Dir), Dd = Dir.Dot(Dir), Aw = Ab.Dot(W), Dw = Dir.Dot(W);
	const double Den = Aa * Dd - Bd * Bd;
	double S = Den > 1e-9 ? Clamp((Aw * Dd - Bd * Dw) / Den, 0.0, 1.0) : 0.0;
	double Along = (Bd * S - Dw) / std::max(Dd, 1e-9);
	if (Along < 0.0) return false;
	// (Clamped on the stick, the look's nearest point again.)
	const V3 On = A + Ab * S;
	Along = (On - Eye).Dot(Dir) / std::max(Dd, 1e-9);
	if (Along <= 0.0) return false;
	const V3 Near = Eye + Dir * Along;
	if ((Near - On).Length() > Radius + Spread * Along / 100.0) return false;
	T = Along;
	return true;
}

void StickShape(Geo& Steel, Geo& Marks, Geo& Handle)
{
	using namespace Dip;
	// The blade: up from its point to inside the collar.
	{
		std::vector<Sec> S;
		for (const double Up : {0.0, 0.1, 0.25, 0.45, TipLength})
		{
			double A, B;
			BladeAt(-Length + Up, A, B);
			S.push_back({-Length + Up, Up <= 0.0 ? 0.0 : A, Up <= 0.0 ? 0.0 : B});
		}
		S.push_back({CollarFoot + 0.3, BladeWide * 0.5, BladeThick * 0.5});
		Loft(S, 16, Steel);
	}
	// The marks: a ring round the blade at LOW and at FULL, and the hatching between them, each a hair proud.
	{
		auto Band = [&](double Z, double Tall, double Proud) {
			const double A = BladeWide * 0.5 + Proud, B = BladeThick * 0.5 + Proud;
			Loft({{Z - Tall * 0.5 - 0.002, A - Proud, B - Proud}, {Z - Tall * 0.5, A, B}, {Z + Tall * 0.5, A, B}, {Z + Tall * 0.5 + 0.002, A - Proud, B - Proud}}, 16, Marks);
		};
		Band(-Length + Low, 0.16, 0.025);
		Band(-Length + Full, 0.16, 0.025);
		for (double Z = -Length + Low + 0.5; Z < -Length + Full - 0.3; Z += 0.5) Band(Z, 0.06, 0.012);
	}
	// The collar: a taper from the blade up into the flange, a short stem, then the ring on it.
	{
		std::vector<Sec> S = {
			{CollarFoot, BladeWide * 0.5 + 0.01, BladeThick * 0.5 + 0.02},
			{CollarFoot + 0.4, 0.36, 0.3},
			{FlangeFoot - 0.002, StemR + 0.12, StemR + 0.12},
			{FlangeFoot, FlangeR, FlangeR},
			{FlangeTop, FlangeR, FlangeR},
			{FlangeTop + 0.002, StemR, StemR},
			{0.15, StemR, StemR},
		};
		Loft(S, 20, Handle);
		Geo Ring;
		DeadIronFluid::TorusShape(RingBig, RingSmall, 36, 12, Ring);
		Append(Handle, Ring, {0, 0, RingBig + RingLift});
	}
}

void OilShape(double Wet, Geo& Out)
{
	using namespace Dip;
	if (Wet < 0.05) return;
	// The drop hanging from the tip: a round bead under the point, running up into the film.
	const double DropMid = -Length - DropR * 0.35;
	std::vector<Sec> S;
	for (int k = 0; k <= 4; ++k)
	{
		const double Phi = 1.5707963267948966 * k / 4.0;
		const double R = DropR * std::sin(Phi);
		S.push_back({DropMid - DropR * std::cos(Phi), R, R * 0.8});
	}
	// Then the film over the blade, Film thick, up the wet length, thinning to the blade over its top cm.
	const double Top = -Length + std::max(Wet, 0.3);
	for (const double Up : {0.15, 0.3, 0.5, TipLength, TipLength + 0.6})
	{
		const double Z = -Length + Up;
		if (Z >= Top - 0.6) break;
		double A, B;
		BladeAt(Z, A, B);
		// (The bead runs up into the film without a waist.)
		S.push_back({Z, std::max(A + Film, DropR * 0.92), std::max(B + Film, DropR * 0.6)});
	}
	const double Spread = std::min(0.8, std::max(0.1, Wet * 0.3));
	for (int k = 0; k <= 4; ++k)
	{
		const double U = k / 4.0;
		const double Z = Top - Spread * (1.0 - U);
		if (Z <= S.back().Z + 1e-3) continue;
		double A, B;
		BladeAt(Z, A, B);
		// (Thinning to a hair over the blade at its top, never on it: no faces lie together.)
		const double F = DeadIronSim::Lerp(Film, 0.012, U * U);
		S.push_back({Z, A + F, B + F});
	}
	Loft(S, 18, Out);
}
} // namespace DeadIronFix
