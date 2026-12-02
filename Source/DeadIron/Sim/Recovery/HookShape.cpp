// The winch's hook as a real forged hook (HookShape.h).
#include "Recovery/HookShape.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
void HookMesh::Add(const HookMesh& O)
{
	const int B = int(Pos.size());
	Pos.insert(Pos.end(), O.Pos.begin(), O.Pos.end());
	Nrm.insert(Nrm.end(), O.Nrm.begin(), O.Nrm.end());
	for (int i : O.Tri) Tri.push_back(B + i);
}

namespace
{
// Two unit vectors square to T and to each other.
void Square(const V3& T, V3& U, V3& S)
{
	const V3 Up = std::fabs(T.y) < 0.9 ? V3(0, 1, 0) : V3(1, 0, 0);
	S = T.Cross(Up).Normalized();
	U = S.Cross(T).Normalized();
}
} // namespace

HookMesh TaperedTube(const std::vector<V3>& Path, const std::vector<double>& Radii, int Sides)
{
	HookMesh M;
	const int N = int(Path.size());
	if (N < 2 || int(Radii.size()) != N || Sides < 3) return M;
	// Frames carried along the path so the rings don't twist.
	V3 U, S;
	Square((Path[1] - Path[0]).Normalized(), U, S);
	std::vector<V3> Ts(static_cast<size_t>(N));
	for (int i = 0; i < N; i++)
	{
		const V3 T = (i == 0 ? Path[1] - Path[0] : i == N - 1 ? Path[size_t(N - 1)] - Path[size_t(N - 2)] : Path[size_t(i + 1)] - Path[size_t(i - 1)]).Normalized();
		Ts[size_t(i)] = T;
		S = T.Cross(U).Normalized();
		U = S.Cross(T).Normalized();
		for (int k = 0; k < Sides; k++)
		{
			const double a = 2 * Pi * k / Sides;
			const V3 D = S * std::cos(a) + U * std::sin(a);
			M.Pos.push_back(Path[size_t(i)] + D * Radii[size_t(i)]);
			M.Nrm.push_back(D);
		}
	}
	for (int i = 0; i < N - 1; i++)
		for (int k = 0; k < Sides; k++)
		{
			const int a = i * Sides + k, b = i * Sides + (k + 1) % Sides, c = (i + 1) * Sides + k, d = (i + 1) * Sides + (k + 1) % Sides;
			// (S = T x U: a ring's points go clockwise about T, so a, d, b faces out.)
			M.Tri.insert(M.Tri.end(), {a, d, b, a, c, d});
		}
	// The two ends: flat caps of their own (their own points, facing along the path).
	for (int End = 0; End < 2; End++)
	{
		const int i = End == 0 ? 0 : N - 1;
		const V3 Out = End == 0 ? -Ts[0] : Ts[size_t(N - 1)];
		const int Mid = int(M.Pos.size());
		M.Pos.push_back(Path[size_t(i)]);
		M.Nrm.push_back(Out);
		const int First = int(M.Pos.size());
		for (int k = 0; k < Sides; k++)
		{
			M.Pos.push_back(M.Pos[size_t(i * Sides + k)]);
			M.Nrm.push_back(Out);
		}
		for (int k = 0; k < Sides; k++)
		{
			const int p = First + k, q = First + (k + 1) % Sides;
			if (End == 0) M.Tri.insert(M.Tri.end(), {Mid, p, q});
			else M.Tri.insert(M.Tri.end(), {Mid, q, p});
		}
	}
	return M;
}

HookMesh Ring(const V3& C, const V3& A, double R, double r, int Around, int Sides)
{
	HookMesh M;
	V3 U, S;
	Square(A, U, S);
	for (int i = 0; i < Around; i++)
	{
		const double t = 2 * Pi * i / Around;
		const V3 Rad = S * std::cos(t) + U * std::sin(t);
		for (int k = 0; k < Sides; k++)
		{
			const double a = 2 * Pi * k / Sides;
			const V3 D = Rad * std::cos(a) + A * std::sin(a);
			M.Pos.push_back(C + Rad * R + D * r);
			M.Nrm.push_back(D);
		}
	}
	for (int i = 0; i < Around; i++)
		for (int k = 0; k < Sides; k++)
		{
			const int i2 = (i + 1) % Around, k2 = (k + 1) % Sides;
			const int a = i * Sides + k, b = i * Sides + k2, c = i2 * Sides + k, d = i2 * Sides + k2;
			M.Tri.insert(M.Tri.end(), {a, d, c, a, b, d});
		}
	return M;
}

