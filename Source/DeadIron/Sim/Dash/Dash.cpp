#include "Dash/Dash.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "Vehicle/SimJson.h"

namespace DeadIronDash
{
using DeadIronSim::Clamp;
using DeadIronSim::Json;

// ---- tuning ----

const DialTuning& DashTuning::For(const std::string& Kind) const
{
	const auto It = Kinds.find(Kind);
	return It == Kinds.end() ? Default : It->second;
}

namespace DashDetail
{
void ReadDial(const Json& J, DialTuning& T)
{
	T.RevMax = J.Num("revMax", T.RevMax);
	if (const Json* G = J.Get("revGreen"))
	{
		T.RevGreenLo = G->At(0, T.RevGreenLo);
		T.RevGreenHi = G->At(1, T.RevGreenHi);
	}
	T.RevAmber = J.Num("revAmber", T.RevAmber);
	T.RevRed = J.Num("revRed", T.RevRed);
	T.TempWarn = J.Num("tempWarn", T.TempWarn);
	T.OilWarn = J.Num("oilWarn", T.OilWarn);
	T.BoilAt = J.Num("boilAt", T.BoilAt);
	T.LampLift = J.Num("lampLift", T.LampLift);
	T.LampRadius = J.Num("lampRadius", T.LampRadius);
	T.SpeedMax = std::max(10.0, J.Num("speedMax", T.SpeedMax));
	if (const Json* S = J.Get("speedo"))
	{
		T.SpeedoX = S->Num("x", T.SpeedoX);
		T.SpeedoUp = S->Num("up", T.SpeedoUp);
	}
}
} // namespace DashDetail
using namespace DashDetail;

bool DashTuning::Read(const Json& J)
{
	if (!J.IsObject()) return false;
	if (const Json* D = J.Get("dials")) ReadDial(*D, Default);
	if (const Json* K = J.Get("kinds"))
		for (const auto& [Name, Entry] : K->O)
		{
			DialTuning T = Default;
			ReadDial(Entry, T);
			Kinds[Name] = T;
		}
	FaceOut = J.Num("faceOut", FaceOut);
	NeedleOut = J.Num("needleOut", NeedleOut);
	Ease = J.Num("ease", Ease);
	PanelLit = J.Num("panelLit", PanelLit);
	return true;
}

bool ReadDashFile(const std::string& Path, DashTuning& Out, std::string* Error)
{
	Json J;
	if (!Json::ParseFile(Path, J, Error)) return false;
	return Out.Read(J);
}

// ---- scales ----

static constexpr uint32_t BandGreen = 0x3f9a4a, BandAmber = 0xd9a02b, BandRed = 0xc8321f, BandBlue = 0x4a7fb0;

std::vector<DialScale> GaugeScales()
{
	std::vector<DialScale> Out(4);
	DialScale& L = Out[0];
	L.Id = Tilt;
	L.Name = "TILT";
	L.Unit = "DEG";
	L.Figures = {{0.0, "40"}, {0.25, "20"}, {0.5, "0"}, {0.75, "20"}, {1.0, "40"}};
	L.Marks = 8;
	// (Most trucks go over somewhere past 30 degrees across a slope.)
	L.Bands = {{0.0, 5.0 / 80.0, BandRed}, {5.0 / 80.0, 15.0 / 80.0, BandAmber}, {25.0 / 80.0, 55.0 / 80.0, BandGreen}, {65.0 / 80.0, 75.0 / 80.0, BandAmber}, {75.0 / 80.0, 1.0, BandRed}};
	DialScale& O = Out[1];
	O.Id = OilTemp;
	O.Name = "OIL TEMP";
	O.Unit = "DEG C";
	O.Figures = {{0.0, "40"}, {1.0 / 3.0, "80"}, {2.0 / 3.0, "120"}, {1.0, "160"}};
	O.Marks = 12;
	O.Bands = {{0.0, 30.0 / 120.0, BandBlue}, {40.0 / 120.0, 85.0 / 120.0, BandGreen}, {85.0 / 120.0, 100.0 / 120.0, BandAmber}, {100.0 / 120.0, 1.0, BandRed}};
	DialScale& W = Out[2];
	W.Id = Wade;
	W.Name = "WADE";
	W.Unit = "METRES";
	W.Figures = {{0.0, "0"}, {0.25, ".5"}, {0.5, "1"}, {0.75, "1.5"}, {1.0, "2"}};
	W.Marks = 8;
	W.Bands = {{0.0, 0.25, BandBlue}, {0.4, 0.6, BandAmber}, {0.6, 1.0, BandRed}};
	// (V3 M7b) Her brake air: red under the low-air warning (60), green from where the brakes have their
	// full help (80) to the governor's cut-out (120).
	DialScale& A = Out[3];
	A.Id = Air;
	A.Name = "AIR";
	A.Unit = "LB/SQ IN";
	A.Figures = {{0.0, "0"}, {1.0 / 3.0, "50"}, {2.0 / 3.0, "100"}, {1.0, "150"}};
	A.Marks = 15;
	A.Bands = {{0.0, 60.0 / 150.0, BandRed}, {80.0 / 150.0, 120.0 / 150.0, BandGreen}};
	return Out;
}

std::vector<DialScale> Scales(const DialTuning& T)
{
	std::vector<DialScale> Out(DialCount);
	const auto Temp = [](double C) { return (C - 40.0) / 80.0; };
	const auto Volt = [](double V) { return (V - 16.0) / 16.0; };
	const auto Rev = [&T](double R) { return R / T.RevMax; };

	DialScale& O = Out[Oil];
	O.Id = Oil;
	O.Name = "OIL";
	O.Unit = "LB/SQ IN";
	O.Figures = {{0.0, "0"}, {1.0 / 3.0, "30"}, {2.0 / 3.0, "60"}, {1.0, "90"}};
	O.Marks = 9;
	O.Bands = {{0.0, T.OilWarn / 6.0, BandRed}, {2.2 / 6.0, 5.0 / 6.0, BandGreen}};

	DialScale& W = Out[Water];
	W.Id = Water;
	W.Name = "WATER";
	W.Figures = {{0.0, "C"}, {0.5, "N"}, {1.0, "H"}};
	W.Marks = 8;
	W.Bands = {{0.0, Temp(60), BandBlue}, {Temp(70), Temp(T.TempWarn), BandGreen}, {Temp(T.TempWarn), Temp(T.BoilAt), BandAmber}, {Temp(T.BoilAt), 1.0, BandRed}};

	DialScale& V = Out[Volts];
	V.Id = Volts;
	V.Name = "VOLTS";
	V.Figures = {{0.0, "16"}, {0.5, "24"}, {1.0, "32"}};
	V.Marks = 8;
	V.Bands = {{0.0, Volt(22), BandRed}, {Volt(24), Volt(29.5), BandGreen}};

	DialScale& F = Out[Fuel];
	F.Id = Fuel;
	F.Name = "FUEL";
	F.Figures = {{0.0, "E"}, {0.5, "1/2"}, {1.0, "F"}};
	F.Marks = 4;
	F.Bands = {{0.0, 0.12, BandRed}};

	DialScale& R = Out[Revs];
	R.Id = Revs;
	R.Name = "REVS";
	R.Unit = "X100";
	// A figure every 500 rpm up to her top (in hundreds), a mark every 100.
	const int Top = int(std::floor(T.RevMax / 100.0 + 1e-9));
	for (int N = 0; N <= Top; N += 5) R.Figures.push_back({Rev(N * 100.0), std::to_string(N)});
	R.Marks = std::max(1, Top);
	R.Bands = {{Rev(T.RevGreenLo), Rev(T.RevGreenHi), BandGreen}, {Rev(T.RevAmber), Rev(T.RevRed), BandAmber}, {Rev(T.RevRed), 1.0, BandRed}};

	// The speedometer: a figure every 10 mph, a mark every 5, no bands (a 1970s truck's plain one).
	DialScale& Sp = Out[Speed];
	Sp.Id = Speed;
	Sp.Name = "SPEED";
	Sp.Unit = "MPH";
	const int Tens = std::max(1, int(std::floor(T.SpeedMax / 10.0 + 1e-9)));
	for (int N = 0; N <= Tens; N++) Sp.Figures.push_back({N * 10.0 / T.SpeedMax, std::to_string(N * 10)});
	Sp.Marks = std::max(1, int(std::lround(T.SpeedMax / 5.0)));
	return Out;
}

double Share(EDial D, double Reading, const DialTuning& T)
{
	double S = 0.0;
	switch (D)
	{
	case Oil: S = Reading / 6.0; break;
	case Water: S = (Reading - 40.0) / 80.0; break;
	case Volts: S = (Reading - 16.0) / 16.0; break;
	case Fuel: S = Reading; break;
	case Revs: S = std::fabs(Reading) / std::max(1.0, T.RevMax); break;
	case Speed: S = std::fabs(Reading) / std::max(1.0, T.SpeedMax); break;
	case Tilt: S = (Reading + 40.0) / 80.0; break;
	case OilTemp: S = (Reading - 40.0) / 120.0; break;
	case Wade: S = Reading / 2.0; break;
	case Air: S = Reading / 150.0; break;
	default: break;
	}
	return std::isfinite(S) ? Clamp(S, 0.0, 1.0) : 0.0;
}

double Ease(double Now, double Want, double Dt, double Rate)
{
	return Now + (Clamp(Want, 0.0, 1.0) - Now) * std::min(1.0, std::max(0.0, Dt) * Rate);
}

double SpeedoMph(const std::vector<double>& Spin, const std::vector<bool>& Front, double Radius)
{
	bool bBack = false;
	for (size_t i = 0; i < Spin.size(); i++) bBack |= !(i < Front.size() && Front[i]);
	double Sum = 0.0;
	int N = 0;
	for (size_t i = 0; i < Spin.size(); i++)
	{
		if (bBack && i < Front.size() && Front[i]) continue;
		if (!std::isfinite(Spin[i])) continue;
		Sum += Spin[i];
		N++;
	}
	// (The axle's two wheels average to its crown wheel's turning: one spinning and one still reads half.)
	const double Mph = N > 0 ? std::fabs(Sum / N) * std::max(0.0, Radius) * MphPerMs : 0.0;
	return std::isfinite(Mph) ? Mph : 0.0;
}

// ---- painting ----

namespace DashDetail
{
// A 5 x 7 face of letters, figures and marks for the dials' words (bold enough at 3 px a dot).
struct Glyph
{
	char C;
	const char* Rows[7];
};
const Glyph Glyphs[] = {
	{'0', {".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###."}},
	{'1', {"..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."}},
	{'2', {".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####"}},
	{'3', {"####.", "....#", "....#", ".###.", "....#", "....#", "####."}},
	{'4', {"...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#."}},
	{'5', {"#####", "#....", "####.", "....#", "....#", "#...#", ".###."}},
	{'6', {"..##.", ".#...", "#....", "####.", "#...#", "#...#", ".###."}},
	{'7', {"#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..."}},
	{'8', {".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###."}},
	{'9', {".###.", "#...#", "#...#", ".####", "....#", "...#.", ".##.."}},
	{'A', {".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"}},
	{'B', {"####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."}},
	{'C', {".###.", "#...#", "#....", "#....", "#....", "#...#", ".###."}},
	{'E', {"#####", "#....", "#....", "####.", "#....", "#....", "#####"}},
	{'F', {"#####", "#....", "#....", "####.", "#....", "#....", "#...."}},
	{'H', {"#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"}},
	{'I', {".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."}},
	{'L', {"#....", "#....", "#....", "#....", "#....", "#....", "#####"}},
	{'N', {"#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#", "#...#"}},
	{'O', {".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."}},
	{'Q', {".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#"}},
	{'R', {"####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"}},
	{'S', {".####", "#....", "#....", ".###.", "....#", "....#", "####."}},
	{'T', {"#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."}},
	{'U', {"#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."}},
	{'V', {"#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.."}},
	{'W', {"#...#", "#...#", "#...#", "#.#.#", "#.#.#", "##.##", "#...#"}},
	{'X', {"#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"}},
	{'/', {"....#", "....#", "...#.", "..#..", ".#...", "#....", "#...."}},
	{' ', {".....", ".....", ".....", ".....", ".....", ".....", "....."}},
};

const Glyph* GlyphOf(char C)
{
	for (const Glyph& G : Glyphs)
		if (G.C == C) return &G;
	return nullptr;
}

struct Canvas
{
	Atlas& A;
	int X0 = 0, Y0 = 0;   // the tile's top left
	int Tile = 256;
	// Blends a colour over a pixel of the tile at (x, y) from its middle, by Cover (0..1).
	void Blend(int X, int Y, uint32_t Rgb, double Cover)
	{
		if (Cover <= 0.0) return;
		const int Px = X0 + Tile / 2 + X, Py = Y0 + Tile / 2 + Y;
		if (Px < X0 || Py < Y0 || Px >= X0 + Tile || Py >= Y0 + Tile) return;
		uint8_t* P = &A.Rgba[(size_t(Py) * size_t(A.Width()) + size_t(Px)) * 4];
		if (P[3] == 0) return;   // (only on the face)
		const double C = std::min(1.0, Cover);
		const uint8_t Ch[3] = {uint8_t((Rgb >> 16) & 255), uint8_t((Rgb >> 8) & 255), uint8_t(Rgb & 255)};
		for (int i = 0; i < 3; i++) P[i] = uint8_t(std::lround(P[i] + (Ch[i] - P[i]) * C));
	}
	// Every pixel whose middle is within the box (from the tile's middle), with its coverage from Fn(x, y).
	template <typename F>
	void Each(double Xa, double Ya, double Xb, double Yb, uint32_t Rgb, F Fn)
	{
		for (int Y = int(std::floor(Ya)) - 1; Y <= int(std::ceil(Yb)) + 1; Y++)
			for (int X = int(std::floor(Xa)) - 1; X <= int(std::ceil(Xb)) + 1; X++) Blend(X, Y, Rgb, Fn(X + 0.5, Y + 0.5));
	}
	// A disc's or ring's coverage, anti-aliased over a pixel.
	void Ring(double R0, double R1, uint32_t Rgb, double A0 = -10, double A1 = 10)
	{
		Each(-R1, -R1, R1, R1, Rgb, [&](double X, double Y) {
			const double D = std::sqrt(X * X + Y * Y);
			double C = std::min(Clamp(D - R0 + 0.5, 0.0, 1.0), Clamp(R1 - D + 0.5, 0.0, 1.0));
			if (C > 0.0 && A0 > -10)
			{
				// (The arc's angle as the needle's: anticlockwise from straight up, seen on the face.)
				const double Ang = std::atan2(-X, -Y);
				if (Ang > A0 || Ang < A1) C = 0.0;
			}
			return C;
		});
	}
	// A stroke from A to B, W wide.
	void Line(double Ax, double Ay, double Bx, double By, double W, uint32_t Rgb)
	{
		const double Dx = Bx - Ax, Dy = By - Ay, L2 = Dx * Dx + Dy * Dy;
		Each(std::min(Ax, Bx) - W, std::min(Ay, By) - W, std::max(Ax, Bx) + W, std::max(Ay, By) + W, Rgb, [&](double X, double Y) {
			const double T = L2 > 0 ? Clamp(((X - Ax) * Dx + (Y - Ay) * Dy) / L2, 0.0, 1.0) : 0.0;
			const double Px = Ax + Dx * T - X, Py = Ay + Dy * T - Y;
			return Clamp(W * 0.5 - std::sqrt(Px * Px + Py * Py) + 0.5, 0.0, 1.0);
		});
	}
	// Text centred on (Cx, Cy), each dot of the 5 x 7 face S pixels square (and a dot's width bolder).
	void Text(const std::string& S, double Cx, double Cy, int Dot, uint32_t Rgb)
	{
		const int Adv = 6 * Dot;
		const double W = double(S.size()) * Adv - Dot, H = 7.0 * Dot;
		const double X0t = Cx - W * 0.5, Y0t = Cy - H * 0.5;
		for (size_t i = 0; i < S.size(); i++)
		{
			const Glyph* G = GlyphOf(S[i]);
			if (!G) continue;
			for (int R = 0; R < 7; R++)
				for (int C = 0; C < 5; C++)
					if (G->Rows[R][C] == '#')
					{
						const double Gx = X0t + double(i) * Adv + C * Dot, Gy = Y0t + R * Dot;
						for (int Y = int(std::floor(Gy)); Y < int(std::ceil(Gy + Dot)); Y++)
							for (int X = int(std::floor(Gx)); X < int(std::ceil(Gx + Dot)); X++) Blend(X, Y, Rgb, 1.0);
					}
		}
	}
};

// A point at a share of the scale, R from the middle (y down the picture).
void At(double F, double R, double& X, double& Y)
{
	const double A = NeedleAngle(F);
	X = -std::sin(A) * R;
	Y = -std::cos(A) * R;
}
} // namespace DashDetail

void Atlas::TileUv(int Index, double& U0, double& V0, double& U1, double& V1) const
{
	U0 = double(Index % 3) / 3.0;
	U1 = U0 + 1.0 / 3.0;
	V0 = double(Index / 3) / 4.0;
	V1 = V0 + 1.0 / 4.0;
}

uint32_t Atlas::Pixel(int X, int Y) const
{
	if (X < 0 || Y < 0 || X >= Width() || Y >= Height() || Rgba.empty()) return 0;
	const uint8_t* P = &Rgba[(size_t(Y) * size_t(Width()) + size_t(X)) * 4];
	return (uint32_t(P[0]) << 24) | (uint32_t(P[1]) << 16) | (uint32_t(P[2]) << 8) | uint32_t(P[3]);
}

void Paint(const DialTuning& T, Atlas& Out, int Tile)
{
	Out.Tile = Tile;
	Out.Rgba.assign(size_t(Out.Width()) * size_t(Out.Height()) * 4, 0);
	const double K = Tile / 256.0;   // (Dead Iron's sizes are for 256 px faces)
	const double R = Tile / 2.0 - 6.0 * K;
	const auto Open = [&](int Index, uint32_t Rgb, double Radius) {
		// The face's round: opaque inside, clear outside (the material's mask), its colour laid in.
		const int X0 = (Index % 3) * Tile, Y0 = (Index / 3) * Tile;
		for (int Y = 0; Y < Tile; Y++)
			for (int X = 0; X < Tile; X++)
			{
				const double Dx = X + 0.5 - Tile / 2.0, Dy = Y + 0.5 - Tile / 2.0;
				if (Dx * Dx + Dy * Dy > Radius * Radius) continue;
				uint8_t* P = &Out.Rgba[(size_t(Y0 + Y) * size_t(Out.Width()) + size_t(X0 + X)) * 4];
				P[0] = uint8_t((Rgb >> 16) & 255);
				P[1] = uint8_t((Rgb >> 8) & 255);
				P[2] = uint8_t(Rgb & 255);
				P[3] = 255;
			}
		return Canvas{Out, X0, Y0, Tile};
	};
	std::vector<DialScale> All = Scales(T);
	for (const DialScale& G : GaugeScales()) All.push_back(G);
	for (const DialScale& D : All)
	{
		Canvas C = Open(TileOf(D.Id), 0x121311, R);
		// A thin cream ring inside the rim.
		C.Ring(R - 4.0 * K, R - 2.0 * K, 0xd9d2b8);
		// The bands, just inside the marks.
		for (const Band& B : D.Bands)
		{
			const double F0 = Clamp(B.From, 0.0, 1.0), F1 = Clamp(B.To, 0.0, 1.0);
			if (F1 <= F0) continue;
			C.Ring(R - 41.5 * K, R - 26.5 * K, B.Rgb, NeedleAngle(F0), NeedleAngle(F1));
		}
		// The marks, the big ones at the figures.
		for (int M = 0; M <= D.Marks; M++)
		{
			const double F = double(M) / double(D.Marks);
			bool bBig = false;
			for (const auto& Fig : D.Figures) bBig |= std::fabs(Fig.first - F) < 1e-3;
			double X0 = 0, Y0 = 0, X1 = 0, Y1 = 0;
			At(F, R - 8.0 * K, X0, Y0);
			At(F, R - (bBig ? 26.0 : 18.0) * K, X1, Y1);
			C.Line(X0, Y0, X1, Y1, (bBig ? 5.0 : 2.5) * K, 0xefe8cf);
		}
		// The figures; the name below the middle, what it counts in under that.
		const int Dot = std::max(1, int(std::lround(((D.Id == Revs || D.Id == Speed) && D.Figures.size() > 7 ? 2.0 : 3.0) * K)));
		for (const auto& Fig : D.Figures)
		{
			double X = 0, Y = 0;
			At(Fig.first, R - 62.0 * K, X, Y);
			C.Text(Fig.second, X, Y, Dot, 0xefe8cf);
		}
		C.Text(D.Name, 0.0, 60.0 * K, std::max(1, int(std::lround(3.0 * K))), 0xd8b25a);
		if (!D.Unit.empty()) C.Text(D.Unit, 0.0, 84.0 * K, std::max(1, int(std::lround(2.0 * K))), 0xb9b29a);
	}
	// The speedometer's bezel: satin black steel, the whole tile (so its smaller mips stay solid).
	{
		const int X0 = (BezelTile % 3) * Tile, Y0 = (BezelTile / 3) * Tile;
		for (int Y = 0; Y < Tile; Y++)
			for (int X = 0; X < Tile; X++)
			{
				uint8_t* P = &Out.Rgba[(size_t(Y0 + Y) * size_t(Out.Width()) + size_t(X0 + X)) * 4];
				P[0] = 0x1e;
				P[1] = 0x1e;
				P[2] = 0x1c;
				P[3] = 255;
			}
	}
	// The jewel: a bright dome with a dark rim (lit, it glows the lamp's colour).
	{
		Canvas C = Open(JewelTile, 0x0c0c0c, Tile / 2.0 - 8.0 * K);
		const double Rd = Tile / 2.0 - 24.0 * K;
		C.Each(-Rd, -Rd, Rd, Rd, 0xffffff, [&](double X, double Y) { return Clamp(Rd - std::sqrt(X * X + Y * Y) + 0.5, 0.0, 1.0); });
		// (Shaded from its top left: white there, grey at its far edge.)
		C.Each(-Rd, -Rd, Rd, Rd, 0x8c8c8c, [&](double X, double Y) {
			if (X * X + Y * Y > Rd * Rd) return 0.0;
			const double Dx = X + 22.0 * K, Dy = Y + 26.0 * K;
			return Clamp(std::sqrt(Dx * Dx + Dy * Dy) / (Rd * 1.6), 0.0, 1.0);
		});
	}
}

void HalfSize(const std::vector<uint8_t>& In, int W, int H, std::vector<uint8_t>& Out)
{
	const int Hw = std::max(1, W / 2), Hh = std::max(1, H / 2);
	Out.assign(size_t(Hw) * size_t(Hh) * 4, 0);
	if (In.size() < size_t(W) * size_t(H) * 4) return;
	for (int Y = 0; Y < Hh; Y++)
		for (int X = 0; X < Hw; X++)
			for (int C = 0; C < 4; C++)
			{
				int Sum = 0;
				for (int Dy = 0; Dy < 2; Dy++)
					for (int Dx = 0; Dx < 2; Dx++)
					{
						const int Sx = std::min(W - 1, X * 2 + Dx), Sy = std::min(H - 1, Y * 2 + Dy);
						Sum += In[(size_t(Sy) * size_t(W) + size_t(Sx)) * 4 + size_t(C)];
					}
				Out[(size_t(Y) * size_t(Hw) + size_t(X)) * 4 + size_t(C)] = uint8_t((Sum + 2) / 4);
			}
}

// ---- layout ----

bool LayoutFrom(const Json& WorksKind, const DashTuning& Tuning, const DialTuning& Kind, DashLayout& Out)
{
	Out = DashLayout();
	const Json* D = WorksKind.Get("dash");
	if (!D || !D->IsObject()) return false;
	const char* Names[WorksDials] = {"oil", "water", "volts", "fuel", "rev"};
	const double Tilt = D->Num("tilt", -0.35);
	const double C = std::cos(Tilt), S = std::sin(Tilt);
	Out.Right = V3(1, 0, 0);
	Out.Up = V3(0, C, S);
	Out.Out = V3(0, -S, C);
	const double Small = D->Num("radius", 0.05), Big = D->Num("revRadius", 0.085);
	for (int i = 0; i < WorksDials; i++)
	{
		const Json* P = D->Get(Names[i]);
		if (!P || !P->IsArray() || P->Size() < 3) return false;
		// (works.json's points are 4 mm out of the dash's face: Tools/fix/dump_works.ts.)
		const V3 On(P->At(0), P->At(1), P->At(2));
		Out.Faces[i].Middle = On + Out.Out * Tuning.FaceOut;
		Out.Faces[i].Radius = i == Revs ? Big : Small;
		Out.Faces[i].Tile = i;
		Out.Pivot[i] = On + Out.Out * Tuning.NeedleOut;
		Out.NeedleLength[i] = Out.Faces[i].Radius * 0.86;
	}
	// The speedometer: the rev counter's size, across at the kind's SpeedoX and up the dash from the rev
	// counter's middle (on the same face of the dash).
	{
		const V3 RevOn = Out.Faces[Revs].Middle - Out.Out * Tuning.FaceOut;
		const V3 On = RevOn + Out.Right * (Kind.SpeedoX - RevOn.x) + Out.Up * Kind.SpeedoUp;
		Out.Faces[Speed].Middle = On + Out.Out * Tuning.FaceOut;
		Out.Faces[Speed].Radius = Big;
		Out.Faces[Speed].Tile = SpeedTile;
		Out.Pivot[Speed] = On + Out.Out * Tuning.NeedleOut;
		Out.NeedleLength[Speed] = Big * 0.86;
		Out.FaceDepth = Tuning.FaceOut + 0.004;
	}
	// The warning lamps above the first three small dials (oil, water, volts), each a jewel in its bezel.
	for (int L = 0; L < LampCount; L++)
	{
		Out.Lamps[L].Middle = Out.Faces[L].Middle + Out.Up * Kind.LampLift;
		Out.Lamps[L].Radius = std::max(0.004, Kind.LampRadius - 0.004);
		Out.Lamps[L].Tile = JewelTile;
	}
	Out.bHas = true;
	return true;
}

std::vector<Quad> Quads(const DashLayout& L, const Atlas& A)
{
	std::vector<Quad> Out;
	if (!L.bHas) return Out;
	auto Add = [&](const DashSpot& S, bool bLamp, int Index) {
		Quad Q;
		Q.bLamp = bLamp;
		Q.Index = Index;
		double U0 = 0, V0 = 0, U1 = 1, V1 = 1;
		A.TileUv(S.Tile, U0, V0, U1, V1);
		// Bottom left, bottom right, top right, top left as the driver sees it (v runs down the picture).
		const int Sx[4] = {-1, 1, 1, -1}, Sy[4] = {-1, -1, 1, 1};
		for (int i = 0; i < 4; i++)
		{
			Q.P[i] = S.Middle + L.Right * (Sx[i] * S.Radius) + L.Up * (Sy[i] * S.Radius);
			Q.U[i] = Sx[i] < 0 ? U0 : U1;
			Q.V[i] = Sy[i] > 0 ? V0 : V1;
		}
		Out.push_back(Q);
	};
	for (int i = 0; i < DialCount; i++) Add(L.Faces[i], false, i);
	for (int i = 0; i < LampCount; i++) Add(L.Lamps[i], true, i);
	// The speedometer's bezel: a lip round the face (from just inside its rim out to the bezel's edge, 2 mm
	// proud of the face) and a drum from the lip back through the dash's face (its points are 4 mm out of
	// it; 6 mm more in case the dash curves away under it). All in the bezel's solid tile.
	{
		const DashSpot& S = L.Faces[Speed];
		// (The painted round ends at 0.95 of the quad's half-width: the lip laps its black edge, not its cream ring.)
		const double Inner = S.Radius * 0.945, Outer = S.Radius * 1.09;
		const V3 Lip = S.Middle + L.Out * 0.002;
		const V3 Into = S.Middle - L.Out * (L.FaceDepth + 0.006);
		double U0 = 0, V0 = 0, U1 = 1, V1 = 1;
		A.TileUv(BezelTile, U0, V0, U1, V1);
		const double Um = (U0 + U1) * 0.5, Vm = (V0 + V1) * 0.5;
		const auto Ring = [&](double Ang) { return L.Right * std::cos(Ang) + L.Up * std::sin(Ang); };
		for (int k = 0; k < BezelSides; k++)
		{
			const double A0 = 2.0 * 3.14159265358979323846 * k / BezelSides, A1 = 2.0 * 3.14159265358979323846 * (k + 1) / BezelSides;
			const V3 D0 = Ring(A0), D1 = Ring(A1);
			Quad Front;
			Front.bBezel = true;
			Front.Index = Speed;
			Front.P[0] = Lip + D0 * Inner;
			Front.P[1] = Lip + D0 * Outer;
			Front.P[2] = Lip + D1 * Outer;
			Front.P[3] = Lip + D1 * Inner;
			Quad Drum = Front;
			Drum.P[0] = Lip + D0 * Outer;
			Drum.P[1] = Into + D0 * Outer;
			Drum.P[2] = Into + D1 * Outer;
			Drum.P[3] = Lip + D1 * Outer;
			for (Quad* Q : {&Front, &Drum})
				for (int c = 0; c < 4; c++)
				{
					Q->U[c] = Um;
					Q->V[c] = Vm;
				}
			Out.push_back(Front);
			Out.push_back(Drum);
		}
	}
	return Out;
}

bool GaugeOf(const std::string& Name, EDial& Out)
{
	if (Name == "tilt") Out = Tilt;
	else if (Name == "oilTemp") Out = OilTemp;
	else if (Name == "wade") Out = Wade;
	else if (Name == "air") Out = Air;
	else return false;
	return true;
}

void FaceAlong(GaugeSpot& G, const V3& Out)
{
	const double L = Out.Length();
	if (!(L > 1e-9)) return;
	G.Out = Out * (1.0 / L);
	V3 Up = V3(0, 1, 0) - G.Out * G.Out.y;
	if (Up.Length() < 1e-6) Up = V3(0, 0, -1);
	G.Up = Up * (1.0 / Up.Length());
	G.Right = G.Up.Cross(G.Out);
}

Quad GaugeQuad(const GaugeSpot& G, const Atlas& A, const DashTuning& T)
{
	Quad Q;
	Q.Index = int(G.Id);
	double U0 = 0, V0 = 0, U1 = 1, V1 = 1;
	A.TileUv(int(G.Id), U0, V0, U1, V1);
	const int Sx[4] = {-1, 1, 1, -1}, Sy[4] = {-1, -1, 1, 1};
	// (Its face 2 mm proud of the pod's face the tool gives; the needle's middle 1.5 mm proud of that.)
	(void)T;
	const V3 M = G.Middle + G.Out * 0.002;
	for (int i = 0; i < 4; i++)
	{
		Q.P[i] = M + G.Right * (Sx[i] * G.Radius) + G.Up * (Sy[i] * G.Radius);
		Q.U[i] = Sx[i] < 0 ? U0 : U1;
		Q.V[i] = Sy[i] > 0 ? V0 : V1;
	}
	return Q;
}

V3 GaugePivot(const GaugeSpot& G, const DashTuning& T)
{
	(void)T;
	return G.Middle + G.Out * 0.0035;
}

V3 NeedleTip(const DashLayout& L, EDial D, double Share)
{
	const double A = NeedleAngle(Share);
	// Anticlockwise from up as the driver sees it: up turned towards his left (-Right).
	const V3 Dir = L.Up * std::cos(A) - L.Right * std::sin(A);
	return L.Pivot[D] + Dir * (L.NeedleLength[D] * (0.73 / 0.86));
}

// ---- the HUD ----

std::string GearName(int Gear)
{
	return Gear < 0 ? "R" : Gear == 0 ? "N" : std::to_string(Gear);
}

std::string DriveName(int Wheels, bool bFourWD, bool bTracked)
{
	if (bTracked || Wheels <= 0) return "TRACKS";
	const int Driven = std::max(0, Wheels - 2) + (bFourWD ? 2 : 0);
	return std::to_string(std::max(2, Driven)) + "WD";
}

std::vector<Cell> Cells(const DriveIn& In)
{
	std::vector<Cell> Out;
	if (In.Mph >= 0) Out.push_back({"SPEED", std::to_string(In.Mph) + " MPH", false});
	Out.push_back({"GEAR", GearName(In.Gear), In.Gear < 0});
	if (In.bHasRange) Out.push_back({"RATIO", In.Range ? "HIGH" : "LOW", In.Range == 0});
	Out.push_back({"DRIVE", DriveName(In.Wheels, In.bFourWD, In.bTracked), false});
	Out.push_back({"DIFF", In.bDiffLock ? "LOCKED" : "OPEN", In.bDiffLock});
	Out.push_back({"HANDBRAKE", In.bHandbrake ? "ON" : "OFF", In.bHandbrake});
	return Out;
}
} // namespace DeadIronDash
