#include "Weld/Plate.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <functional>
#include <unordered_map>
#include <unordered_set>

#include "Condition/Condition.h"
#include "Condition/Filler.h"
#include "Condition/RustField.h"
#include "Vehicle/SimJson.h"
#include "Workshop/Finish.h"
#include "Workshop/Glb.h"

namespace DeadIronWeld
{
namespace PlateDetail
{
// A spot's cell in a grid Cell m across, for finding its neighbours.
long long CellKey(const V3& P, double Cell)
{
	const long long X = (long long)std::floor(P.x / Cell) + 100000, Y = (long long)std::floor(P.y / Cell) + 100000,
					Z = (long long)std::floor(P.z / Cell) + 100000;
	return (X * 200003LL + Y) * 200003LL + Z;
}

// Two unit vectors square to N and to each other.
void Basis(const V3& N, V3& A, V3& B)
{
	const V3 Ref = std::fabs(N.y) < 0.9 ? V3(0, 1, 0) : V3(1, 0, 0);
	A = N.Cross(Ref).Normalized();
	B = N.Cross(A).Normalized();
}
} // namespace PlateDetail
using namespace PlateDetail;

bool ReadWeld(const DeadIronSim::Json& Root, WeldTuning& Out, std::string* Why)
{
	const DeadIronSim::Json* J = Root.Get("plate");
	const DeadIronSim::Json* W = Root.Get("welder");
	if (!J || !J->IsObject() || !W || !W->IsObject())
	{
		if (Why) *Why = "no \"plate\" or \"welder\"";
		return false;
	}
	Out = WeldTuning{};
	Out.PlateCm = J->Num("plateCm", Out.PlateCm);
	Out.ThickMm = J->Num("thickMm", Out.ThickMm);
	Out.OverlapCm = J->Num("overlapCm", Out.OverlapCm);
	Out.SmallestCm = J->Num("smallestCm", Out.SmallestCm);
	Out.ReachCm = J->Num("reachCm", Out.ReachCm);
	Out.SampleCm = J->Num("sampleCm", Out.SampleCm);
	Out.LongestCm = J->Num("longestCm", Out.LongestCm);
	Out.MostPlates = int(J->Num("mostPlates", Out.MostPlates));
	Out.PinCm = J->Num("pinCm", Out.PinCm);
	Out.SegmentSeconds = W->Num("segmentSeconds", Out.SegmentSeconds);
	Out.EdgeNearCm = W->Num("edgeNearCm", Out.EdgeNearCm);
	Out.TorchLeadCm = W->Num("torchLeadCm", Out.TorchLeadCm);
	Out.ArcW = W->Num("arcW", Out.ArcW);
	Out.IdleW = W->Num("idleW", Out.IdleW);
	Out.SizeStepCm = J->Num("sizeStepCm", Out.SizeStepCm);
	Out.TurnStepDeg = J->Num("turnStepDeg", Out.TurnStepDeg);
	Out.AutoDoneShare = W->Num("autoDoneShare", Out.AutoDoneShare);
	if (const DeadIronSim::Json* B = Root.Get("bead"); B && B->IsObject())
	{
		Out.BeadWidthMm = B->Num("widthMm", Out.BeadWidthMm);
		Out.BeadHeightMm = B->Num("heightMm", Out.BeadHeightMm);
		Out.RipplePitchMm = B->Num("ripplePitchMm", Out.RipplePitchMm);
		Out.GlowSeconds = B->Num("glowSeconds", Out.GlowSeconds);
		Out.CoolSeconds = B->Num("coolSeconds", Out.CoolSeconds);
	}
	std::string Bad;
	if (!(Out.PlateCm >= 10 && Out.PlateCm <= 100)) Bad = "plate.plateCm not 10 to 100";
	else if (!(Out.ThickMm > 0 && Out.ThickMm <= 6)) Bad = "plate.thickMm not above 0 and at most 6";
	else if (!(Out.OverlapCm > 0 && Out.OverlapCm * 4 < Out.PlateCm)) Bad = "plate.overlapCm not above 0 and under a quarter of the plate";
	else if (!(Out.SmallestCm > 2 * Out.OverlapCm && Out.SmallestCm < Out.PlateCm)) Bad = "plate.smallestCm not between twice the overlap and the plate";
	else if (!(Out.ReachCm > 0)) Bad = "plate.reachCm not above 0";
	else if (!(Out.LongestCm >= Out.PlateCm && Out.LongestCm <= 4 * Out.PlateCm)) Bad = "plate.longestCm not one to four plates";
	else if (!(Out.SampleCm >= 0.5 && Out.SampleCm <= 5)) Bad = "plate.sampleCm not 0.5 to 5";
	else if (Out.MostPlates < 1) Bad = "plate.mostPlates under 1";
	else if (!(Out.PinCm >= 0 && Out.PinCm < Out.SmallestCm)) Bad = "plate.pinCm not 0 to the smallest cut";
	else if (!(Out.SegmentSeconds > 0)) Bad = "welder.segmentSeconds not above 0";
	else if (!(Out.EdgeNearCm > 0)) Bad = "welder.edgeNearCm not above 0";
	else if (!(Out.TorchLeadCm >= 100)) Bad = "welder.torchLeadCm under a metre";
	else if (!(Out.ArcW > Out.IdleW && Out.IdleW >= 0)) Bad = "welder: arcW not above idleW";
	else if (!(Out.SizeStepCm > 0 && Out.SizeStepCm <= 5)) Bad = "plate.sizeStepCm not above 0 and at most 5";
	else if (!(Out.TurnStepDeg > 0 && Out.TurnStepDeg <= 45)) Bad = "plate.turnStepDeg not above 0 and at most 45";
	else if (!(Out.AutoDoneShare > 0.5 && Out.AutoDoneShare <= 1)) Bad = "welder.autoDoneShare not above 0.5 and at most 1";
	else if (!(Out.BeadWidthMm >= 3 && Out.BeadWidthMm <= 15)) Bad = "bead.widthMm not 3 to 15";
	else if (!(Out.BeadHeightMm > 0 && Out.BeadHeightMm <= Out.BeadWidthMm / 2)) Bad = "bead.heightMm not above 0 and at most half its width";
	else if (!(Out.RipplePitchMm >= 1 && Out.RipplePitchMm <= 10)) Bad = "bead.ripplePitchMm not 1 to 10";
	else if (!(Out.GlowSeconds > 0 && Out.CoolSeconds > Out.GlowSeconds)) Bad = "bead: coolSeconds not above glowSeconds above 0";
	if (!Bad.empty())
	{
		if (Why) *Why = "weld.json: " + Bad;
		return false;
	}
	return true;
}

const WeldTuning& DefaultTune()
{
	static const WeldTuning T;
	return T;
}

double OpenCutOf(const DeadIronWorkshop::PartFinish& F)
{
	return DeadIronCondition::OpenCut(DeadIronCondition::HoleCut(F.Holes), F.Filled);
}

std::vector<Spot> OpenSpots(const std::vector<DeadIronWorkshop::GlbPrimitive>& Prims, const std::string& Part, const V3& Pivot, double Cut, double StepM)
{
	std::vector<Spot> Out;
	if (Cut <= 0 || StepM <= 0) return Out;
	// (One spot a quarter step, each way the metal faces: a rebuilt door's thousands of tiny triangles gave 200,000 spots
	// nearly on top of each other, and joining them into holes held the game 2 to 3 seconds a plate, 14 Dec 2026.)
	std::unordered_set<long long> Had;
	const double Fine = StepM / 4;
	for (const DeadIronWorkshop::GlbPrimitive& G : Prims)
	{
		if (!DeadIronCondition::Holey(Part, G.Material) || G.Pos.empty()) continue;
		const bool bBox = G.Box.size() == G.Pos.size() * 4;
		const bool bNrm = G.Nrm.size() == G.Pos.size();
		const size_t Tris = G.Idx.empty() ? G.Pos.size() / 3 : G.Idx.size() / 3;
		for (size_t T = 0; T < Tris; ++T)
		{
			const uint32_t I[3] = {G.Idx.empty() ? uint32_t(T * 3) : G.Idx[T * 3], G.Idx.empty() ? uint32_t(T * 3 + 1) : G.Idx[T * 3 + 1],
				G.Idx.empty() ? uint32_t(T * 3 + 2) : G.Idx[T * 3 + 2]};
			if (I[0] >= G.Pos.size() || I[1] >= G.Pos.size() || I[2] >= G.Pos.size()) continue;
			const V3 &A = G.Pos[I[0]], &B = G.Pos[I[1]], &C = G.Pos[I[2]];
			const V3 Face = (B - A).Cross(C - A);
			if (Face.LengthSq() < 1e-14) continue;
			const double Longest = std::max({(B - A).Length(), (C - B).Length(), (A - C).Length()});
			const int N = std::max(1, int(std::ceil(Longest / StepM)));
			for (int U = 0; U <= N; ++U)
				for (int W = 0; W <= N - U; ++W)
				{
					// (Barycentric; the corners' own points only once, from the first triangle that has them, near enough.)
					const double Bu = double(U) / N, Bw = double(W) / N, Ba = 1.0 - Bu - Bw;
					const V3 P = A * Ba + B * Bu + C * Bw;
					V3 Nr = bNrm ? (G.Nrm[I[0]] * Ba + G.Nrm[I[1]] * Bu + G.Nrm[I[2]] * Bw) : Face;
					Nr = Nr.Normalized();
					double Bx[4] = {0, 0, 0, 0};
					if (bBox)
						for (int K = 0; K < 4; ++K) Bx[K] = G.Box[I[0] * 4 + K] * Ba + G.Box[I[1] * 4 + K] * Bu + G.Box[I[2] * 4 + K] * Bw;
					// Her design frame (the paint material's D): x and z turned about, the pivot added.
					const V3 D(-(P.x + Pivot.x), P.y + Pivot.y, -(P.z + Pivot.z));
					const double Pr = DeadIronCondition::Prone(Bx[0], Bx[1], Bx[2], Bx[3], D.y, Nr.y);
					if (DeadIronCondition::At(D, Pr) >= Cut) continue;
					const double Ax = std::fabs(Nr.x), Ay = std::fabs(Nr.y), Az = std::fabs(Nr.z);
					const int Way = Ax >= Ay && Ax >= Az ? (Nr.x < 0 ? 0 : 1) : Ay >= Az ? (Nr.y < 0 ? 2 : 3) : (Nr.z < 0 ? 4 : 5);
					if (Had.insert(CellKey(P, Fine) * 6 + Way).second) Out.push_back(Spot{P, Nr});
				}
		}
	}
	return Out;
}

double DepthOf(const PartPlate& P, double Least)
{
	// (A plate laid over a curve: its corners can stand off its middle's plane by a few centimetres on a wing.)
	return std::max(Least, std::min(0.10, 0.3 * std::max(P.HalfU, P.HalfV)));
}

bool Covers(const PartPlate& P, const V3& At, double Depth)
{
	const V3 D = At - P.C;
	return std::fabs(D.Dot(P.U)) <= P.HalfU && std::fabs(D.Dot(P.V())) <= P.HalfV && std::fabs(D.Dot(P.N)) <= DepthOf(P, Depth);
}

namespace PlateDetail
{
// The spots, by grid cell Link m across.
struct FGrid
{
	double Link = 0.044;
	std::unordered_map<long long, std::vector<size_t>> Cells;
	FGrid(const std::vector<Spot>& Open, double InLink, const std::vector<bool>* Only = nullptr) : Link(InLink)
	{
		for (size_t I = 0; I < Open.size(); ++I)
			if (!Only || (*Only)[I]) Cells[CellKey(Open[I].P, Link)].push_back(I);
	}
	// Each spot within Link of P.
	template <typename Fn> void Near(const std::vector<Spot>& Open, const V3& P, Fn&& Each) const
	{
		for (int X = -1; X <= 1; ++X)
			for (int Y = -1; Y <= 1; ++Y)
				for (int Z = -1; Z <= 1; ++Z)
				{
					const auto F = Cells.find(CellKey(P + V3(X * Link, Y * Link, Z * Link), Link));
					if (F == Cells.end()) continue;
					for (size_t J : F->second)
						if ((Open[J].P - P).Length() <= Link) Each(J);
				}
	}
};

// The hole a spot belongs to: the spots joined to it, spot by spot; bFace: only on the same face as it (their
// faces within 60 degrees of its), no further than Gather from it (0: any distance). Without bFace a hole
// runs on round a lip to the panel's other side, as rot does.
std::vector<size_t> HoleFrom(const std::vector<Spot>& Open, const FGrid& G, size_t Seed, double Gather, bool bFace)
{
	const V3 SeedP = Open[Seed].P, SeedN = Open[Seed].N;
	std::vector<char> Seen(Open.size(), 0);
	std::vector<size_t> Hole;
	std::deque<size_t> Q{Seed};
	Seen[Seed] = 1;
	while (!Q.empty())
	{
		const size_t I = Q.front();
		Q.pop_front();
		Hole.push_back(I);
		G.Near(Open, Open[I].P, [&](size_t J) {
			if (Seen[J] || (bFace && Open[J].N.Dot(SeedN) < 0.5) || (Gather > 0 && (Open[J].P - SeedP).Length() > Gather)) return;
			Seen[J] = 1;
			Q.push_back(J);
		});
	}
	return Hole;
}

// The open spot a plate was cut for (within 4 cm of where it was pointed, on its face), or -1.
long long SeedOf(const std::vector<Spot>& Open, const PartPlate& P)
{
	long long Best = -1;
	double BestD = 0.04;
	for (size_t I = 0; I < Open.size(); ++I)
	{
		const double D = (Open[I].P - P.Seed).Length();
		if (D <= BestD && Open[I].N.Dot(P.N) > 0.5)
		{
			BestD = D;
			Best = (long long)I;
		}
	}
	return Best;
}
} // namespace PlateDetail

std::vector<bool> UnderPlates(const std::vector<Spot>& Open, const std::vector<PartPlate>& Plates, bool bWeldedOnly, double LinkM)
{
	std::vector<bool> Under(Open.size(), false);
	if (Open.empty() || Plates.empty()) return Under;
	const FGrid G(Open, LinkM);
	for (const PartPlate& P : Plates)
	{
		if (bWeldedOnly && !P.IsWelded()) continue;
		// Under it, and the rest of the hole it was cut for (the patch shaped to the hole closes it).
		for (size_t I = 0; I < Open.size(); ++I)
			if (!Under[I] && Open[I].N.Dot(P.N) > 0.2 && Covers(P, Open[I].P)) Under[I] = true;
		const long long S = SeedOf(Open, P);
		if (S >= 0)
			for (size_t I : HoleFrom(Open, G, size_t(S), 0, false)) Under[I] = true;
	}
	return Under;
}

size_t Uncovered(const std::vector<Spot>& Open, const std::vector<PartPlate>& Plates, bool bWeldedOnly, double LinkM)
{
	const std::vector<bool> Under = UnderPlates(Open, Plates, bWeldedOnly, LinkM);
	return size_t(std::count(Under.begin(), Under.end(), false));
}

std::string StickCheck(const std::string& Part, const DeadIronWorkshop::PartFinish& F, const WeldTuning& T)
{
	if (!DeadIronCondition::HasHoles(Part, F) || OpenCutOf(F) <= 0) return "No holes in it to plate.";
	if (!F.bBlasted || F.Rust > 0.05) return "Blast it back to bare metal first: a weld won't take on rust or old paint.";
	if (int(F.Plates.size()) >= T.MostPlates) return "It won't take any more plates: change the panel.";
	return std::string();
}

bool Fit(const std::vector<Spot>& Open, const std::vector<PartPlate>& Already, const V3& At, const V3& Toward, const WeldTuning& T, PartPlate& Out,
	std::string* Why, const std::vector<bool>* UnderIn)
{
	const double Step = T.SampleCm / 100.0, Reach = T.ReachCm / 100.0, Over = T.OverlapCm / 100.0;
	const double Link = Step * 2.2;
	// The spots still open on the face toward you, not under a plate already (nor in a hole one was cut for).
	const std::vector<bool> Own = UnderIn ? std::vector<bool>() : UnderPlates(Open, Already, false, Link);
	const std::vector<bool>& Under = UnderIn ? *UnderIn : Own;
	std::vector<bool> Free(Open.size(), false);
	bool bAnyNear = false;
	size_t Seed = size_t(-1);
	double Best = Reach;
	for (size_t I = 0; I < Open.size(); ++I)
	{
		const Spot& S = Open[I];
		if (S.N.Dot(Toward) < 0.2) continue;
		const double D = (S.P - At).Length();
		bAnyNear = bAnyNear || D <= Reach;
		if (Under[I]) continue;
		Free[I] = true;
		if (D <= Best)
		{
			Best = D;
			Seed = I;
		}
	}
	if (Seed == size_t(-1))
	{
		if (Why) *Why = bAnyNear ? "Every hole there is plated already." : "No hole near where you're pointing: look at one.";
		return false;
	}
	// Its hole: the free spots joined to it, spot by spot. (For its shape, no further from where it starts
	// than the longest strip a plate is cut to: a hole running round a curved wing's edge is cut for a piece
	// at a time; welded, the patch closes the whole hole it was cut for.)
	const FGrid G(Open, Link, &Free);
	const std::vector<size_t> Hole = HoleFrom(Open, G, Seed, T.LongestCm / 200.0 + Step, true);
	// Its face's way and middle, and its longest way across it (the spread of its spots in the face's plane).
	V3 N, M;
	for (size_t I : Hole)
	{
		N = N + Open[I].N;
		M = M + Open[I].P;
	}
	M = M * (1.0 / double(Hole.size()));
	N = N.LengthSq() > 1e-12 ? N.Normalized() : Toward;
	if (N.Dot(Toward) < 0) N = -N;
	V3 A, B;
	Basis(N, A, B);
	double Sxx = 0, Syy = 0, Sxy = 0;
	for (size_t I : Hole)
	{
		const V3 D = Open[I].P - M;
		const double X = D.Dot(A), Y = D.Dot(B);
		Sxx += X * X;
		Syy += Y * Y;
		Sxy += X * Y;
	}
	const double Th = 0.5 * std::atan2(2 * Sxy, Sxx - Syy);
	const V3 U = (A * std::cos(Th) + B * std::sin(Th)).Normalized();
	const V3 V = N.Cross(U);
	double Lo[2] = {1e9, 1e9}, Hi[2] = {-1e9, -1e9};
	for (size_t I : Hole)
	{
		const V3 D = Open[I].P - M;
		const double C[2] = {D.Dot(U), D.Dot(V)};
		for (int K = 0; K < 2; ++K)
		{
			Lo[K] = std::min(Lo[K], C[K] - Step / 2);
			Hi[K] = std::max(Hi[K], C[K] + Step / 2);
		}
	}
	// Cut to the hole, overlapping it all round, out of one plate's steel: a square hole gets a square patch,
	// a long one (rot along a door's bottom lip) a strip as long as LongestCm, never more steel than the
	// plate has. On a hole bigger than that the patch is slid over it toward where you point.
	const double Area = (T.PlateCm / 100.0) * (T.PlateCm / 100.0), LongHalf = T.LongestCm / 200.0, LeastHalf = T.SmallestCm / 200.0;
	const V3 AimD = At - M;
	const double Aim[2] = {AimD.Dot(U), AimD.Dot(V)};
	double Half[2], Mid[2];
	for (int K = 0; K < 2; ++K) Half[K] = std::clamp((Hi[K] - Lo[K]) / 2 + Over, LeastHalf, LongHalf);
	// (Too much steel: the narrow way kept as it is, as far as a square; the long way shortened to fit.)
	if (4 * Half[0] * Half[1] > Area)
	{
		const int Narrow = Half[0] <= Half[1] ? 0 : 1, Long = 1 - Narrow;
		Half[Narrow] = std::min(Half[Narrow], std::sqrt(Area) / 2);
		Half[Long] = std::clamp(Area / (4 * Half[Narrow]), LeastHalf, LongHalf);
	}
	for (int K = 0; K < 2; ++K)
	{
		Mid[K] = (Lo[K] + Hi[K]) / 2;
		if ((Hi[K] - Lo[K]) / 2 + Over > Half[K]) Mid[K] = std::clamp(Aim[K], Lo[K] + Half[K] - Over, Hi[K] - Half[K] + Over);
	}
	Out = PartPlate{};
	Out.Seed = Open[Seed].P;
	Out.N = N;
	Out.U = U;
	Out.HalfU = Half[0];
	Out.HalfV = Half[1];
	// (On the panel's face, half its own gauge and a whisker proud of it: never in the panel's plane.)
	Out.C = M + U * Mid[0] + V * Mid[1] + N * (T.ThickMm / 2000.0 + 0.0008);
	return true;
}

void ClampSize(double& HalfU, double& HalfV, const WeldTuning& T)
{
	const double Area = (T.PlateCm / 100.0) * (T.PlateCm / 100.0), LongHalf = T.LongestCm / 200.0, LeastHalf = T.SmallestCm / 200.0;
	HalfU = std::clamp(HalfU, LeastHalf, LongHalf);
	HalfV = std::clamp(HalfV, LeastHalf, LongHalf);
	// (More steel than one plate: the long way shortened to fit, the short way kept.)
	if (4 * HalfU * HalfV > Area)
	{
		double& Long = HalfU >= HalfV ? HalfU : HalfV;
		double& Short = HalfU >= HalfV ? HalfV : HalfU;
		Short = std::min(Short, std::sqrt(Area) / 2);
		Long = std::clamp(Area / (4 * Short), LeastHalf, LongHalf);
	}
}

V3 AcrossAt(const V3& N, double Turn)
{
	V3 A, B;
	Basis(N, A, B);
	return (A * std::cos(Turn) + B * std::sin(Turn)).Normalized();
}

double TurnOf(const V3& N, const V3& U)
{
	V3 A, B;
	Basis(N, A, B);
	return std::atan2(U.Dot(B), U.Dot(A));
}

bool PlaceFree(const std::vector<Spot>& Open, const std::vector<PartPlate>& Already, const V3& At, const V3& Toward, double Turn, double HalfU,
	double HalfV, const WeldTuning& T, PartPlate& Out, std::string* Why, const std::vector<bool>* UnderIn)
{
	const double Link = T.SampleCm / 100.0 * 2.2;
	V3 N = Toward.LengthSq() > 1e-12 ? Toward.Normalized() : V3(0, 0, 1);
	ClampSize(HalfU, HalfV, T);
	PartPlate P;
	P.N = N;
	P.U = AcrossAt(N, Turn);
	P.HalfU = HalfU;
	P.HalfV = HalfV;
	// (On the panel's face, half its own gauge and a whisker proud of it: the drawn plate lies on the panel itself.)
	P.C = At + N * (T.ThickMm / 2000.0 + 0.0008);
	// The hole it goes over: the open spot under it nearest its middle, on this face, not plated already.
	const std::vector<bool> Own = UnderIn ? std::vector<bool>() : UnderPlates(Open, Already, false, Link);
	const std::vector<bool>& Under = UnderIn ? *UnderIn : Own;
	long long Seed = -1;
	double Best = 1e9;
	bool bPlated = false;
	for (size_t I = 0; I < Open.size(); ++I)
	{
		if (Open[I].N.Dot(N) < 0.2 || !Covers(P, Open[I].P)) continue;
		if (Under[I])
		{
			bPlated = true;
			continue;
		}
		const double D = (Open[I].P - At).Length();
		if (D < Best)
		{
			Best = D;
			Seed = (long long)I;
		}
	}
	if (Seed < 0)
	{
		if (Why) *Why = bPlated ? "Every hole under it is plated already: slide it over another." : "No hole under the plate: slide it over one.";
		return false;
	}
	P.Seed = Open[size_t(Seed)].P;
	Out = P;
	return true;
}

int CoatSig(const DeadIronWorkshop::PartFinish& F)
{
	const std::hash<std::string> H;
	size_t S = H(F.Finish) * 31u + H(F.Coat);
	S = S * 31u + size_t(F.Colour + 7);
	S = S * 31u + (F.bPrimerTop ? 1u : 0u);
	S = S * 31u + (F.Primer > 0 ? 1u : 0u);
	S = S * 31u + size_t(std::llround(F.PaintQ * 1000.0) + 5000);
	return int(S & 0x3fffffff);
}

bool PaintedOver(const PartPlate& P, const DeadIronWorkshop::PartFinish& F) { return P.Sig != CoatSig(F) && (F.Primer > 0 || F.Repainted()); }

V3 Corner(const PartPlate& P, int K)
{
	static const double Su[4] = {-1, 1, 1, -1}, Sv[4] = {-1, -1, 1, 1};
	const int I = ((K % 4) + 4) % 4;
	return P.C + P.U * (Su[I] * P.HalfU) + P.V() * (Sv[I] * P.HalfV);
}

V3 SegmentMid(const PartPlate& P, int Seg)
{
	const int E = Seg / EdgeSegs, I = Seg % EdgeSegs;
	const V3 A = Corner(P, E), B = Corner(P, E + 1);
	return A + (B - A) * ((I + 0.5) / EdgeSegs);
}

int SegmentNear(const PartPlate& P, const V3& At, double NearM)
{
	// Across the plate's face: where the look meets the panel beside an edge, or the plate by it, at any height the plate
	// laid over a curve reaches (0.13.0..0.16.0 measured in 3D from its flat middle plane: the edges over a curve hid).
	const V3 D = At - P.C, Vv = P.V();
	if (std::fabs(D.Dot(P.N)) > DepthOf(P) + NearM) return -1;
	const double X = D.Dot(P.U), Y = D.Dot(Vv);
	static const double Su[4] = {-1, 1, 1, -1}, Sv[4] = {-1, -1, 1, 1};
	int Best = -1;
	double BestD = NearM;
	for (int E = 0; E < 4; ++E)
	{
		const double Ax = Su[E] * P.HalfU, Ay = Sv[E] * P.HalfV, Bx = Su[(E + 1) % 4] * P.HalfU, By = Sv[(E + 1) % 4] * P.HalfV;
		const double Lx = Bx - Ax, Ly = By - Ay, L2 = Lx * Lx + Ly * Ly;
		if (L2 <= 1e-12) continue;
		const double T = std::clamp(((X - Ax) * Lx + (Y - Ay) * Ly) / L2, 0.0, 1.0);
		const double Dx = X - (Ax + Lx * T), Dy = Y - (Ay + Ly * T);
		const double Dd = std::sqrt(Dx * Dx + Dy * Dy);
		if (Dd <= BestD)
		{
			BestD = Dd;
			Best = E * EdgeSegs + std::min(EdgeSegs - 1, int(T * EdgeSegs));
		}
	}
	return Best;
}

int RunsWelded(const PartPlate& P)
{
	int N = 0;
	for (int I = 0; I < 4 * EdgeSegs; ++I) N += (P.Welded >> I) & 1u ? 1 : 0;
	return N;
}

bool WeldRun(PartPlate& P, int Seg)
{
	if (Seg < 0 || Seg >= 4 * EdgeSegs) return false;
	const uint32_t Bit = 1u << uint32_t(Seg);
	if (P.Welded & Bit) return false;
	P.Welded |= Bit;
	return true;
}

bool AutoFinish(PartPlate& P, const WeldTuning& T)
{
	if (P.IsWelded()) return false;
	const int Need = int(std::ceil(T.AutoDoneShare * 4 * EdgeSegs - 1e-9));
	if (RunsWelded(P) < Need) return false;
	P.Welded = AllWelded;
	return true;
}

std::vector<OpenHole> HolesLeft(const std::vector<Spot>& Open, const std::vector<PartPlate>& Plates, bool bWeldedOnly, const WeldTuning& T)
{
	std::vector<OpenHole> Out;
	const double Link = T.SampleCm / 100.0 * 2.2;
	const std::vector<bool> Under = UnderPlates(Open, Plates, bWeldedOnly, Link);
	std::vector<bool> Left(Open.size());
	for (size_t I = 0; I < Open.size(); ++I) Left[I] = !Under[I];
	const FGrid G(Open, Link, &Left);
	std::vector<bool> Done(Open.size(), false);
	for (size_t I = 0; I < Open.size(); ++I)
	{
		if (!Left[I] || Done[I]) continue;
		const std::vector<size_t> H = HoleFrom(Open, G, I, 0, false);
		V3 Lo(1e9, 1e9, 1e9), Hi(-1e9, -1e9, -1e9);
		for (size_t J : H)
		{
			Done[J] = true;
			const V3& P = Open[J].P;
			Lo = V3(std::min(Lo.x, P.x), std::min(Lo.y, P.y), std::min(Lo.z, P.z));
			Hi = V3(std::max(Hi.x, P.x), std::max(Hi.y, P.y), std::max(Hi.z, P.z));
		}
		const double Across = (Hi - Lo).Length() + T.SampleCm / 100.0;
		if (Across * 100.0 < T.PinCm) continue;
		Out.push_back(OpenHole{I, H.size(), Across});
	}
	std::sort(Out.begin(), Out.end(), [](const OpenHole& A, const OpenHole& B) { return A.AcrossM > B.AcrossM; });
	return Out;
}

bool Settle(DeadIronWorkshop::PartFinish& F, const std::vector<Spot>& Open, const WeldTuning& T)
{
	if (F.Holes <= 0) return true;
	if (!HolesLeft(Open, F.Plates, true, T).empty()) return false;
	F.Holes = 0;
	F.Filled = 0;
	F.Sanded = 0;
	return true;
}
} // namespace DeadIronWeld