HookMesh Box(const V3& Lo, const V3& Hi)
{
	HookMesh M;
	// Each face its own four points (flat normals).
	const V3 Ns[6] = {V3(1, 0, 0), V3(-1, 0, 0), V3(0, 1, 0), V3(0, -1, 0), V3(0, 0, 1), V3(0, 0, -1)};
	for (const V3& N : Ns)
	{
		V3 U, S;
		Square(N, U, S);
		const V3 Mid = (Lo + Hi) * 0.5;
		const V3 Half = (Hi - Lo) * 0.5;
		auto At = [&](double a, double b) {
			const V3 D = N + S * a + U * b;
			return V3(Mid.x + D.x * Half.x, Mid.y + D.y * Half.y, Mid.z + D.z * Half.z);
		};
		const int B = int(M.Pos.size());
		M.Pos.insert(M.Pos.end(), {At(-1, -1), At(1, -1), At(1, 1), At(-1, 1)});
		for (int k = 0; k < 4; k++) M.Nrm.push_back(N);
		// (S = N x U: (-1,-1) (1,-1) (1,1) goes clockwise about N, so taken the other way round.)
		M.Tri.insert(M.Tri.end(), {B, B + 2, B + 1, B, B + 3, B + 2});
	}
	return M;
}

HookParts WinchHook(const HookSize& Z)
{
	HookParts H;
	// The swivel eye: its top at the origin, its hole along x (across the hook).
	const V3 EyeC(0, 0, -(Z.EyeR + Z.EyeBar));
	H.Body.Add(Ring(EyeC, V3(1, 0, 0), Z.EyeR, Z.EyeBar, 24, 10));
	H.EyeC = EyeC;
	H.EyeR = Z.EyeR;
	H.EyeBar = Z.EyeBar;
	// The cable's loop, linked through the eye: square to it (its hole along y), its bottom wire lying in
	// the eye's hole a little under the eye's top bar, as a link hangs in the next: clear of the bar by a
	// millimetre at the top, and of the hole's sides (the hole is EyeR - EyeBar round).
	const double LoopBottom = EyeC.z + Z.EyeR - Z.EyeBar - Z.LoopBar - 0.001;
	H.LoopC = V3(0, 0, LoopBottom + Z.LoopR);
	H.LoopR = Z.LoopR;
	H.LoopBar = Z.LoopBar;
	H.Loop.Add(Ring(H.LoopC, V3(0, 1, 0), Z.LoopR, Z.LoopBar, 24, 8));
	H.LineAt = V3(0, 0, H.LoopC.z + Z.LoopR);
	// The shank: from inside the eye's bottom bar down to where the bight begins, with a collar.
	const double ShankTop = EyeC.z - Z.EyeR + Z.EyeBar * 0.5;
	std::vector<V3> Path;
	std::vector<double> Radii;
	for (int i = 0; i <= 4; i++)
	{
		const double f = i / 4.0;
		Path.push_back(V3(0, 0, ShankTop + (Z.ShankTo - ShankTop) * f));
		Radii.push_back(Z.Shank * (i == 1 ? 1.25 : 1.0));
	}
	// The bight: about a centre beside the shank's foot, from the shank down, round under and up the
	// other side, tapering to the point.
	const V3 C(Z.BightR, 0, Z.ShankTo);
	const int Steps = 22;
	for (int i = 1; i <= Steps; i++)
	{
		const double f = double(i) / Steps;
		const double th = Pi + f * Z.Sweep * Pi / 180.0; // 180 deg is the shank's side
		Path.push_back(V3(C.x + Z.BightR * std::cos(th), 0, C.z + Z.BightR * std::sin(th)));
		// Thickest at the bottom (where it bears), thinning to the point.
		const double R = f < 0.35 ? Z.Shank + (Z.Bar - Z.Shank) * (f / 0.35) : Z.Bar + (Z.Tip - Z.Bar) * std::pow((f - 0.35) / 0.65, 1.3);
		Radii.push_back(R);
	}
	H.Body.Add(TaperedTube(Path, Radii, 12));
	H.TipAt = Path.back();
	H.Seat = V3(C.x, 0, C.z - Z.BightR + Z.Bar);
	// The throat: from the point's bar to the shank's bar.
	H.Throat = std::max(0.0, H.TipAt.x - Z.Tip - Z.Shank);
	// The latch: a thin strip of spring steel from the shank, just above the point, resting on its tip.
	const double Lz = H.TipAt.z + Z.Tip * 0.5;
	H.Latch.Add(Box(V3(Z.Shank * 0.6, -0.005, Lz - 0.0015), V3(H.TipAt.x + Z.Tip * 0.3, 0.005, Lz + 0.0015)));
	return H;
}
} // namespace DeadIronSim
