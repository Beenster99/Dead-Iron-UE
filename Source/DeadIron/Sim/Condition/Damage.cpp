// Dead Iron src/sim/damage.ts and src/view/truck/wreckage.ts at 64766a9 (see Damage.h).
#include "Condition/Damage.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace DeadIronCondition
{
using DeadIronSim::Len3;

const DamageTuning& Damage()
{
	static const DamageTuning T;
	return T;
}

namespace DamageDetail
{
// Dead Iron CONFIG.damage.skins: her outline as stations [z, top, half-width, bottom] (design frame, m).
using Station = std::vector<double>;
const std::map<std::string, std::vector<Station>>& Skins()
{
	static const std::map<std::string, std::vector<Station>> S = {
		{"ranger", {{-3.4, 1.0, 1.15, 0.75}, {-3.0, 1.85, 1.2, 0.85}, {-1.45, 1.9, 1.2, 0.85}, {-1.37, 2.65, 1.1, 1.1}, {0.14, 2.65, 1.1, 1.1}, {0.27, 2.4, 1.2, 1.4}, {3.35, 2.4, 1.2, 0.9}}},
		{"gunner", {{-3.4, 1.0, 1.15, 0.75}, {-3.0, 1.85, 1.2, 0.85}, {-1.45, 1.9, 1.2, 0.85}, {-1.37, 2.65, 1.1, 1.1}, {0.14, 2.65, 1.1, 1.1}, {0.27, 2.4, 1.2, 1.4}, {3.35, 2.4, 1.2, 0.9}}},  // STAND-IN: ranger's, until N2/N3
		{"surveyor", {{-3.4, 1.0, 1.15, 0.75}, {-3.0, 1.85, 1.2, 0.85}, {-1.45, 1.9, 1.2, 0.85}, {-1.37, 2.65, 1.1, 1.1}, {0.14, 2.65, 1.1, 1.1}, {0.36, 2.3, 1.17, 1.1}, {1.55, 2.3, 1.17, 1.1}, {1.6, 1.5, 1.17, 1.1}, {4.05, 1.5, 1.17, 0.9}}},
		{"carrier", {{-3.4, 1.0, 1.15, 0.75}, {-3.0, 1.85, 1.2, 0.85}, {-1.45, 1.9, 1.2, 0.85}, {-1.37, 2.65, 1.1, 1.1}, {0.14, 2.65, 1.1, 1.1}, {0.32, 1.3, 1.2, 1.0}, {7.3, 1.3, 1.2, 0.7}}},
		{"drover", {{-3.45, 3.0, 1.25, 0.85}, {-3.2, 3.3, 1.27, 1.0}, {-1.5, 3.3, 1.27, 1.0}, {-1.4, 1.55, 1.25, 1.3}, {0.0, 1.55, 1.25, 1.3}, {0.05, 2.15, 1.25, 1.3}, {2.35, 2.15, 1.25, 1.3}, {2.45, 1.55, 1.25, 1.3}, {4.85, 1.55, 1.25, 0.9}}},
		{"scout", {{-1.9, 0.95, 0.84, 0.55}, {-1.72, 1.12, 0.84, 0.6}, {-0.55, 1.19, 0.84, 0.6}, {-0.45, 1.9, 0.8, 0.6}, {1.8, 1.95, 0.8, 0.6}, {1.85, 1.2, 0.8, 0.5}}},
		{"wayfarer", {{-2.13, 0.9, 0.92, 0.5}, {-2.05, 1.14, 0.9, 0.62}, {-0.55, 1.14, 0.9, 0.62}, {-0.3, 1.82, 0.9, 0.62}, {2.62, 1.82, 0.9, 0.62}, {2.68, 1.2, 0.9, 0.5}}},
		{"colossus", {{-3.9, 1.1, 1.4, 0.85}, {-3.7, 2.1, 1.4, 1.3}, {-1.25, 2.1, 1.4, 1.3}, {-1.2, 3.05, 1.25, 1.4}, {0.8, 3.05, 1.25, 1.4}, {1.0, 2.36, 1.42, 1.5}, {4.1, 2.36, 1.42, 1.5}, {4.2, 1.1, 0.6, 0.85}}},
		{"sixty", {{-4.7, 1.85, 1.7, 0.95}, {-4.5, 1.25, 1.7, 0.95}, {4.9, 1.25, 1.7, 0.95}}},
	};
	return S;
}

// Her outline at z: top, half-width, bottom (straight lines between the stations).
void StationAt(const std::vector<Station>& St, double Z, double& Top, double& H, double& Bottom)
{
	auto Set = [&](const Station& S) { Top = S[1], H = S[2], Bottom = S[3]; };
	if (Z <= St[0][0]) return Set(St[0]);
	for (size_t i = 1; i < St.size(); i++)
	{
		if (Z > St[i][0]) continue;
		const Station& A = St[i - 1];
		const Station& B = St[i];
		const double u = (Z - A[0]) / std::max(1e-6, B[0] - A[0]);
		Top = A[1] + (B[1] - A[1]) * u, H = A[2] + (B[2] - A[2]) * u, Bottom = A[3] + (B[3] - A[3]) * u;
		return;
	}
	Set(St.back());
}

double Round3(double V) { return std::round(V * 1000) / 1000; }
} // namespace DamageDetail

bool HasSkin(const std::string& Kind) { return DamageDetail::Skins().count(Kind) > 0; }

const std::vector<SkinPoint>& SkinOf(const std::string& Kind)
{
	static std::map<std::string, std::vector<SkinPoint>> Made;
	auto Found = Made.find(Kind);
	if (Found != Made.end()) return Found->second;
	std::vector<SkinPoint>& Out = Made[Kind];
	auto It = DamageDetail::Skins().find(Kind);
	if (It == DamageDetail::Skins().end()) return Out;
	const std::vector<DamageDetail::Station>& St = It->second;
	const double D = Damage().Spacing;
	const double z0 = St.front()[0], z1 = St.back()[0];
	auto Add = [&](double x, double y, double z, double nx, double ny, double nz) { Out.push_back({V3(x, y, z), V3(nx, ny, nz).Normalized()}); };
	const int Steps = std::max(2, int(std::round((z1 - z0) / D)));
	for (int k = 0; k <= Steps; k++)
	{
		const double z = z0 + ((z1 - z0) * k) / Steps;
		double Top, h, Bottom;
		DamageDetail::StationAt(St, z, Top, h, Bottom);
		// Her top: its two edges (a roll lands on them first), and across it.
		for (double s : {-1.0, 1.0}) Add(s * h, Top, z, s, 1, 0);
		for (double x = -h + D; x < h - D / 2; x += D) Add(x, Top, z, 0, 1, 0);
		// Her sides, from her bottom up.
		const int Rows = std::max(1, int(std::round((Top - Bottom) / D)));
		for (int r = 0; r < Rows; r++)
			for (double s : {-1.0, 1.0}) Add(s * h, Bottom + ((Top - Bottom) * r) / Rows, z, s, 0, 0);
	}
	// Her two ends.
	for (int e = 0; e < 2; e++)
	{
		const double z = e == 0 ? z0 : z1, nz = e == 0 ? -1 : 1;
		double Top, h, Bottom;
		DamageDetail::StationAt(St, z, Top, h, Bottom);
		for (double y = Bottom; y <= Top + 1e-6; y += D)
			for (double x = -h; x <= h + 1e-6; x += D) Add(x, y, z, std::fabs(x) > h - D / 2 ? DeadIronSim::Sign(x) * 0.5 : 0, 0, nz);
	}
	return Out;
}

std::vector<double> StepDamage(const std::string& Kind, const Pose& P, const V3& Com, double Mass, const DeadIronSim::ITerrain& Ground,
	std::vector<Knock>& Knocks, SkinMemory& Memory)
{
	const std::vector<SkinPoint>& Skin = SkinOf(Kind);
	std::vector<double> Out;
	if (Skin.empty()) return Out;
	const DamageTuning& D = Damage();
	const bool bFresh = Memory.Last.size() != Skin.size();
	if (bFresh) Memory.Last.assign(Skin.size(), 0.f);
	std::vector<DeadIronSim::Obstacle> Near;
	Ground.ObstaclesNear(P.Pos.x, P.Pos.z, 8, Near);
	struct Hit
	{
		size_t I;
		double V;
		V3 Into, World;
	};
	std::vector<Hit> Hits;
	for (size_t i = 0; i < Skin.size(); i++)
	{
		const SkinPoint& S = Skin[i];
		const V3 r = (S.P - Com).Rotated(P.Rot);
		const V3 wp = r + P.Pos;
		// How fast this point of her is going (her speed, and her turning about her centre).
		const V3 pv = P.AngVel.Cross(r) + P.Vel;
		const double GroundY = Ground.Height(wp.x, wp.z);
		double Depth = GroundY - wp.y;
		bool bInto = false;
		V3 Into;
		double Closing = 0;
		if (Depth > 0)
		{
			const V3 gn = Ground.Normal(wp.x, wp.z);
			Closing = -(pv.x * gn.x + pv.y * gn.y + pv.z * gn.z);
			// (The way the ground pushes her panel in: out of the ground.)
			Into = gn;
			bInto = true;
		}
		else if (wp.y - GroundY < D.TreeHeight)
		{
			// Into a tree or a rock (upright posts)?
			for (const DeadIronSim::Obstacle& O : Near)
			{
				const double dx = wp.x - O.X, dz = wp.z - O.Z;
				const double d = DeadIronSim::Len2(dx, dz);
				if (d >= O.R || d < 1e-6) continue;
				Depth = O.R - d;
				Closing = -(pv.x * dx + pv.z * dz) / d;
				Into = V3(dx / d, 0, dz / d);
				bInto = true;
				break;
			}
		}
		const float Was = Memory.Last[i];
		Memory.Last[i] = float(Depth);
		// (Only as it goes in, and not the first tick she is looked at: a truck made on her side is not hit.)
		if (bFresh || !bInto || Depth <= 0 || Was > 0 || Closing <= D.Threshold) continue;
		// (Only where the push meets her outside face on: not a point dragged sideways into the ground edge-on.)
		if (S.N.Rotated(P.Rot).Dot(Into) > -0.3) continue;
		Hits.push_back({i, Closing, Into, wp});
	}
	if (Hits.empty()) return Out;
	// The places hit: the hardest first, and every hit within 0.9 m of it the same place.
	std::stable_sort(Hits.begin(), Hits.end(), [](const Hit& A, const Hit& B) { return A.V > B.V; });
	std::vector<Hit> Places;
	for (const Hit& H : Hits)
	{
		if (int(Places.size()) >= D.PerTick) break;
		bool bNear = false;
		for (const Hit& Q : Places) bNear = bNear || (Q.World - H.World).Length() < 0.9;
		if (!bNear) Places.push_back(H);
	}
	const Quat Inv = P.Rot.Conjugate();
	for (const Hit& H : Places)
	{
		const double Soft = Ground.Softness(H.World.x, H.World.z);
		const double E = 0.5 * Mass * (D.Share / Places.size()) * (H.V * H.V - D.Threshold * D.Threshold) * (1 - D.Soft * Soft);
		const double Depth = std::min(D.Deepest, E / (D.Crush * (Mass / 1000)));
		if (Depth < D.Least) continue;
		AddKnock(Knocks, Skin[H.I].P, H.Into.Rotated(Inv), Depth, int(H.I));
		Out.push_back(H.V - D.Threshold);
	}
	return Out;
}

void AddKnock(std::vector<Knock>& List, const V3& At, const V3& Into, double Depth, int Seed)
{
	using DamageDetail::Round3;
	const DamageTuning& D = Damage();
	const double l = Into.Length() > 0 ? Into.Length() : 1;
	auto Radius = [&](double d) { return D.RadiusLo + (D.RadiusHi - D.RadiusLo) * std::min(1.0, d / D.Deepest); };
	auto Dist = [&](const Knock& K) { return (K.At - At).Length(); };
	Knock* Close = nullptr;
	for (Knock& K : List)
		if (Dist(K) < D.Merge)
		{
			Close = &K;
			break;
		}
	if (!Close && int(List.size()) >= D.Most)
	{
		Close = &List[0];
		for (Knock& K : List)
			if (Dist(K) < Dist(*Close)) Close = &K;
	}
	if (Close)
	{
		// (Deeper, a little wider.)
		const double Deeper = std::min(D.Deepest * 1.5, Close->Depth + Depth * D.Deepen);
		Close->Depth = Round3(Deeper);
		Close->R = Round3(std::max(Close->R, Radius(Deeper)));
		return;
	}
	Knock K;
	K.At = V3(Round3(At.x), Round3(At.y), Round3(At.z));
	K.Into = V3(Round3(Into.x / l), Round3(Into.y / l), Round3(Into.z / l));
	K.R = Round3(Radius(Depth));
	K.Depth = Round3(Depth);
	K.Seed = int((int64_t(Seed) * 7919 + int64_t(List.size()) * 104729) % 100000);
	List.push_back(K);
}

Stream::Stream(double Seed) { S = (int64_t(std::fabs(std::floor(Seed))) % 2147483646) + 1; }
double Stream::operator()()
{
	S = (S * 16807) % 2147483647;
	return double(S - 1) / 2147483646.0;
}

Crease CreaseOf(const V3& At, const V3& Into0, double R, double Depth, int Seed)
{
	const DamageTuning& L = Damage();
	const V3 Into = Into0.Normalized();
	const V3 t1 = Into.Cross(std::fabs(Into.y) < 0.9 ? V3(0, 1, 0) : V3(1, 0, 0)).Normalized();
	const V3 t2 = Into.Cross(t1);
	// (Its own stream: the crumple's hollows stay as they were drawn before it had one.)
	Stream r(Seed * 7 + 13);
	const double a = r() * 3.14159265358979323846;
	const V3 Along = t1 * std::cos(a) + t2 * std::sin(a);
	const V3 Across = Into.Cross(Along);
	const double Half = R * (L.CreaseLenLo + (L.CreaseLenHi - L.CreaseLenLo) * r());
	// (Through or just beside the middle, the kink a little to one side, somewhere along its middle third.)
	V3 Mid = At;
	Mid.AddScaled(Across, (r() - 0.5) * 0.3 * R);
	Mid.AddScaled(Along, (r() - 0.5) * 0.3 * R);
	const double KinkAt = (r() - 0.5) * 0.6 * Half;
	const double KinkOff = (r() < 0.5 ? -1 : 1) * (0.08 + 0.12 * r()) * Half;
	Crease C;
	C.A = Mid + Along * -Half;
	C.B = Mid + Along * Half;
	C.K = Mid + Along * KinkAt + Across * KinkOff;
	C.Wide = std::min(L.CreaseWideHi, std::max(L.CreaseWideLo, R * L.CreaseWide));
	C.Depth = Depth > 0 ? Depth * L.CreaseDeep : 0.0;
	return C;
}

void Crumple(const V3& At, const V3& Into0, double R, double Depth, int Seed, std::vector<Dent>& Out)
{
	const DamageTuning& L = Damage();
	const V3 Into = Into0.Normalized();
	Dent Main{At, Into, R, Depth, R >= L.CrushFrom ? L.CrushFlat : 0.0};
	Out.push_back(Main);
	// Across the panel there: two ways at right angles to the way in.
	const V3 t1 = Into.Cross(std::fabs(Into.y) < 0.9 ? V3(0, 1, 0) : V3(1, 0, 0)).Normalized();
	const V3 t2 = Into.Cross(t1);
	Stream r(Seed + 1);
	const int n = int(std::round(L.CrumpleLo + (L.CrumpleHi - L.CrumpleLo) * std::min(1.0, std::fabs(Depth) / L.Deepest)));
	for (int i = 0; i < n; i++)
	{
		const double a = r() * 3.14159265358979323846 * 2;
		const double d = std::sqrt(r()) * 0.75 * R;
		const double Sub = R * (L.SubLo + (L.SubHi - L.SubLo) * r());
		const double Deep = Depth * (L.SubDepthLo + (L.SubDepthHi - L.SubDepthLo) * r());
		V3 P = At;
		P.AddScaled(t1, std::cos(a) * d);
		P.AddScaled(t2, std::sin(a) * d);
		Out.push_back({P, Into, Sub, r() < L.Bulge ? -0.6 * Deep : Deep, 0});
	}
	// Its crease: the metal folded sharp along a line, deepest at its kink, fading out to its ends.
	const Crease C = CreaseOf(At, Into, R, Depth, Seed);
	if (C.Depth <= 0) return;
	const int G = int(Out.size()) + 1;
	auto Run = [&](const V3& From, const V3& To, double Ta, double Tb) {
		Dent D;
		D.At = (From + To) * 0.5;
		D.Into = Into;
		D.R = (To - From).Length() * 0.5 + C.Wide;
		D.Depth = C.Depth;
		D.CrA = From, D.CrB = To;
		D.Wide = C.Wide, D.TaperA = Ta, D.TaperB = Tb;
		D.Group = G;
		Out.push_back(D);
	};
	Run(C.A, C.K, 0.0, 1.0);
	Run(C.K, C.B, 1.0, 0.0);
}

// How far P is from the run From..To (any units), and where along it (0..1).
double ToRun(const V3& P, const V3& From, const V3& To, double* At)
{
	const V3 Ab = To - From;
	const double L2 = Ab.LengthSq();
	const double t = L2 > 0 ? std::min(1.0, std::max(0.0, (P - From).Dot(Ab) / L2)) : 0.0;
	if (At) *At = t;
	return (P - (From + Ab * t)).Length();
}

// ---------------------------------------------------------------- pressing a mesh

namespace PressDetail
{
struct Ctx
{
	const Mesh* Src;
	std::vector<float>* Out;
	const std::vector<Dent>* Dents;
	double Scale;
	int Stride, P;
	bool bCut = false;
	size_t Budget;
};

double Len(const float* a, const float* b, int P) { return Len3(a[P] - b[P], a[P + 1] - b[P + 1], a[P + 2] - b[P + 2]); }

void Split(Ctx& C, std::vector<float>& A, std::vector<float>& B, std::vector<float>& Cc, const std::vector<size_t>& Near, int Depth)
{
	const int P = C.P;
	const double cx = (A[P] + B[P] + Cc[P]) / 3, cy = (A[P + 1] + B[P + 1] + Cc[P + 1]) / 3, cz = (A[P + 2] + B[P + 2] + Cc[P + 2]) / 3;
	const double Rad = std::max({Len3(A[P] - cx, A[P + 1] - cy, A[P + 2] - cz), Len3(B[P] - cx, B[P + 1] - cy, B[P + 2] - cz), Len3(Cc[P] - cx, Cc[P + 1] - cy, Cc[P + 2] - cz)});
	const V3 u(B[P] - A[P], B[P + 1] - A[P + 1], B[P + 2] - A[P + 2]);
	const V3 v(Cc[P] - A[P], Cc[P + 1] - A[P + 1], Cc[P + 2] - A[P + 2]);
	const V3 n = u.Cross(v);
	const double nl = n.Length() > 0 ? n.Length() : 1;
	// (The finest edge any dent reaching this triangle asks for. Only a face a dent pushes face on needs
	// cutting: one edge-on to it only slides along itself.)
	std::vector<size_t> Ds;
	double Want = 1e30;
	const DamageTuning& L = Damage();
	for (size_t k : Near)
	{
		const Dent& d = (*C.Dents)[k];
		const double r = d.R * C.Scale;
		const V3 dd(cx - d.At.x * C.Scale, cy - d.At.y * C.Scale, cz - d.At.z * C.Scale);
		if (dd.LengthSq() >= (r + Rad) * (r + Rad) || std::fabs(n.Dot(d.Into) / nl) < 0.4) continue;
		if (d.Wide > 0)
		{
			// (A crease's run: only the triangles its fold reaches, cut fine enough to show it sharp.)
			const V3 c(cx, cy, cz);
			if (ToRun(c, d.CrA * C.Scale, d.CrB * C.Scale, nullptr) >= Rad + d.Wide * C.Scale) continue;
			Ds.push_back(k);
			Want = std::min(Want, std::max(L.CreaseEdgeFine, d.Wide * L.CreaseEdge) * C.Scale);
			continue;
		}
		Ds.push_back(k);
		Want = std::min(Want, std::min(L.EdgeHi, std::max(L.EdgeLo, d.R / 3)) * C.Scale);
	}
	const double ab = Len(A.data(), B.data(), P), bc = Len(B.data(), Cc.data(), P), ca = Len(Cc.data(), A.data(), P);
	const double Most = std::max({ab, bc, ca});
	if (Ds.empty() || Depth > 18 || Most <= Want || C.Out->size() / size_t(C.Stride) >= C.Budget)
	{
		C.Out->insert(C.Out->end(), A.begin(), A.end());
		C.Out->insert(C.Out->end(), B.begin(), B.end());
		C.Out->insert(C.Out->end(), Cc.begin(), Cc.end());
		return;
	}
	C.bCut = true;
	// (Turned so the longest edge is a-b.)
	std::vector<float>*a = &A, *b = &B, *c = &Cc;
	if (bc == Most) a = &B, b = &Cc, c = &A;
	else if (ca == Most) a = &Cc, b = &A, c = &B;
	std::vector<float> M(size_t(C.Stride));
	for (int i = 0; i < C.Stride; i++) M[size_t(i)] = ((*a)[size_t(i)] + (*b)[size_t(i)]) * 0.5f;
	std::vector<float> A2 = *a, B2 = *b, C2 = *c, M2 = M;
	Split(C, A2, M, C2, Ds, Depth + 1);
	std::vector<float> C3 = *c;
	Split(C, M2, B2, C3, Ds, Depth + 1);
}
} // namespace PressDetail

int Press(Mesh& M, const std::vector<Dent>& Dents, double Scale, size_t MostCorners)
{
	if (Dents.empty() || M.V.empty()) return 0;
	const int S = M.Stride, P = M.Pos;
	// Her panels are a few big flat faces with points only at their corners: where a dent reaches,
	// they are cut into small triangles first, so it has points to press.
	std::vector<float> Out;
	Out.reserve(M.V.size());
	PressDetail::Ctx C{&M, &Out, &Dents, Scale, S, P, false, MostCorners};
	std::vector<size_t> All(Dents.size());
	for (size_t i = 0; i < All.size(); i++) All[i] = i;
	const size_t N = M.Corners();
	for (size_t t = 0; t + 2 < N; t += 3)
	{
		std::vector<float> A(M.V.begin() + long(t * S), M.V.begin() + long((t + 1) * S));
		std::vector<float> B(M.V.begin() + long((t + 1) * S), M.V.begin() + long((t + 2) * S));
		std::vector<float> Cc(M.V.begin() + long((t + 2) * S), M.V.begin() + long((t + 3) * S));
		PressDetail::Split(C, A, B, Cc, All, 0);
	}
	M.V.swap(Out);
	// Each corner moved by every dent that reaches it, reckoned from where it was (so the order they
	// are pressed in does not matter): a smooth hollow, deepest in the middle, nothing at its edge; a
	// crushed one flat-floored. Its normal tilted by the hollow's slope there.
	int Moved = 0;
	for (size_t i = 0; i < M.Corners(); i++)
	{
		float* v = &M.V[i * size_t(S)];
		const V3 q0(v[P] / Scale, v[P + 1] / Scale, v[P + 2] / Scale);
		const bool bN = M.Nrm >= 0;
		const V3 n = bN ? V3(v[M.Nrm], v[M.Nrm + 1], v[M.Nrm + 2]) : V3();
		V3 Shift, Tilt;
		bool bMoved = false;
		// (A crease's runs: the deepest of them here counts, so its kink is not pressed twice.)
		int Group = 0;
		double GroupS = 0;
		V3 GroupG, GroupIn;
		auto Fold = [&]() {
			if (GroupS <= 0) return;
			Shift.AddScaled(GroupIn, GroupS);
			bMoved = true;
			if (bN) Tilt.AddScaled(GroupG - n * GroupG.Dot(n), GroupIn.Dot(n));
			GroupS = 0;
		};
		for (const Dent& d : Dents)
		{
			if (d.Wide > 0)
			{
				if (d.Group != Group) Fold(), Group = d.Group;
				// The way along the run and the place, both flat on the panel (across the way in).
				const V3 Ab0 = d.CrB - d.CrA;
				const V3 Ab = Ab0 - d.Into * Ab0.Dot(d.Into);
				const V3 Rel0 = q0 - d.CrA;
				const V3 Rel = Rel0 - d.Into * Rel0.Dot(d.Into);
				const double L2 = Ab.LengthSq();
				if (L2 <= 0) continue;
				const double Raw = Rel.Dot(Ab) / L2;
				const double t = std::min(1.0, std::max(0.0, Raw));
				const V3 Perp = Rel - Ab * t;
				const double Dist = Perp.Length();
				if (Dist >= d.Wide) continue;
				const double Taper = d.TaperA + (d.TaperB - d.TaperA) * t;
				const double V = 1 - Dist / d.Wide;
				const double Here = d.Depth * Taper * V;
				if (Here <= GroupS) continue;
				// ds/dp: the fold's sides (sharp: the same slope all the way to its line), and its taper.
				V3 G = Dist > 1e-9 ? Perp * (-d.Depth * Taper / d.Wide / Dist) : V3();
				if (Raw > 0 && Raw < 1) G.AddScaled(Ab, d.Depth * V * (d.TaperB - d.TaperA) / L2);
				GroupS = Here, GroupG = G, GroupIn = d.Into;
				continue;
			}
			const V3 rel = q0 - d.At;
			const double q = rel.LengthSq() / (d.R * d.R);
			if (q >= 1) continue;
			const double f = d.Flat;
			const double u = q <= f ? 0 : (q - f) / (1 - f);
			const double w = (1 - u) * (1 - u);
			Shift.AddScaled(d.Into, d.Depth * w);
			bMoved = true;
			if (!bN || q <= f) continue;
			// The surface moved along the way in by s(p) = depth w: its new normal is n less the slope of s
			// along the surface times (way in . n). ds/dp = depth (-2 (1 - u) / (1 - f)) (2 rel / r^2).
			const V3 g = rel * (d.Depth * -2 * (1 - u) / (1 - f) * 2 / (d.R * d.R));
			Tilt.AddScaled(g - n * g.Dot(n), d.Into.Dot(n));
		}
		Fold();
		if (!bMoved) continue;
		Moved++;
		v[P] = float(v[P] + Shift.x * Scale);
		v[P + 1] = float(v[P + 1] + Shift.y * Scale);
		v[P + 2] = float(v[P + 2] + Shift.z * Scale);
		if (bN)
		{
			const V3 m = (n - Tilt).Normalized();
			v[M.Nrm] = float(m.x), v[M.Nrm + 1] = float(m.y), v[M.Nrm + 2] = float(m.z);
		}
	}
	return Moved;
}
} // namespace DeadIronCondition
