#include "Leak/OilRuns.h"

#include <algorithm>
#include <cmath>

namespace DeadIronLeak
{
namespace OilRunsDetail
{
using DeadIronSim::Json;

V3 Vec(const Json* J)
{
	if (!J || !J->IsArray() || J->Size() < 3) return {};
	return {J->At(0), J->At(1), J->At(2)};
}

double Len(const V3& V) { return std::sqrt(V.Dot(V)); }
V3 Unit(const V3& V)
{
	const double L = Len(V);
	return L > 1e-9 ? V * (1 / L) : V3{0, -1, 0};
}
double Clamp(double X, double A, double B) { return X < A ? A : (X > B ? B : X); }

constexpr double Eps = 0.004;          // on a face if within this (m)
constexpr double ReachBelow = 0.045;   // a piece's top this far under an edge still takes the oil
constexpr double ReachAcross = 0.05;   // oil creeps this far along an underside to a narrower piece
constexpr double Thin = 0.55;          // a run is this much narrower at its bottom than at its top

// Which face of B a point is on: 0 top, 1 bottom, 2 -x, 3 +x, 4 -z, 5 +z (-1: none).
int FaceOf(const PieceBox& B, const V3& P)
{
	if (std::fabs(P.y - B.Hi.y) < Eps) return 0;
	if (std::fabs(P.x - B.Lo.x) < Eps) return 2;
	if (std::fabs(P.x - B.Hi.x) < Eps) return 3;
	if (std::fabs(P.z - B.Lo.z) < Eps) return 4;
	if (std::fabs(P.z - B.Hi.z) < Eps) return 5;
	if (std::fabs(P.y - B.Lo.y) < Eps) return 1;
	return -1;
}

V3 FaceNormal(int F)
{
	switch (F)
	{
	case 0: return {0, 1, 0};
	case 1: return {0, -1, 0};
	case 2: return {-1, 0, 0};
	case 3: return {1, 0, 0};
	case 4: return {0, 0, -1};
	default: return {0, 0, 1};
	}
}

// The nearest point on B's surface to P (and which face).
V3 OntoSurface(const PieceBox& B, V3 P, int* Face)
{
	P.x = Clamp(P.x, B.Lo.x, B.Hi.x);
	P.y = Clamp(P.y, B.Lo.y, B.Hi.y);
	P.z = Clamp(P.z, B.Lo.z, B.Hi.z);
	const double D[6] = {B.Hi.y - P.y, P.y - B.Lo.y, P.x - B.Lo.x, B.Hi.x - P.x, P.z - B.Lo.z, B.Hi.z - P.z};
	int F = 0;
	for (int I = 1; I < 6; ++I)
		if (D[I] < D[F]) F = I;
	// (Prefer a side to the bottom: oil on an underside is on its way to a side.)
	switch (F)
	{
	case 0: P.y = B.Hi.y; break;
	case 1: P.y = B.Lo.y; break;
	case 2: P.x = B.Lo.x; break;
	case 3: P.x = B.Hi.x; break;
	case 4: P.z = B.Lo.z; break;
	default: P.z = B.Hi.z; break;
	}
	if (Face) *Face = F;
	return P;
}

// Horizontal distance from P to B's footprint (0 inside it).
double FootDist(const PieceBox& B, const V3& P)
{
	const double Dx = std::max({B.Lo.x - P.x, 0.0, P.x - B.Hi.x});
	const double Dz = std::max({B.Lo.z - P.z, 0.0, P.z - B.Hi.z});
	return std::sqrt(Dx * Dx + Dz * Dz);
}
} // namespace OilRunsDetail

using namespace OilRunsDetail;

const PieceBox* KindOil::Box(const std::string& Part) const
{
	for (const PieceBox& B : Boxes)
		if (B.Part == Part) return &B;
	return nullptr;
}

bool LoadOilSources(const DeadIronSim::Json& J, std::map<std::string, KindOil>& Out, std::string* Error)
{
	if (!J.IsObject())
	{
		if (Error) *Error = "oil_sources.json: not an object";
		return false;
	}
	for (const auto& [Kind, KJ] : J.O)
	{
		if (!KJ.IsObject()) continue;   // (the _note)
		KindOil K;
		if (const Json* Bs = KJ.Get("boxes"))
			for (const auto& [Part, BJ] : Bs->O)
				if (BJ.IsArray() && BJ.Size() == 2) K.Boxes.push_back({Part, Vec(&BJ.A[0]), Vec(&BJ.A[1])});
		const Json* Ls = KJ.Get("leaks");
		for (int I = 0; I < OilLeakCount; ++I)
		{
			const Json* L = Ls ? Ls->Get(DeadIronSim::OilLeaks::SlotOf(I)) : nullptr;
			if (!L) continue;
			OilSource& S = K.Leaks[I];
			K.Has[I] = true;
			S.Part = L->Str("part", DeadIronSim::OilLeaks::SlotOf(I));
			const std::string Kd = L->Str("kind", "run");
			S.Kind = Kd == "spot" ? OilSource::EKind::Spot : Kd == "band" ? OilSource::EKind::Band : OilSource::EKind::Run;
			S.At = Vec(L->Get("at"));
			S.Radius = L->Num("r", 0.03);
			S.BandY = L->Num("y");
			if (const Json* Ps = L->Get("parts"))
				for (const Json& P : Ps->A) S.BandParts.push_back(P.S);
			if (const Json* Rs = L->Get("runs"))
				for (const Json& R : Rs->A) S.BandRuns.push_back(Vec(&R));
			if (S.Kind == OilSource::EKind::Band && !S.BandRuns.empty()) S.At = S.BandRuns[0];
		}
		Out[Kind] = std::move(K);
	}
	return true;
}

bool LoadOilSourcesFile(const std::string& Path, std::map<std::string, KindOil>& Out, std::string* Error)
{
	DeadIronSim::Json J;
	if (!DeadIronSim::Json::ParseFile(Path, J, Error)) return false;
	return LoadOilSources(J, Out, Error);
}

namespace OilRunsDetail
{
// One run from Start, down her boxes; segments appended to Out (their From/To in metres for now).
void Flow(const KindOil& K, std::string Part, V3 P, const V3& Down, double Width, OilRun& Out)
{
	const V3 D = Unit(Down);
	// Her down along her pieces' faces: across a top face it is D less its up part.
	const V3 DownH = V3{D.x, 0, D.z};
	double Walked = 0;
	for (int Step = 0; Step < 24; ++Step)
	{
		const PieceBox* B = K.Box(Part);
		if (!B) break;
		int F = FaceOf(*B, P);
		if (F < 0) P = OntoSurface(*B, P, &F);
		V3 Q = P;
		if (F == 0)
		{
			// Across the top: the way she leans, or (level) to the nearest edge.
			V3 Dir = Len(DownH) > 0.05 ? Unit(DownH) : V3{};
			if (Len(Dir) < 0.5)
			{
				const double E[4] = {P.x - B->Lo.x, B->Hi.x - P.x, P.z - B->Lo.z, B->Hi.z - P.z};
				const int M = int(std::min_element(E, E + 4) - E);
				Dir = M == 0 ? V3{-1, 0, 0} : M == 1 ? V3{1, 0, 0} : M == 2 ? V3{0, 0, -1} : V3{0, 0, 1};
			}
			// To the box's rim that way.
			double T = 1e9;
			if (Dir.x < -1e-6) T = std::min(T, (B->Lo.x - P.x) / Dir.x);
			if (Dir.x > 1e-6) T = std::min(T, (B->Hi.x - P.x) / Dir.x);
			if (Dir.z < -1e-6) T = std::min(T, (B->Lo.z - P.z) / Dir.z);
			if (Dir.z > 1e-6) T = std::min(T, (B->Hi.z - P.z) / Dir.z);
			Q = P + Dir * std::max(0.0, T);
			// (Onto the side it went over.)
			Q.y = B->Hi.y - Eps * 0.5;
		}
		else if (F == 1)
		{
			// On an underside: it drips here unless a piece below takes it (below).
			Q = P;
		}
		else
		{
			// Down a side: her down along the face, to its bottom edge.
			const V3 N = FaceNormal(F);
			V3 Fl = D - N * D.Dot(N);
			if (Fl.y > -0.2) Fl = V3{Fl.x, -0.2, Fl.z};
			Fl = Unit(Fl);
			const double T = (B->Lo.y - P.y) / Fl.y;
			Q = P + Fl * std::max(0.0, T);
			Q.x = Clamp(Q.x, B->Lo.x, B->Hi.x);
			Q.z = Clamp(Q.z, B->Lo.z, B->Hi.z);
			Q.y = B->Lo.y;
		}
		const double L = Len(Q - P);
		if (L > 1e-4)
		{
			Out.Segs.push_back({Part, P, Q, Walked, Walked + L, Width});
			Walked += L;
		}
		P = Q;
		if (F == 0) continue;   // over the rim: down the side next
		// At a bottom edge: the piece just under it, if any, takes it on.
		const PieceBox* Next = nullptr;
		for (const PieceBox& C : K.Boxes)
		{
			if (&C == B || C.Part == "oilFilter") continue;
			if (C.Hi.y > P.y + 0.01 || C.Hi.y < P.y - ReachBelow) continue;
			if (FootDist(C, P) > ReachAcross) continue;
			if (!Next || C.Hi.y > Next->Hi.y) Next = &C;
		}
		if (!Next) break;
		Part = Next->Part;
		if (FootDist(*Next, P) < 1e-6)
			P = V3{P.x, Next->Hi.y, P.z};   // onto its top
		else
		{
			// Creeping along the underside to the narrower piece's side.
			V3 S = V3{Clamp(P.x, Next->Lo.x, Next->Hi.x), Next->Hi.y - Eps * 0.5, Clamp(P.z, Next->Lo.z, Next->Hi.z)};
			const double Lc = Len(S - P);
			if (Lc > 1e-4)
			{
				Out.Segs.push_back({B->Part, P, V3{S.x, P.y, S.z}, Walked, Walked + Lc, Width});
				Walked += Lc;
			}
			P = S;
		}
	}
	Out.Drip = P;
	Out.Length = std::max(Out.Length, Walked);
}
} // namespace OilRunsDetail

OilRun TraceRun(const KindOil& K, int Leak, const V3& Down)
{
	OilRun R;
	if (Leak < 0 || Leak >= OilLeakCount || !K.Has[Leak]) return R;
	const OilSource& S = K.Leaks[Leak];
	if (S.Kind == OilSource::EKind::Spot)
	{
		// A spot on its piece (the plug): wet round it, dripping from it.
		R.Segs.push_back({S.Part, S.At, S.At + V3{0, -0.012, 0}, 0, 1, S.Radius});
		R.Drip = S.At + V3{0, -0.015, 0};
		R.Length = 0.012;
	}
	else if (S.Kind == OilSource::EKind::Band)
	{
		R.BandY = S.BandY;
		R.BandParts = S.BandParts;
		// Its runs leave the band at a few points; the lowest drip is where the drops fall from.
		std::vector<OilRun> Each;
		for (const V3& At : S.BandRuns)
		{
			OilRun One;
			// (From the joint down the lower piece: the last of BandParts.)
			Flow(K, S.BandParts.empty() ? S.Part : S.BandParts.back(), At, Down, S.Radius, One);
			Each.push_back(std::move(One));
		}
		double Longest = 0;
		for (const OilRun& O : Each) Longest = std::max(Longest, O.Length);
		R.Length = Longest;
		double Low = 1e9;
		for (const OilRun& O : Each)
		{
			for (const RunSeg& G : O.Segs) R.Segs.push_back(G);
			if (O.Drip.y < Low)
			{
				Low = O.Drip.y;
				R.Drip = O.Drip;
			}
		}
	}
	else
		Flow(K, S.Part == "rearSeal" ? std::string("engine") : S.Part, S.At, Down, S.Radius, R);
	// (The rear seal's oil comes out at the bottom of the back of the block, under the bellhousing: its
	// run starts on the block. A filter's run starts on its can.)
	const double L = std::max(1e-6, R.Length);
	for (RunSeg& G : R.Segs)
	{
		const double F0 = G.From / L, F1 = G.To / L;
		G.From = std::min(1.0, F0);
		G.To = std::min(1.0, F1);
		G.Width = S.Radius * (1 - Thin * G.From);
	}
	return R;
}

std::array<OilRun, OilLeakCount> TraceAll(const KindOil& K, const V3& Down)
{
	std::array<OilRun, OilLeakCount> Out;
	for (int I = 0; I < OilLeakCount; ++I) Out[I] = TraceRun(K, I, Down);
	return Out;
}

std::vector<std::string> PartsWet(const OilRun& R)
{
	std::vector<std::string> Out;
	for (const std::string& P : R.BandParts)
		if (std::find(Out.begin(), Out.end(), P) == Out.end()) Out.push_back(P);
	for (const RunSeg& G : R.Segs)
		if (std::find(Out.begin(), Out.end(), G.Part) == Out.end()) Out.push_back(G.Part);
	return Out;
}

bool OilWet::Any() const
{
	for (int I = 0; I < OilLeakCount; ++I)
		if (Fresh[I] > 0.002 || Grime[I] > 0.002) return true;
	return false;
}

void StepOilWet(const OilWetSpec& S, OilWet& W, const std::array<double, OilLeakCount>& Leaked, double Hours)
{
	for (int I = 0; I < OilLeakCount; ++I)
	{
		if (Leaked[I] > 0)
		{
			W.Litres[I] += Leaked[I];
			W.Fresh[I] = std::max(W.Fresh[I], 1 - std::exp(-W.Litres[I] / std::max(1e-6, S.SoakLitres)));
		}
		else if (W.Fresh[I] > 0 && Hours > 0)
		{
			// Dry: what was fresh cakes into grime, from the bottom of the run up.
			const double K = std::exp(-Hours / std::max(1e-3, S.AgeHours));
			W.Grime[I] = std::max(W.Grime[I], W.Fresh[I] * S.GrimeFromFresh * (1 - K) + W.Grime[I] * K);
			W.Fresh[I] *= K;
			if (W.Fresh[I] < 0.002) W.Fresh[I] = 0;
		}
	}
}

void DealOilWet(OilWet& W, int Leak, double Amount, double Age)
{
	if (Leak < 0 || Leak >= OilLeakCount) return;
	const double A = Clamp(Amount, 0, 1);
	// Years of it: the run caked; fresh at its top from the last time she ran.
	W.Grime[Leak] = std::max(W.Grime[Leak], Clamp(0.3 + 0.7 * A * Age, 0, 1));
	W.Fresh[Leak] = std::max(W.Fresh[Leak], Clamp(0.2 + 0.6 * A, 0, 1));
	W.Litres[Leak] = 0.06 * W.Fresh[Leak];
}

bool Wipe(OilWet& W, const std::array<OilRun, OilLeakCount>& Runs, const std::string& Part)
{
	bool bAny = false;
	for (int I = 0; I < OilLeakCount; ++I)
	{
		const std::vector<std::string> Ps = PartsWet(Runs[I]);
		if (std::find(Ps.begin(), Ps.end(), Part) == Ps.end()) continue;
		if (W.Fresh[I] > 0 || W.Grime[I] > 0) bAny = true;
		W.Fresh[I] = W.Grime[I] = W.Litres[I] = 0;
	}
	return bAny;
}

void Degrease(OilWet& W) { W = OilWet(); }

namespace OilRunsDetail
{
// Whether a share Upto of run R reaches Part (its band counts from the start).
bool Reaches(const OilRun& R, double Upto, const std::string& Part)
{
	if (Upto <= 0) return false;
	if (std::find(R.BandParts.begin(), R.BandParts.end(), Part) != R.BandParts.end()) return true;
	for (const RunSeg& G : R.Segs)
		if (G.Part == Part && G.From <= Upto + 1e-9) return true;
	return false;
}
} // namespace OilRunsDetail

bool FreshOn(const OilWet& W, const std::array<OilRun, OilLeakCount>& Runs, const std::string& Part)
{
	for (int I = 0; I < OilLeakCount; ++I)
		if (Reaches(Runs[I], W.Fresh[I], Part)) return true;
	return false;
}

bool GrimeOn(const OilWet& W, const std::array<OilRun, OilLeakCount>& Runs, const std::string& Part)
{
	for (int I = 0; I < OilLeakCount; ++I)
		if (Reaches(Runs[I], W.Grime[I], Part)) return true;
	return false;
}

std::string HighestFresh(const KindOil& K, const OilWet& W, const std::array<OilRun, OilLeakCount>& Runs)
{
	// The top of each wet run is its leak's own piece: the highest of those tops.
	std::string Best;
	double BestY = -1e9;
	for (int I = 0; I < OilLeakCount; ++I)
	{
		if (W.Fresh[I] <= 0 || !K.Has[I]) continue;
		const OilSource& S = K.Leaks[I];
		const double Y = S.Kind == OilSource::EKind::Band ? S.BandY : S.At.y;
		if (Y > BestY)
		{
			BestY = Y;
			Best = S.Part;
		}
	}
	return Best;
}

std::array<uint8_t, OilLeakCount * 2> Pack(const OilWet& W)
{
	std::array<uint8_t, OilLeakCount * 2> B{};
	for (int I = 0; I < OilLeakCount; ++I)
	{
		B[I * 2] = uint8_t(std::lround(Clamp(W.Fresh[I], 0, 1) * 255));
		B[I * 2 + 1] = uint8_t(std::lround(Clamp(W.Grime[I], 0, 1) * 255));
	}
	return B;
}

void Unpack(const uint8_t* Bytes, int N, OilWet& W)
{
	for (int I = 0; I < OilLeakCount && I * 2 + 1 < N; ++I)
	{
		W.Fresh[I] = Bytes[I * 2] / 255.0;
		W.Grime[I] = Bytes[I * 2 + 1] / 255.0;
	}
}
} // namespace DeadIronLeak
