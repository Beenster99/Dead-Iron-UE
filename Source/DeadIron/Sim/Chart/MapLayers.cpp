#include "Chart/MapLayers.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronChart
{
namespace
{
using DeadIronDirector::Point;

// How each style is drawn. Widths: the line's metres x the zoom (pixels a metre) x Exag, held between MinPx and
// MaxPx. Shown from ShowFrom pixels a metre, fading in until ShowFull. Dash/Gap in pixels (0: solid).
struct Def
{
	uint8_t R, G, B;
	float A;
	double RealW, Exag, MinPx, MaxPx;
	double Dash, Gap;
	double ShowFrom, ShowFull;
	bool bCased;
};

const Def& Style(EStyle S)
{
	static const Def Defs[int(EStyle::Count)] = {
		/* Sheep      */ {92, 62, 36, 0.9f, 0.5, 1.5, 1.5, 2.6, 2.0, 3.0, 0, 0, false},
		/* SheepRocky */ {84, 84, 92, 0.95f, 0.5, 1.5, 1.7, 2.8, 2.2, 2.4, 0, 0, false},
		/* Fence      */ {58, 56, 52, 0.75f, 0.2, 1.0, 1.0, 1.4, 4.0, 2.5, 0.35, 0.6, false},
		/* Wall       */ {44, 42, 40, 0.85f, 0.9, 1.0, 1.2, 2.2, 0, 0, 0.25, 0.45, false},
		/* Stream     */ {74, 138, 178, 0.95f, 2.0, 1.1, 1.2, 9.0, 0, 0, 0, 0, false},
		/* River      */ {64, 124, 172, 1.0f, 6.0, 1.1, 2.2, 16.0, 0, 0, 0, 0, false},
		/* Path       */ {170, 38, 24, 0.95f, 1.0, 1.5, 2.2, 3.4, 6.0, 3.5, 0, 0, false},
		/* PathRocky  */ {120, 36, 30, 0.95f, 1.0, 1.5, 2.4, 3.6, 3.0, 3.0, 0, 0, false},
		/* Bridleway  */ {170, 38, 24, 0.95f, 1.6, 1.5, 1.9, 3.4, 12.0, 4.0, 0, 0, false},
		/* Cycleway   */ {36, 84, 168, 0.95f, 1.5, 1.5, 1.8, 3.2, 8.0, 3.5, 0, 0, false},
		/* Track      */ {246, 238, 218, 1.0f, 3.5, 1.5, 2.0, 13.0, 0, 0, 0, 0, true},
		/* Service    */ {255, 255, 255, 1.0f, 4.0, 1.5, 2.0, 14.0, 0, 0, 0, 0, true},
		/* Minor      */ {250, 228, 128, 1.0f, 5.0, 1.5, 2.8, 16.0, 0, 0, 0, 0, true},
		/* Road       */ {234, 146, 70, 1.0f, 7.0, 1.5, 3.4, 20.0, 0, 0, 0, 0, true},
	};
	return Defs[int(S)];
}

// The ink round the cased ways.
constexpr uint8_t CaseR = 62, CaseG = 46, CaseB = 32;

double Fade(const Def& D, double S)
{
	if (D.ShowFull <= D.ShowFrom) return S >= D.ShowFrom ? 1.0 : 0.0;
	return std::clamp((S - D.ShowFrom) / (D.ShowFull - D.ShowFrom), 0.0, 1.0);
}

double WidthPx(const Def& D, double WidthM, double S)
{
	const double M = WidthM > 0 ? WidthM : D.RealW;
	return std::clamp(M * S * D.Exag, D.MinPx, D.MaxPx);
}

void Boxed(LayerLine& L)
{
	L.X0 = L.Z0 = 1e30;
	L.X1 = L.Z1 = -1e30;
	for (const Point& P : L.Pts)
	{
		L.X0 = std::min(L.X0, P.X);
		L.X1 = std::max(L.X1, P.X);
		L.Z0 = std::min(L.Z0, P.Z);
		L.Z1 = std::max(L.Z1, P.Z);
	}
}

// The way's direction nearest a place (unit, along the way), and how far off it is.
bool NearestDir(const std::vector<DeadIronDirector::Line>& Ways, double X, double Z, double& DX, double& DZ, EStyle& On)
{
	double Best = 1e30;
	for (const DeadIronDirector::Line& W : Ways)
		for (size_t I = 1; I < W.Pts.size(); ++I)
		{
			const Point& A = W.Pts[I - 1];
			const Point& B = W.Pts[I];
			const double Ex = B.X - A.X, Ez = B.Z - A.Z, Len2 = Ex * Ex + Ez * Ez;
			if (Len2 < 1e-9) continue;
			const double T = std::clamp(((X - A.X) * Ex + (Z - A.Z) * Ez) / Len2, 0.0, 1.0);
			const double D2 = std::pow(A.X + Ex * T - X, 2) + std::pow(A.Z + Ez * T - Z, 2);
			if (D2 < Best)
			{
				Best = D2;
				const double Len = std::sqrt(Len2);
				DX = Ex / Len;
				DZ = Ez / Len;
				On = WayStyle(W.Kind);
			}
		}
	return Best < 40.0 * 40.0;
}

// A view's polyline: into its pixels, points closer than a pixel to the last one kept left out.
void ToPx(const View& V, const std::vector<Point>& Pts, std::vector<float>& Out)
{
	Out.clear();
	float Lx = 0, Ly = 0;
	for (size_t I = 0; I < Pts.size(); ++I)
	{
		const float X = float((Pts[I].X - V.X0) / V.Mx), Y = float((Pts[I].Z - V.Z0) / V.Mz);
		if (I > 0 && I + 1 < Pts.size() && std::hypot(X - Lx, Y - Ly) < 1.0f) continue;
		Out.push_back(X);
		Out.push_back(Y);
		Lx = X;
		Ly = Y;
	}
}

void Emit(std::vector<Stroke>& Out, std::vector<float>&& P, uint8_t R, uint8_t G, uint8_t B, double A, double Thick)
{
	if (P.size() < 4 || A <= 0.01) return;
	Stroke S;
	S.P = std::move(P);
	S.R = R;
	S.G = G;
	S.B = B;
	S.A = float(A);
	S.Thick = float(Thick);
	Out.push_back(std::move(S));
}

// A pixel polyline, solid or in dashes (the pattern carried on round the bends).
void EmitLine(std::vector<Stroke>& Out, const std::vector<float>& P, uint8_t R, uint8_t G, uint8_t B, double A, double Thick, double Dash, double Gap)
{
	if (P.size() < 4) return;
	if (Dash <= 0)
	{
		Emit(Out, std::vector<float>(P), R, G, B, A, Thick);
		return;
	}
	const double Period = Dash + Gap;
	double Phase = 0;
	std::vector<float> Cur;
	for (size_t I = 2; I + 1 < P.size(); I += 2)
	{
		const double X0 = P[I - 2], Y0 = P[I - 1], X1 = P[I], Y1 = P[I + 1];
		const double Len = std::hypot(X1 - X0, Y1 - Y0);
		double T = 0;
		while (T < Len)
		{
			const double In = std::fmod(Phase, Period);
			const bool bOn = In < Dash;
			const double Step = std::min(Len - T, bOn ? Dash - In : Period - In);
			if (bOn)
			{
				if (Cur.empty())
				{
					Cur.push_back(float(X0 + (X1 - X0) * T / Len));
					Cur.push_back(float(Y0 + (Y1 - Y0) * T / Len));
				}
				Cur.push_back(float(X0 + (X1 - X0) * (T + Step) / Len));
				Cur.push_back(float(Y0 + (Y1 - Y0) * (T + Step) / Len));
				if (In + Step >= Dash - 1e-6)
				{
					Emit(Out, std::move(Cur), R, G, B, A, Thick);
					Cur.clear();
				}
			}
			T += std::max(Step, 1e-6);
			Phase += std::max(Step, 1e-6);
		}
	}
	Emit(Out, std::move(Cur), R, G, B, A, Thick);
}

// A small square dot (a gate, a stile).
void Dot(std::vector<Stroke>& Out, float X, float Y, double D, uint8_t R, uint8_t G, uint8_t B, double A)
{
	Emit(Out, {float(X - D * 0.5), Y, float(X + D * 0.5), Y}, R, G, B, A, D);
}
} // namespace

EStyle WayStyle(const std::string& K)
{
	if (K == "primary" || K == "secondary" || K == "tertiary" || K == "trunk") return EStyle::Road;
	if (K == "unclassified" || K == "residential") return EStyle::Minor;
	if (K == "service") return EStyle::Service;
	return EStyle::Track;
}

EStyle TrailStyle(const std::string& K, bool bRocky)
{
	if (K == "sheep") return bRocky ? EStyle::SheepRocky : EStyle::Sheep;
	if (K == "bridleway") return EStyle::Bridleway;
	if (K == "cycleway") return EStyle::Cycleway;
	return bRocky ? EStyle::PathRocky : EStyle::Path;
}

void Layers::Build(const DeadIronDirector::Features& F, const std::string& PackDir)
{
	All.clear();
	Mks.clear();
	auto Add = [this](EStyle S, double W, std::vector<Point>&& Pts) {
		if (Pts.size() < 2) return;
		LayerLine L;
		L.Style = S;
		L.Width = W;
		L.Pts = std::move(Pts);
		Boxed(L);
		All.push_back(std::move(L));
	};
	for (const DeadIronDirector::Line& W : F.Ways) Add(WayStyle(W.Kind), W.Width, std::vector<Point>(W.Pts));
	for (const DeadIronDirector::Line& S : F.Streams) Add(S.Kind == "river" ? EStyle::River : EStyle::Stream, S.Width, std::vector<Point>(S.Pts));
	// The trails, cut where they turn rocky (Docs/Trails.md: from 0.5 the ground is a rocky path).
	for (const DeadIronDirector::Line& T : F.Trails)
	{
		std::vector<Point> Run;
		bool bRun = false;
		for (size_t I = 0; I < T.Pts.size(); ++I)
		{
			const bool bR = I < T.Rocky.size() && T.Rocky[I] >= 0.5f;
			if (I > 0 && bR != bRun)
			{
				Run.push_back(T.Pts[I]);
				Add(TrailStyle(T.Kind, bRun), T.Width, std::move(Run));
				Run.clear();
			}
			bRun = bR;
			Run.push_back(T.Pts[I]);
		}
		Add(TrailStyle(T.Kind, bRun), T.Width, std::move(Run));
	}
	// The walls and fences, and their gates and stiles.
	DeadIronSim::Json Bj;
	if (!PackDir.empty() && DeadIronSim::Json::ParseFile(PackDir + "Barriers/barriers.json", Bj, nullptr))
	{
		if (const DeadIronSim::Json* Ls = Bj.Get("lines"))
			for (const DeadIronSim::Json& L : Ls->A)
			{
				const std::string K = L.Str("kind");
				std::vector<Point> Pts;
				if (const DeadIronSim::Json* P = L.Get("pts"))
					for (const DeadIronSim::Json& Q : P->A)
						if (Q.Size() >= 2) Pts.push_back({Q.At(0), Q.At(1)});
				Add(K == "dyke" ? EStyle::Wall : EStyle::Fence, 0, std::move(Pts));
			}
		std::vector<int> Kind;   // per model: 1 a gate, 2 a stile
		if (const DeadIronSim::Json* Ms = Bj.Get("models"))
			for (const DeadIronSim::Json& M : Ms->A)
			{
				const std::string K = M.Str("kind");
				Kind.push_back(K == "gate" || K == "bridlegate" ? 1 : K == "stile" || K == "kissing" ? 2 : 0);
			}
		if (const DeadIronSim::Json* Is = Bj.Get("items"))
			for (const DeadIronSim::Json& It : Is->A)
			{
				const int M = int(It.At(0, -1));
				if (M < 0 || M >= int(Kind.size()) || Kind[size_t(M)] == 0) continue;
				LayerMark K;
				K.Kind = Kind[size_t(M)] == 1 ? LayerMark::EKind::Gate : LayerMark::EKind::Stile;
				K.X = It.At(1);
				K.Z = It.At(3);
				Mks.push_back(K);
			}
	}
	// Footbridges and the built jumps (Docs/Trails.md). Yaw: radians from north (-z), clockwise.
	DeadIronSim::Json Tj;
	if (!PackDir.empty() && DeadIronSim::Json::ParseFile(PackDir + "Trails/trails.json", Tj, nullptr))
	{
		if (const DeadIronSim::Json* Cs = Tj.Get("crossings"))
			for (const DeadIronSim::Json& C : Cs->A)
			{
				if (C.Str("kind") != "footbridge") continue;
				LayerMark K;
				K.Kind = LayerMark::EKind::Footbridge;
				K.X = C.Num("x");
				K.Z = C.Num("z");
				K.DX = std::sin(C.Num("yaw"));
				K.DZ = -std::cos(C.Num("yaw"));
				K.Span = C.Num("gap", 6);
				Mks.push_back(K);
			}
		if (const DeadIronSim::Json* Js = Tj.Get("jumps"))
			for (const DeadIronSim::Json& J : Js->A)
			{
				if (!J.Bool("built")) continue;
				LayerMark K;
				K.Kind = LayerMark::EKind::Jump;
				K.X = J.Num("x");
				K.Z = J.Num("z");
				K.DX = std::sin(J.Num("yaw"));
				K.DZ = -std::cos(J.Num("yaw"));
				Mks.push_back(K);
			}
	}
	// The ways' bridges and fords, along the way they carry.
	for (const DeadIronDirector::Landmark& B : F.Bridges)
	{
		LayerMark K;
		K.Kind = LayerMark::EKind::Bridge;
		K.X = B.X;
		K.Z = B.Z;
		K.Span = 8;
		if (NearestDir(F.Ways, B.X, B.Z, K.DX, K.DZ, K.On)) Mks.push_back(K);
	}
	for (const DeadIronDirector::Landmark& B : F.Fords)
	{
		LayerMark K;
		K.Kind = LayerMark::EKind::Ford;
		K.X = B.X;
		K.Z = B.Z;
		if (NearestDir(F.Ways, B.X, B.Z, K.DX, K.DZ, K.On)) Mks.push_back(K);
	}
	std::stable_sort(All.begin(), All.end(), [](const LayerLine& A, const LayerLine& B) { return int(A.Style) < int(B.Style); });
}

size_t Layers::Count(EStyle S) const
{
	return size_t(std::count_if(All.begin(), All.end(), [S](const LayerLine& L) { return L.Style == S; }));
}

size_t Layers::CountMarks(LayerMark::EKind K) const
{
	return size_t(std::count_if(Mks.begin(), Mks.end(), [K](const LayerMark& M) { return M.Kind == K; }));
}

void Layers::Draw(const View& V, std::vector<Stroke>& Out) const
{
	Out.clear();
	const double S = V.PxPerM();
	const double Margin = 30.0 * std::max(V.Mx, V.Mz);
	const double Vx0 = V.X0 - Margin, Vz0 = V.Z0 - Margin, Vx1 = V.X0 + V.W * V.Mx + Margin, Vz1 = V.Z0 + V.H * V.Mz + Margin;
	auto InView = [&](const LayerLine& L) { return L.X1 >= Vx0 && L.X0 <= Vx1 && L.Z1 >= Vz0 && L.Z0 <= Vz1; };
	std::vector<float> P;
	// Plain lines first (the sheep trails at the bottom, the mapped paths over the burns), then every cased way's
	// edge, then every cased way's middle, so junctions join.
	for (const LayerLine& L : All)
	{
		const Def& D = Style(L.Style);
		if (D.bCased) continue;
		const double F = Fade(D, S);
		if (F <= 0 || !InView(L)) continue;
		ToPx(V, L.Pts, P);
		const bool bSheep = L.Style == EStyle::Sheep || L.Style == EStyle::SheepRocky;
		if (bSheep && S < 0.3)
		{
			// Too far out for dots: a hair, faint, so the web shows without hiding the ground.
			EmitLine(Out, P, D.R, D.G, D.B, (L.Style == EStyle::SheepRocky ? 0.55 : 0.4) * F, 0.8, 0, 0);
			continue;
		}
		const double W = (L.Style == EStyle::Stream || L.Style == EStyle::River) ? WidthPx(D, std::max(L.Width, 1.0), S) : WidthPx(D, 0, S);
		EmitLine(Out, P, D.R, D.G, D.B, D.A * F, W, D.Dash, D.Gap);
	}
	for (int Pass = 0; Pass < 2; ++Pass)
		for (const LayerLine& L : All)
		{
			const Def& D = Style(L.Style);
			if (!D.bCased || !InView(L)) continue;
			ToPx(V, L.Pts, P);
			const double W = WidthPx(D, 0, S);
			// A track too thin to show its middle is one ink line.
			const bool bInkOnly = L.Style == EStyle::Track && W < 3.0;
			const double Edge = std::clamp(W * 0.18, 0.8, 1.6);
			if (Pass == 0) EmitLine(Out, P, CaseR, CaseG, CaseB, 1.0, bInkOnly ? W : W + 2 * Edge, 0, 0);
			else if (!bInkOnly) EmitLine(Out, P, D.R, D.G, D.B, D.A, W, 0, 0);
		}
	// The marks.
	for (const LayerMark& M : Mks)
	{
		const float X = float((M.X - V.X0) / V.Mx), Y = float((M.Z - V.Z0) / V.Mz);
		if (X < -40 || Y < -40 || X > V.W + 40 || Y > V.H + 40) continue;
		// The direction in the view's pixels.
		const double Ux = M.DX / V.Mx, Uy = M.DZ / V.Mz, Ul = std::max(1e-9, std::hypot(Ux, Uy));
		const float Dx = float(Ux / Ul), Dy = float(Uy / Ul), Nx = -Dy, Ny = Dx;
		switch (M.Kind)
		{
		case LayerMark::EKind::Jump:
		{
			const double F = std::clamp((S - 0.1) / 0.1, 0.0, 1.0);
			if (F <= 0) break;
			const float Sz = float(std::clamp(4.0 * S + 7.0, 7.0, 13.0));
			const float Tx = X + Dx * Sz * 0.5f, Ty = Y + Dy * Sz * 0.5f;
			std::vector<float> Head = {Tx - Dx * Sz + Nx * Sz * 0.6f, Ty - Dy * Sz + Ny * Sz * 0.6f, Tx, Ty, Tx - Dx * Sz - Nx * Sz * 0.6f, Ty - Dy * Sz - Ny * Sz * 0.6f};
			EmitLine(Out, Head, 255, 250, 236, 0.8 * F, 4.6, 0, 0);
			EmitLine(Out, Head, 200, 30, 22, F, 2.4, 0, 0);
			break;
		}
		case LayerMark::EKind::Bridge:
		case LayerMark::EKind::Footbridge:
		{
			const bool bFoot = M.Kind == LayerMark::EKind::Footbridge;
			const double F = std::clamp((S - (bFoot ? 0.3 : 0.12)) / 0.15, 0.0, 1.0);
			if (F <= 0) break;
			const float L = float(std::max(5.0, M.Span * S * 0.5 + 2.0));
			const double Ww = WidthPx(Style(M.On), 0, S);
			const float O = bFoot ? 3.0f : float(Ww * 0.5 + std::clamp(Ww * 0.18, 0.8, 1.6) + 1.8);
			for (const float Side : {1.f, -1.f})
			{
				const float Ox = Nx * O * Side, Oy = Ny * O * Side, Fx = Nx * 2.5f * Side, Fy = Ny * 2.5f * Side;
				std::vector<float> Br = {X - Dx * L + Ox + Fx, Y - Dy * L + Oy + Fy, X - Dx * (L - 2.5f) + Ox, Y - Dy * (L - 2.5f) + Oy,
				                         X + Dx * (L - 2.5f) + Ox, Y + Dy * (L - 2.5f) + Oy, X + Dx * L + Ox + Fx, Y + Dy * L + Oy + Fy};
				EmitLine(Out, Br, 30, 26, 22, F, 1.6, 0, 0);
			}
			break;
		}
		case LayerMark::EKind::Ford:
		{
			const double F = std::clamp((S - 0.2) / 0.15, 0.0, 1.0);
			if (F <= 0) break;
			const float O = float(WidthPx(Style(M.On), 0, S) * 0.5 + 3.0);
			for (const float Along : {-2.2f, 2.2f})
				EmitLine(Out, {X + Dx * Along - Nx * O, Y + Dy * Along - Ny * O, X + Dx * Along + Nx * O, Y + Dy * Along + Ny * O}, 52, 112, 176, F, 2.0, 0, 0);
			break;
		}
		case LayerMark::EKind::Gate:
		case LayerMark::EKind::Stile:
		{
			const double F = std::clamp((S - 0.6) / 0.3, 0.0, 1.0);
			if (F <= 0) break;
			if (M.Kind == LayerMark::EKind::Gate)
			{
				Dot(Out, X, Y, 6.0, 44, 42, 40, F);
				Dot(Out, X, Y, 3.4, 255, 252, 240, F);
			}
			else Dot(Out, X, Y, 4.5, 44, 42, 40, F);
			break;
		}
		}
	}
}

void Key(int Columns, float ColW, float RowH, float Sample, float Label, std::vector<Stroke>& Out, std::vector<KeyLabel>& Labels, float& W, float& H)
{
	Out.clear();
	Labels.clear();
	// What each row shows: a layer line (with a mark on it), or a swatch of the sheet's own colour.
	struct Row
	{
		const char* Text;
		int Style;   // EStyle, or -1 for a swatch, -2 for a contour
		int Mark;    // LayerMark::EKind, or -1
		uint8_t R, G, B;
	};
	const Row Rows[] = {
		{"B road", int(EStyle::Road), -1, 0, 0, 0},
		{"Minor road", int(EStyle::Minor), -1, 0, 0, 0},
		{"Service road", int(EStyle::Service), -1, 0, 0, 0},
		{"Track", int(EStyle::Track), -1, 0, 0, 0},
		{"Bridge", int(EStyle::Track), int(LayerMark::EKind::Bridge), 0, 0, 0},
		{"Ford", int(EStyle::Track), int(LayerMark::EKind::Ford), 0, 0, 0},
		{"Footpath", int(EStyle::Path), -1, 0, 0, 0},
		{"Rocky footpath", int(EStyle::PathRocky), -1, 0, 0, 0},
		{"Bridleway", int(EStyle::Bridleway), -1, 0, 0, 0},
		{"Cycle track", int(EStyle::Cycleway), -1, 0, 0, 0},
		{"Sheep trail", int(EStyle::Sheep), -1, 0, 0, 0},
		{"Rocky sheep trail", int(EStyle::SheepRocky), -1, 0, 0, 0},
		{"Bike jump (built)", int(EStyle::Sheep), int(LayerMark::EKind::Jump), 0, 0, 0},
		{"Burn", int(EStyle::Stream), -1, 0, 0, 0},
		{"River", int(EStyle::River), -1, 0, 0, 0},
		{"Wall", int(EStyle::Wall), -1, 0, 0, 0},
		{"Fence", int(EStyle::Fence), -1, 0, 0, 0},
		{"Gate", int(EStyle::Wall), int(LayerMark::EKind::Gate), 0, 0, 0},
		{"Stile", int(EStyle::Wall), int(LayerMark::EKind::Stile), 0, 0, 0},
		{"Woods", -1, -1, 152, 178, 110},
		{"Wet ground", -1, -1, 168, 196, 200},
		{"Sea and lochs", -1, -1, 176, 204, 214},
		{"Contour (10 m)", -2, -1, 140, 96, 60},
	};
	const int N = int(sizeof(Rows) / sizeof(Rows[0]));
	const int PerCol = (N + std::max(1, Columns) - 1) / std::max(1, Columns);
	// Drawn as the map draws them close in (a pixel a metre: walls, fences and gates showing).
	View V;
	V.Mx = V.Mz = 1.0;
	V.W = std::max(1, Columns) * ColW;
	V.H = PerCol * RowH;
	std::vector<Stroke> One;
	for (int I = 0; I < N; ++I)
	{
		const Row& R = Rows[I];
		const float X = float(I / PerCol) * ColW, Y = (float(I % PerCol) + 0.5f) * RowH;
		Labels.push_back({R.Text, X + Label, Y});
		if (R.Style < 0)
		{
			if (R.Style == -2) Emit(Out, {X + 2, Y, X + Sample - 2, Y}, R.R, R.G, R.B, 0.75, 1.4);
			else Emit(Out, {X + 2, Y, X + Sample - 2, Y}, R.R, R.G, R.B, 1.0, RowH * 0.6);
			continue;
		}
		Layers L;
		LayerLine Ln;
		Ln.Style = EStyle(R.Style);
		Ln.Width = Ln.Style == EStyle::River ? 8 : Ln.Style == EStyle::Stream ? 2.5 : 0;
		Ln.Pts = {{(X + 2) * V.Mx, Y * V.Mz}, {(X + Sample - 2) * V.Mx, Y * V.Mz}};
		Boxed(Ln);
		L.All.push_back(Ln);
		if (R.Mark >= 0)
		{
			LayerMark M;
			M.Kind = LayerMark::EKind(R.Mark);
			M.X = (X + Sample * 0.5) * V.Mx;
			M.Z = Y * V.Mz;
			M.DX = 1;
			M.DZ = 0;
			M.Span = 12;
			L.Mks.push_back(M);
		}
		if (R.Mark >= 0) L.Mks.back().On = Ln.Style;
		L.Draw(V, One);
		// No thicker than the row allows (a road's sample at this zoom would run into the next).
		float Thickest = 0;
		for (const Stroke& St : One) Thickest = std::max(Thickest, St.Thick);
		const float Fit = Thickest > RowH * 0.6f ? RowH * 0.6f / Thickest : 1.f;
		for (Stroke& St : One) St.Thick *= Fit;
		Out.insert(Out.end(), One.begin(), One.end());
	}
	W = V.W;
	H = V.H;
}

View SheetView(const Sheet& S)
{
	View V;
	V.X0 = S.X0;
	V.Z0 = S.Z0;
	V.Mx = V.Mz = S.Size / std::max(1, S.Pixels);
	V.W = V.H = S.Pixels;
	return V;
}

void Ink(const std::vector<Stroke>& Strokes, Sheet& Out)
{
	const int N = Out.Pixels;
	if (N <= 0) return;
	std::vector<float> Cov(size_t(N) * size_t(N), 0.f);
	std::vector<uint32_t> Touched;
	for (const Stroke& St : Strokes)
	{
		const double Hw = St.Thick * 0.5;
		for (size_t I = 2; I + 1 < St.P.size(); I += 2)
		{
			const double X0 = St.P[I - 2], Y0 = St.P[I - 1], X1 = St.P[I], Y1 = St.P[I + 1];
			const double Ex = X1 - X0, Ey = Y1 - Y0, Len2 = Ex * Ex + Ey * Ey;
			const int Ia = std::max(0, int(std::floor(std::min(X0, X1) - Hw - 1))), Ib = std::min(N - 1, int(std::ceil(std::max(X0, X1) + Hw + 1)));
			const int Ja = std::max(0, int(std::floor(std::min(Y0, Y1) - Hw - 1))), Jb = std::min(N - 1, int(std::ceil(std::max(Y0, Y1) + Hw + 1)));
			for (int J = Ja; J <= Jb; ++J)
				for (int K = Ia; K <= Ib; ++K)
				{
					const double Px = K + 0.5, Py = J + 0.5;
					const double T = Len2 > 1e-12 ? std::clamp(((Px - X0) * Ex + (Py - Y0) * Ey) / Len2, 0.0, 1.0) : 0.0;
					const double D = std::hypot(X0 + Ex * T - Px, Y0 + Ey * T - Py);
					// Thinner than a pixel: fainter, not thinner.
					const double C = Hw >= 0.5 ? std::clamp(Hw + 0.5 - D, 0.0, 1.0) : std::clamp(1.0 - D, 0.0, 1.0) * Hw * 2.0;
					if (C <= 0) continue;
					float& Cv = Cov[size_t(J) * size_t(N) + size_t(K)];
					if (Cv == 0.f) Touched.push_back(uint32_t(J) * uint32_t(N) + uint32_t(K));
					Cv = std::max(Cv, float(C));
				}
		}
		for (const uint32_t Pi : Touched)
		{
			const double A = Cov[Pi] * St.A;
			uint8_t* Px = &Out.Rgba[size_t(Pi) * 4];
			Px[0] = uint8_t(std::lround(Px[0] + (St.R - Px[0]) * A));
			Px[1] = uint8_t(std::lround(Px[1] + (St.G - Px[1]) * A));
			Px[2] = uint8_t(std::lround(Px[2] + (St.B - Px[2]) * A));
			Cov[Pi] = 0.f;
		}
		Touched.clear();
	}
}
} // namespace DeadIronChart
