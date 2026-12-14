#include "Weld/Drape.h"

#include <algorithm>
#include <cmath>
#include <deque>

#include "Weld/Plate.h"
#include "Workshop/Glb.h"

namespace DeadIronWeld
{
namespace DrapeDetail
{
// How far past the plate's edges the drape reaches (m): the beads' panel side and their heat tint lie there.
constexpr double Margin = 0.015;
// A plate's underside and the bead's skirt sit this far proud of the metal under them (m): no flicker between them.
constexpr double Lift = 0.0004, SkirtLift = 0.0003;
constexpr double Pi = 3.14159265358979323846;

double Smooth(double A, double B, double X)
{
	const double T = std::clamp((X - A) / (B - A), 0.0, 1.0);
	return T * T * (3 - 2 * T);
}

// Where the line from O along D (unit) meets triangle ABC, either face (distance along it), or false.
bool RayTri(const V3& O, const V3& D, const V3& A, const V3& B, const V3& C, double& T)
{
	const V3 E1 = B - A, E2 = C - A;
	const V3 Pv = D.Cross(E2);
	const double Det = E1.Dot(Pv);
	if (std::fabs(Det) < 1e-14) return false;
	const double Inv = 1.0 / Det;
	const V3 Tv = O - A;
	const double U = Tv.Dot(Pv) * Inv;
	if (U < -1e-9 || U > 1 + 1e-9) return false;
	const V3 Q = Tv.Cross(E1);
	const double V = D.Dot(Q) * Inv;
	if (V < -1e-9 || U + V > 1 + 1e-9) return false;
	T = E2.Dot(Q) * Inv;
	return T >= 0;
}

// The four corners of a plate in its own face (u, v), round it as Plate.cpp's Corner.
const double Su[4] = {-1, 1, 1, -1}, Sv[4] = {-1, -1, 1, 1};
} // namespace DrapeDetail
using namespace DrapeDetail;

void Panel::From(const std::vector<DeadIronWorkshop::GlbPrimitive>& Prims)
{
	A.clear();
	B.clear();
	C.clear();
	for (const DeadIronWorkshop::GlbPrimitive& G : Prims)
	{
		const size_t Tris = G.Idx.empty() ? G.Pos.size() / 3 : G.Idx.size() / 3;
		for (size_t T = 0; T < Tris; ++T)
		{
			const uint32_t I0 = G.Idx.empty() ? uint32_t(T * 3) : G.Idx[T * 3], I1 = G.Idx.empty() ? uint32_t(T * 3 + 1) : G.Idx[T * 3 + 1],
						   I2 = G.Idx.empty() ? uint32_t(T * 3 + 2) : G.Idx[T * 3 + 2];
			if (I0 >= G.Pos.size() || I1 >= G.Pos.size() || I2 >= G.Pos.size()) continue;
			A.push_back(G.Pos[I0]);
			B.push_back(G.Pos[I1]);
			C.push_back(G.Pos[I2]);
		}
	}
}

V3 Drape::At(double U, double V) const
{
	if (!Valid()) return V3();
	// (Bilinear between the grid's points; past its edge, carried on from the last cell.)
	const double Gu = (U + HalfU) / (2 * HalfU) * (Nu - 1), Gv = (V + HalfV) / (2 * HalfV) * (Nv - 1);
	const int I = std::clamp(int(std::floor(Gu)), 0, Nu - 2), J = std::clamp(int(std::floor(Gv)), 0, Nv - 2);
	const double Fu = Gu - I, Fv = Gv - J;
	const V3 &A = P[size_t(J * Nu + I)], &B = P[size_t(J * Nu + I + 1)], &C = P[size_t((J + 1) * Nu + I)], &D = P[size_t((J + 1) * Nu + I + 1)];
	return A * ((1 - Fu) * (1 - Fv)) + B * (Fu * (1 - Fv)) + C * ((1 - Fu) * Fv) + D * (Fu * Fv);
}

V3 Drape::NormalAt(double U, double V) const
{
	if (!Valid()) return V3(0, 0, 1);
	const double Gu = std::clamp((U + HalfU) / (2 * HalfU) * (Nu - 1), 0.0, double(Nu - 1)),
				 Gv = std::clamp((V + HalfV) / (2 * HalfV) * (Nv - 1), 0.0, double(Nv - 1));
	const int I = std::clamp(int(std::floor(Gu)), 0, Nu - 2), J = std::clamp(int(std::floor(Gv)), 0, Nv - 2);
	const double Fu = Gu - I, Fv = Gv - J;
	const V3 &A = N[size_t(J * Nu + I)], &B = N[size_t(J * Nu + I + 1)], &C = N[size_t((J + 1) * Nu + I)], &D = N[size_t((J + 1) * Nu + I + 1)];
	const V3 R = A * ((1 - Fu) * (1 - Fv)) + B * (Fu * (1 - Fv)) + C * ((1 - Fu) * Fv) + D * (Fu * Fv);
	return R.LengthSq() > 1e-12 ? R.Normalized() : A;
}

Drape DrapeOn(const Panel& Pn, const PartPlate& P, double StepM)
{
	Drape D;
	if (Pn.Empty() || P.HalfU <= 0 || P.HalfV <= 0) return D;
	const V3 U = P.U, V = P.V(), Nn = P.N;
	D.HalfU = P.HalfU + Margin;
	D.HalfV = P.HalfV + Margin;
	StepM = std::max(StepM, 0.002);
	D.Nu = std::max(3, int(std::ceil(2 * D.HalfU / StepM)) + 1);
	D.Nv = std::max(3, int(std::ceil(2 * D.HalfV / StepM)) + 1);
	const size_t Count = size_t(D.Nu) * size_t(D.Nv);
	D.P.assign(Count, V3());
	D.N.assign(Count, Nn);
	D.Hit.assign(Count, 0);
	std::vector<double> Off(Count, 0.0);
	const double Big = std::max(D.HalfU, D.HalfV);
	// Looked for from above the plate's plane down through it; the face it lies on is within Lim of that plane (a door's
	// inner skin, or the far side of a lip, is further and not it).
	const double Above = std::max(0.04, 0.5 * Big), Lim = std::max(0.02, 0.35 * Big), Proud = std::max(0.012, 0.12 * Big);
	const V3 Base = P.C;
	// The triangles under the plate (in its face's frame), for every point's look down.
	struct FTri
	{
		V3 A, B, C, F;
	};
	std::vector<FTri> Near;
	for (size_t K = 0; K < Pn.A.size(); ++K)
	{
		const V3 Pts[3] = {Pn.A[K] - Base, Pn.B[K] - Base, Pn.C[K] - Base};
		double Lo[3] = {1e9, 1e9, 1e9}, Hi[3] = {-1e9, -1e9, -1e9};
		for (const V3& Q : Pts)
		{
			const double X[3] = {Q.Dot(U), Q.Dot(V), Q.Dot(Nn)};
			for (int I = 0; I < 3; ++I)
			{
				Lo[I] = std::min(Lo[I], X[I]);
				Hi[I] = std::max(Hi[I], X[I]);
			}
		}
		if (Hi[0] < -D.HalfU || Lo[0] > D.HalfU || Hi[1] < -D.HalfV || Lo[1] > D.HalfV || Hi[2] < -Lim || Lo[2] > Above) continue;
		V3 F = (Pn.B[K] - Pn.A[K]).Cross(Pn.C[K] - Pn.A[K]);
		if (F.LengthSq() < 1e-16) continue;
		F = F.Normalized();
		if (F.Dot(Nn) < 0) F = -F;
		// (A face standing edge-on to the plate isn't one it lies on.)
		if (F.Dot(Nn) < 0.15) continue;
		Near.push_back(FTri{Pn.A[K], Pn.B[K], Pn.C[K], F});
	}
	int Inside = 0, Missed = 0;
	for (int J = 0; J < D.Nv; ++J)
		for (int I = 0; I < D.Nu; ++I)
		{
			const double Uu = -D.HalfU + 2 * D.HalfU * I / (D.Nu - 1), Vv = -D.HalfV + 2 * D.HalfV * J / (D.Nv - 1);
			const size_t K = size_t(J * D.Nu + I);
			const V3 Top = Base + U * Uu + V * Vv + Nn * Above;
			// (The panel's outer face: the first met coming down, but not a handle or hinge standing well proud of the
			// plane it was put on, nor a skin behind it.)
			double Best = 1e9;
			for (const FTri& T : Near)
			{
				double Tt = 0;
				if (RayTri(Top, -Nn, T.A, T.B, T.C, Tt) && Tt < Best && Tt <= Above + Lim && Above - Tt <= Proud) Best = Tt;
			}
			const bool bIn = std::fabs(Uu) <= P.HalfU + 1e-9 && std::fabs(Vv) <= P.HalfV + 1e-9;
			if (bIn) ++Inside;
			if (Best < 1e9)
			{
				D.Hit[K] = 1;
				Off[K] = Above - Best;
			}
			else if (bIn)
				++Missed;
		}
	D.Missed = Inside > 0 ? double(Missed) / Inside : 1.0;
	// The points with no panel under them take their nearest neighbour's height (spreading out from the hits).
	std::vector<char> Known(D.Hit.begin(), D.Hit.end());
	std::deque<size_t> Q;
	for (size_t K = 0; K < Count; ++K)
		if (Known[K]) Q.push_back(K);
	// (Nothing under it anywhere, on an edge with no face to lie on: flat, all Missed, so a plate stuck there is still drawn.)
	while (!Q.empty())
	{
		const size_t K = Q.front();
		Q.pop_front();
		const int I = int(K % size_t(D.Nu)), J = int(K / size_t(D.Nu));
		const int Di[4] = {1, -1, 0, 0}, Dj[4] = {0, 0, 1, -1};
		for (int W = 0; W < 4; ++W)
		{
			const int Ni = I + Di[W], Nj = J + Dj[W];
			if (Ni < 0 || Nj < 0 || Ni >= D.Nu || Nj >= D.Nv) continue;
			const size_t Nk = size_t(Nj * D.Nu + Ni);
			if (Known[Nk]) continue;
			Known[Nk] = 1;
			Off[Nk] = Off[K];
			Q.push_back(Nk);
		}
	}
	for (int J = 0; J < D.Nv; ++J)
		for (int I = 0; I < D.Nu; ++I)
		{
			const double Uu = -D.HalfU + 2 * D.HalfU * I / (D.Nu - 1), Vv = -D.HalfV + 2 * D.HalfV * J / (D.Nv - 1);
			const size_t K = size_t(J * D.Nu + I);
			D.P[K] = Base + U * Uu + V * Vv + Nn * Off[K];
			if (std::fabs(Uu) <= P.HalfU && std::fabs(Vv) <= P.HalfV) D.Gap = std::max(D.Gap, std::fabs(Off[K]));
		}
	// The face's way at each point, from its neighbours (smooth over the panel's facets).
	for (int J = 0; J < D.Nv; ++J)
		for (int I = 0; I < D.Nu; ++I)
		{
			const V3 Du = D.P[size_t(J * D.Nu + std::min(I + 1, D.Nu - 1))] - D.P[size_t(J * D.Nu + std::max(I - 1, 0))];
			const V3 Dv = D.P[size_t(std::min(J + 1, D.Nv - 1) * D.Nu + I)] - D.P[size_t(std::max(J - 1, 0) * D.Nu + I)];
			V3 F = Du.Cross(Dv);
			if (F.LengthSq() < 1e-16) F = Nn;
			F = F.Normalized();
			if (F.Dot(Nn) < 0) F = -F;
			D.N[size_t(J * D.Nu + I)] = F;
		}
	return D;
}

void LieOn(PartPlate& P, const Drape& D, double ThickM)
{
	if (!D.Valid()) return;
	V3 Mid, Way;
	int Count = 0;
	for (int J = 0; J < D.Nv; ++J)
		for (int I = 0; I < D.Nu; ++I)
		{
			const double Uu = -D.HalfU + 2 * D.HalfU * I / (D.Nu - 1), Vv = -D.HalfV + 2 * D.HalfV * J / (D.Nv - 1);
			if (std::fabs(Uu) > P.HalfU || std::fabs(Vv) > P.HalfV) continue;
			const size_t K = size_t(J * D.Nu + I);
			if (!D.Hit[K]) continue;
			Way = Way + D.N[K];
			++Count;
		}
	if (Count == 0 || Way.LengthSq() < 1e-12) return;
	Way = Way.Normalized();
	if (Way.Dot(P.N) < 0.5) return;   // (a fold under it: keep the way it was put)
	Mid = D.At(0, 0);
	const V3 U = P.U - Way * P.U.Dot(Way);
	if (U.LengthSq() < 1e-12) return;
	P.N = Way;
	P.U = U.Normalized();
	P.C = Mid + Way * (ThickM / 2 + 0.0008);
}

bool TrimToPanel(PartPlate& P, const Drape& D, double LeastHalfM)
{
	if (!D.Valid() || D.Missed >= 1.0) return false;
	const double Su1 = 2 * D.HalfU / (D.Nu - 1), Sv1 = 2 * D.HalfV / (D.Nv - 1);
	// The grid's points on the plate itself (not the margin round it): Lo..Hi across U and V.
	int Lo[2] = {int(std::ceil((D.HalfU - P.HalfU) / Su1 - 1e-6)), int(std::ceil((D.HalfV - P.HalfV) / Sv1 - 1e-6))};
	int Hi[2] = {D.Nu - 1 - Lo[0], D.Nv - 1 - Lo[1]};
	const double Step[2] = {Su1, Sv1};
	// The share of a line of the grid with metal under it, over what is left of the plate.
	auto Share = [&](int K, int At) {
		const int O = 1 - K;
		int Got = 0;
		for (int I = Lo[O]; I <= Hi[O]; ++I) Got += D.Hit[size_t(K == 0 ? I * D.Nu + At : At * D.Nu + I)] ? 1 : 0;
		return double(Got) / std::max(1, Hi[O] - Lo[O] + 1);
	};
	const int Lo0[2] = {Lo[0], Lo[1]}, Hi0[2] = {Hi[0], Hi[1]};
	for (;;)
	{
		// The emptiest of its four sides, taken off while it is mostly over nothing.
		int Side = -1;
		double Least = 0.5;
		for (int S = 0; S < 4; ++S)
		{
			const int K = S / 2;
			if ((Hi[K] - Lo[K] - 1) * Step[K] < 2 * LeastHalfM) continue;
			const double Sh = Share(K, S % 2 ? Hi[K] : Lo[K]);
			if (Sh < Least)
			{
				Least = Sh;
				Side = S;
			}
		}
		if (Side < 0) break;
		if (Side % 2) --Hi[Side / 2];
		else ++Lo[Side / 2];
	}
	// (A way not cut keeps its size and place: the grid's points stop a little short of its edges.)
	const V3 Way[2] = {P.U, P.V()};
	const double Whole[2] = {D.HalfU, D.HalfV};
	double* Half[2] = {&P.HalfU, &P.HalfV};
	bool bCut = false;
	for (int K = 0; K < 2; ++K)
	{
		if (Lo[K] == Lo0[K] && Hi[K] == Hi0[K]) continue;
		P.C = P.C + Way[K] * (-Whole[K] + Step[K] * (Lo[K] + Hi[K]) / 2.0);
		*Half[K] = std::clamp((Hi[K] - Lo[K]) * Step[K] / 2, std::min(LeastHalfM, *Half[K]), *Half[K]);
		bCut = true;
	}
	return bCut;
}

void PlateOf(const Drape& D, const PartPlate& P, double ThickM, WeldMesh& Out)
{
	Out.Clear();
	if (!D.Valid()) return;
	// Its own grid: as fine as the drape's, over the plate alone.
	const int Nu = std::max(2, int(std::lround((D.Nu - 1) * P.HalfU / D.HalfU)) + 1), Nv = std::max(2, int(std::lround((D.Nv - 1) * P.HalfV / D.HalfV)) + 1);
	auto UvAt = [&](int I, int J, double& Uu, double& Vv) {
		Uu = -P.HalfU + 2 * P.HalfU * I / (Nu - 1);
		Vv = -P.HalfV + 2 * P.HalfV * J / (Nv - 1);
	};
	// The top.
	for (int J = 0; J < Nv; ++J)
		for (int I = 0; I < Nu; ++I)
		{
			double Uu, Vv;
			UvAt(I, J, Uu, Vv);
			const V3 Nn = D.NormalAt(Uu, Vv);
			Out.Pos.push_back(D.At(Uu, Vv) + Nn * (ThickM + Lift));
			Out.Nrm.push_back(Nn);
			Out.Uv.push_back(float(Uu + P.HalfU));
			Out.Uv.push_back(float(Vv + P.HalfV));
			Out.Run.push_back(-1);
		}
	for (int J = 0; J + 1 < Nv; ++J)
		for (int I = 0; I + 1 < Nu; ++I)
		{
			const uint32_t A = uint32_t(J * Nu + I), B = A + 1, C = A + uint32_t(Nu), E = C + 1;
			Out.Idx.insert(Out.Idx.end(), {A, B, E, A, E, C});
		}
	// Its four sides, from the panel up to its top: the steel's gauge seen edge on.
	for (int E = 0; E < 4; ++E)
	{
		const int Steps = (E % 2 == 0) ? Nu - 1 : Nv - 1;
		const double Au = Su[E] * P.HalfU, Av = Sv[E] * P.HalfV, Bu = Su[(E + 1) % 4] * P.HalfU, Bv = Sv[(E + 1) % 4] * P.HalfV;
		const uint32_t First = uint32_t(Out.Pos.size());
		for (int K = 0; K <= Steps; ++K)
		{
			const double A = double(K) / Steps, Uu = Au + (Bu - Au) * A, Vv = Av + (Bv - Av) * A;
			const V3 Nn = D.NormalAt(Uu, Vv), S = D.At(Uu, Vv);
			// (Outward: away from the plate's middle, along its face.)
			V3 Out2 = P.U * (Uu * (E % 2 == 1 ? 1.0 : 0.0) / std::max(1e-9, std::fabs(Uu))) + P.V() * (Vv * (E % 2 == 0 ? 1.0 : 0.0) / std::max(1e-9, std::fabs(Vv)));
			Out2 = (Out2 - Nn * Out2.Dot(Nn));
			Out2 = Out2.LengthSq() > 1e-12 ? Out2.Normalized() : Nn;
			for (int H = 0; H < 2; ++H)
			{
				Out.Pos.push_back(S + Nn * (H ? ThickM + Lift : Lift));
				Out.Nrm.push_back(Out2);
				Out.Uv.push_back(float(A * 2 * ((E % 2 == 0) ? P.HalfU : P.HalfV)));
				Out.Uv.push_back(float(H ? ThickM : 0.0));
				Out.Run.push_back(-1);
			}
		}
		for (int K = 0; K < Steps; ++K)
		{
			const uint32_t A = First + uint32_t(K * 2), B = A + 2;
			Out.Idx.insert(Out.Idx.end(), {A, B, B + 1, A, B + 1, A + 1});
		}
	}
}

double BeadCrown(double S, double T, const WeldTuning& Tn)
{
	const double Pitch = Tn.RipplePitchMm / 1000.0, H = Tn.BeadHeightMm / 1000.0;
	if (std::fabs(T) >= 1) return 0;
	const double Prof = std::pow(1.0 - T * T, 0.6);
	// The ripples: each a puddle frozen as the arc moved on, curving back from the travel at the bead's sides
	// (the same chevrons as the weld_bead surface, Tools/surfaces/make_library.py).
	const double Rip = std::pow(0.5 + 0.5 * std::cos(2 * Pi * S / Pitch + 2.2 * T * T), 3.0);
	return H * Prof * (0.9 + 0.2 * Rip);
}

void BeadOf(const Drape& D, const PartPlate& P, uint32_t Welded, double ThickM, const WeldTuning& T, WeldMesh& Out)
{
	Out.Clear();
	if (!D.Valid() || Welded == 0) return;
	const double W = T.BeadWidthMm / 1000.0, Pitch = T.RipplePitchMm / 1000.0;
	// Across the bead: the skirt on the plate, the crown, the skirt on the panel.
	static const double Rows[] = {-2.4, -1.7, -1.0, -0.85, -0.65, -0.45, -0.25, 0.0, 0.25, 0.45, 0.65, 0.85, 1.0, 1.7, 2.4};
	constexpr int NR = int(sizeof(Rows) / sizeof(Rows[0]));
	const double Step = Pitch / 3.0;
	for (int E = 0; E < 4; ++E)
	{
		const double Au = Su[E] * P.HalfU, Av = Sv[E] * P.HalfV, Bu = Su[(E + 1) % 4] * P.HalfU, Bv = Sv[(E + 1) % 4] * P.HalfV;
		const double L = std::sqrt((Bu - Au) * (Bu - Au) + (Bv - Av) * (Bv - Av));
		if (L < 1e-6) continue;
		const double Du = (Bu - Au) / L, Dv = (Bv - Av) / L;
		// Outward across the face: away from the plate's middle.
		double Ou = Dv, Ov = -Du;
		if (Ou * (Au + Bu) + Ov * (Av + Bv) < 0)
		{
			Ou = -Ou;
			Ov = -Ov;
		}
		for (int A = 0; A < EdgeSegs;)
		{
			if (!((Welded >> (E * EdgeSegs + A)) & 1u))
			{
				++A;
				continue;
			}
			int B = A;
			while (B < EdgeSegs && ((Welded >> (E * EdgeSegs + B)) & 1u)) ++B;
			// The run from A to B: round the corners a little (it meets the next edge's), tapered at a start or stop.
			const bool bFromCorner = A == 0, bToCorner = B == EdgeSegs;
			const double S0 = A * L / EdgeSegs - (bFromCorner ? W * 0.5 : 0.0), S1 = B * L / EdgeSegs + (bToCorner ? W * 0.5 : 0.0);
			const int Cols = std::max(2, int(std::ceil((S1 - S0) / Step)) + 1);
			const uint32_t First = uint32_t(Out.Pos.size());
			for (int C = 0; C < Cols; ++C)
			{
				const double S = S0 + (S1 - S0) * C / (Cols - 1);
				// (Its crater where it starts and stops, mid edge: the crown runs down to nothing over most of a width.)
				const double Taper = (bFromCorner ? 1.0 : Smooth(S0, S0 + W * 0.9, S)) * (bToCorner ? 1.0 : Smooth(S1, S1 - W * 0.9, S));
				const int Run = E * EdgeSegs + std::clamp(int(std::floor(S / L * EdgeSegs)), 0, EdgeSegs - 1);
				for (int R = 0; R < NR; ++R)
				{
					const double Tt = Rows[R];
					const double Qu = Au + Du * S + Ou * (Tt * W / 2), Qv = Av + Dv * S + Ov * (Tt * W / 2);
					const V3 Nn = D.NormalAt(Qu, Qv);
					// The plate's top on its side of the edge, the panel on the other; the crown bridges the step.
					const double Base = ThickM * (1.0 - Smooth(-0.35, 0.35, Tt)) + Lift + SkirtLift;
					const double H = BeadCrown(S, Tt, T) * Taper;
					Out.Pos.push_back(D.At(Qu, Qv) + Nn * (Base + H));
					Out.Nrm.push_back(Nn);
					Out.Uv.push_back(float(S));
					Out.Uv.push_back(float(Tt));
					Out.Run.push_back(Run);
				}
			}
			// The bead's own way at each corner, from its neighbours (the ripples' relief, not the panel's).
			for (int C = 0; C < Cols; ++C)
				for (int R = 0; R < NR; ++R)
				{
					const size_t K = First + size_t(C * NR + R);
					const V3 Ds = Out.Pos[First + size_t(std::min(C + 1, Cols - 1) * NR + R)] - Out.Pos[First + size_t(std::max(C - 1, 0) * NR + R)];
					const V3 Dt = Out.Pos[First + size_t(C * NR + std::min(R + 1, NR - 1))] - Out.Pos[First + size_t(C * NR + std::max(R - 1, 0))];
					V3 F = Ds.Cross(Dt);
					if (F.LengthSq() < 1e-18) continue;
					F = F.Normalized();
					if (F.Dot(Out.Nrm[K]) < 0) F = -F;
					Out.Nrm[K] = F;
				}
			for (int C = 0; C + 1 < Cols; ++C)
				for (int R = 0; R + 1 < NR; ++R)
				{
					const uint32_t A0 = First + uint32_t(C * NR + R), B0 = A0 + uint32_t(NR);
					Out.Idx.insert(Out.Idx.end(), {A0, B0, B0 + 1, A0, B0 + 1, A0 + 1});
				}
			A = B;
		}
	}
}

V3 RunOn(const Drape& D, const PartPlate& P, int Seg, double ThickM)
{
	const int E = std::clamp(Seg / EdgeSegs, 0, 3), I = Seg % EdgeSegs;
	const double Au = Su[E] * P.HalfU, Av = Sv[E] * P.HalfV, Bu = Su[(E + 1) % 4] * P.HalfU, Bv = Sv[(E + 1) % 4] * P.HalfV;
	const double A = (I + 0.5) / EdgeSegs, Uu = Au + (Bu - Au) * A, Vv = Av + (Bv - Av) * A;
	if (!D.Valid()) return SegmentMid(P, Seg);
	return D.At(Uu, Vv) + D.NormalAt(Uu, Vv) * ThickM;
}
} // namespace DeadIronWeld
