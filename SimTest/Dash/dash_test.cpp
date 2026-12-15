// The cab's dials and the driving HUD (Source/DeadIron/Sim/Dash, Data/Dash/dash.json). Docs/Dash.md.
//
//   1. Each dial reads its gauge on its scale, and its needle swings 120 degrees either side of the top
//      (Dead Iron's dials.ts), left at nothing, right at full.
//   2. The faces are painted: round and opaque in their tile, clear outside, with their bands and marks.
//   3. On every kind's dash (Data/Fix/works.json) the faces stand out from the dash, clear of the bezels and
//      the still needles in her model, facing her driver's eye (Data/Vehicles/cabs.json), not over each
//      other, and seen from the eye with nothing of her real model in between (the person, 30 Nov 2026:
//      "all vehicles should have working dials in the cabin, properly aligned like Dead Iron original").
//   4. The HUD says her gear, high or low, 2WD / 4WD / 6WD, the diff lock and the handbrake.
//   5. The mouse works her cab (Dash/CabGrip): a click throws a switch, a lever is held and dragged notch by
//      notch (a quick click still moves it), the wheel is held and dragged, and a look at the rim takes it.
//   6. Her driver sits behind her wheel: the eye straight back from its middle, above it.
//   7. The view from behind: zoomed between its limits, and eased back behind her only once left alone.
//   9. (15 Dec 2026, the person: "add a speedometer to all vehicles, inside the cab and on the HUD too")
//      Every cab has a speedometer in front of its driver, seen through the wheel, on its own bezel, reading
//      mph off the back axle as a speedo cable does; the HUD says the speed.
//   8. Her levers move (the person, 30 Nov 2026: "the levers that I click on should move"): every lever her
//      cab offers the mouse is a mesh of its own (vehicle.json `levers`), gone from her fixed fittings, on
//      the place the mouse takes it, and turned as it is set: notch to notch, the gear stick through its gate.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "Dash/CabGrip.h"
#include "Dash/Dash.h"
#include "Dash/Levers.h"
#include "simtest.h"
#include "Vehicle/Cab.h"
#include "Vehicle/SimJson.h"
#include "Workshop/Glb.h"

using namespace DeadIronDash;
using DeadIronSim::CabSeat;
using DeadIronSim::Json;

namespace
{
struct FTri
{
	V3 A, B, C;
	std::string Part;
};

// Her parts as the truck hangs them (as SimTest/Cab loads them).
bool LoadKind(const std::string& Kind, std::vector<FTri>& Out)
{
	Json V;
	if (!Json::ParseFile("Data/Vehicles/" + Kind + "/vehicle.json", V)) return false;
	const Json* Parts = V.Get("parts");
	if (!Parts || !Parts->IsArray()) return false;
	for (const Json& P : Parts->A)
	{
		if (P.Bool("leftOff") || P.Bool("addon")) continue;
		const Json* Pv = P.Get("pivot");
		const V3 Pivot = Pv && Pv->Size() >= 3 ? V3(Pv->At(0), Pv->At(1), Pv->At(2)) : V3();
		std::vector<DeadIronWorkshop::GlbPrimitive> Prims;
		if (!DeadIronWorkshop::ReadGlb("Data/Vehicles/" + Kind + "/" + P.Str("file"), Prims)) return false;
		auto Design = [&](const V3& G) { return V3(-(G.x + Pivot.x), G.y + Pivot.y, -(G.z + Pivot.z)); };
		for (const auto& Prim : Prims)
		{
			auto At = [&](size_t i) { return Design(Prim.Pos[Prim.Idx.empty() ? i : Prim.Idx[i]]); };
			const size_t N = Prim.Idx.empty() ? Prim.Pos.size() : Prim.Idx.size();
			for (size_t i = 0; i + 2 < N; i += 3) Out.push_back({At(i), At(i + 1), At(i + 2), P.Str("id")});
		}
	}
	return !Out.empty();
}

double RayHit(const V3& O, const V3& D, const FTri& T)
{
	const V3 e1 = T.B - T.A, e2 = T.C - T.A, p = D.Cross(e2);
	const double det = e1.Dot(p);
	if (std::fabs(det) < 1e-12) return -1;
	const double inv = 1.0 / det;
	const V3 s = O - T.A;
	const double u = s.Dot(p) * inv;
	if (u < 0 || u > 1) return -1;
	const V3 q = s.Cross(e1);
	const double v = D.Dot(q) * inv;
	if (v < 0 || u + v > 1) return -1;
	const double t = e2.Dot(q) * inv;
	return t > 1e-6 ? t : -1;
}

bool Near(double A, double B, double Tol) { return std::fabs(A - B) <= Tol; }
uint8_t Alpha(uint32_t P) { return uint8_t(P & 255); }
int Ch(uint32_t P, int I) { return int((P >> (24 - 8 * I)) & 255); }
} // namespace

int main()
{
	DashTuning Tune;
	std::string Err;
	SIMTEST_SECTION("Data/Dash/dash.json");
	if (!SIMTEST_CHECK(ReadDashFile("Data/Dash/dash.json", Tune, &Err), "Data/Dash/dash.json reads")) return SimTest::Finish("dash_test");
	SIMTEST_CHECK(Near(Tune.Default.RevMax, 3000, 1e-9) && Near(Tune.For("scout").RevMax, 4000, 1e-9),
		"rev counters: 3000 by default, the Scout's 4000");
	SIMTEST_CHECK(Near(Tune.For("ranger").RevMax, 3000, 1e-9), "a kind with none of her own takes the default");

	// ---- 1. readings and needles ----
	SIMTEST_SECTION("1. what the needles read");
	const DialTuning& D = Tune.Default;
	SIMTEST_NEAR(Share(Oil, 3.0, D), 0.5, 1e-9, "oil: 3 bar is half its 0..6");
	SIMTEST_NEAR(Share(Water, 80.0, D), 0.5, 1e-9, "water: 80 C is half its 40..120 (N)");
	SIMTEST_NEAR(Share(Water, 12.0, D), 0.0, 1e-9, "water: cold sits at its stop");
	SIMTEST_NEAR(Share(Volts, 24.0, D), 0.5, 1e-9, "volts: 24 is half its 16..32");
	SIMTEST_NEAR(Share(Volts, 0.0, D), 0.0, 1e-9, "volts: master off sits at its stop");
	SIMTEST_NEAR(Share(Fuel, 0.25, D), 0.25, 1e-9, "fuel: a quarter");
	SIMTEST_NEAR(Share(Revs, 1500.0, D), 0.5, 1e-9, "revs: 1500 of 3000");
	SIMTEST_NEAR(Share(Revs, -1500.0, D), 0.5, 1e-9, "revs: turning backwards reads the same");
	SIMTEST_NEAR(Share(Revs, 9000.0, D), 1.0, 1e-9, "revs: over the top sits at its stop");
	SIMTEST_NEAR(Share(Oil, std::nan(""), D), 0.0, 1e-9, "a reading that isn't a number sits at nothing");
	SIMTEST_NEAR(Share(Speed, 30.0, D), 0.5, 1e-9, "speed: 30 mph is half a lorry's 0..60");
	SIMTEST_NEAR(Share(Speed, 40.0, Tune.For("scout")), 0.5, 1e-9, "speed: 40 mph is half the Scout's 0..80");
	SIMTEST_NEAR(Share(Speed, 200.0, D), 1.0, 1e-9, "speed: past the top it sits at its stop");
	SIMTEST_NEAR(NeedleAngle(0.0), 2.1, 1e-12, "nothing: 2.1 rad anticlockwise of the top (lower left)");
	SIMTEST_NEAR(NeedleAngle(0.5), 0.0, 1e-12, "half: straight up");
	SIMTEST_NEAR(NeedleAngle(1.0), -2.1, 1e-12, "full: 2.1 rad clockwise (lower right)");
	{
		double N = 0.0;
		for (int i = 0; i < 60; i++) N = Ease(N, 1.0, 1.0 / 60.0, Tune.Ease);
		SIMTEST_CHECK(N > 0.9 && N < 1.0, "a needle swings most of the way over in a second, not at once");
		SIMTEST_NEAR(Ease(0.3, 0.8, 0.0), 0.3, 1e-12, "no time, no swing");
		SIMTEST_NEAR(Ease(0.3, 0.8, 10.0), 0.8, 1e-12, "a long frame lands it, no overshoot");
	}

	// ---- 2. the faces ----
	SIMTEST_SECTION("2. the faces painted");
	Atlas A;
	Paint(D, A, 256);
	SIMTEST_CHECK(A.Width() == 768 && A.Height() == 1024 && A.Rgba.size() == size_t(768 * 1024 * 4), "three faces a row, four rows, 256 px each");
	for (int i = 0; i <= JewelTile; i++)
	{
		const int X0 = (i % 3) * 256, Y0 = (i / 3) * 256;
		char What[160];
		std::snprintf(What, sizeof What, "tile %d: opaque in its middle, clear in its corners", i);
		SIMTEST_CHECK(Alpha(A.Pixel(X0 + 128, Y0 + 128)) == 255 && Alpha(A.Pixel(X0 + 2, Y0 + 2)) == 0 && Alpha(A.Pixel(X0 + 253, Y0 + 253)) == 0, What);
	}
	{
		// The rev counter's red band, just inside the marks at 95 % of its scale.
		const double R = 128 - 6, Ang = NeedleAngle(0.95), Rr = R - 34;
		const uint32_t P = A.Pixel(256 + 128 + int(-std::sin(Ang) * Rr), 256 + 128 + int(-std::cos(Ang) * Rr));
		SIMTEST_CHECK(Ch(P, 0) > 150 && Ch(P, 1) < 90 && Ch(P, 2) < 70, "the rev counter's red band at its top");
		const double G = NeedleAngle(1400.0 / 3000.0);
		const uint32_t Q = A.Pixel(256 + 128 + int(-std::sin(G) * Rr), 256 + 128 + int(-std::cos(G) * Rr));
		SIMTEST_CHECK(Ch(Q, 1) > Ch(Q, 0) + 40, "and green where she is happy (1400 rpm)");
		// A big mark at the oil gauge's nothing (cream), on its black face.
		const double M = NeedleAngle(0.0), Rm = R - 15;
		const uint32_t K = A.Pixel(128 + int(std::lround(-std::sin(M) * Rm)), 128 + int(std::lround(-std::cos(M) * Rm)));
		SIMTEST_CHECK(Ch(K, 0) > 150 && Ch(K, 1) > 150, "the oil gauge's mark at nothing is cream");
		const uint32_t F = A.Pixel(128, 128 + 30);
		SIMTEST_CHECK(Ch(F, 0) < 60, "its face is black under its middle");
		// Words were painted: the name below the middle (gold) has some pixels.
		int Gold = 0;
		for (int Y = 128 + 48; Y < 128 + 72; Y++)
			for (int X = 128 - 40; X < 128 + 40; X++)
			{
				const uint32_t P2 = A.Pixel(X, Y);
				if (Ch(P2, 0) > 180 && Ch(P2, 1) > 140 && Ch(P2, 2) < 120) Gold++;
			}
		SIMTEST_CHECK(Gold > 60, "the oil gauge's name is written under its middle");
	}
	{
		// The speedometer's face (tile 10): round, opaque in its middle, its figures cream; the bezel's tile solid.
		const int X0 = (SpeedTile % 3) * 256, Y0 = (SpeedTile / 3) * 256;
		SIMTEST_CHECK(Alpha(A.Pixel(X0 + 128, Y0 + 128)) == 255 && Alpha(A.Pixel(X0 + 2, Y0 + 2)) == 0, "the speedometer's tile: round, clear in its corners");
		int Cream = 0;
		for (int Y = Y0; Y < Y0 + 256; Y++)
			for (int X = X0; X < X0 + 256; X++)
			{
				const uint32_t P = A.Pixel(X, Y);
				if (Alpha(P) == 255 && Ch(P, 0) > 200 && Ch(P, 1) > 200) Cream++;
			}
		SIMTEST_CHECK(Cream > 2000, "and marked and figured in cream");
		const int Bx = (BezelTile % 3) * 256, By = (BezelTile / 3) * 256;
		SIMTEST_CHECK(Alpha(A.Pixel(Bx, By)) == 255 && Alpha(A.Pixel(Bx + 255, By + 255)) == 255 && Ch(A.Pixel(Bx + 128, By + 128), 0) < 60, "the bezel's tile is solid dark steel to its corners");
		const std::vector<DialScale> Sc = Scales(Tune.For("scout"));
		SIMTEST_CHECK(Sc.size() > size_t(Speed) && Sc[Speed].Figures.size() == 9 && Sc[Speed].Figures.back().second == "80" && Sc[Speed].Unit == "MPH", "the Scout's speedometer: 0 to 80 mph, a figure every 10");
		SIMTEST_CHECK(Scales(D)[Speed].Figures.back().second == "60" && Scales(D)[Speed].Marks == 12, "a lorry's: 0 to 60, a mark every 5");
	}
	{
		std::vector<uint8_t> Half;
		HalfSize(A.Rgba, A.Width(), A.Height(), Half);
		SIMTEST_CHECK(Half.size() == size_t(384 * 512 * 4) && Half[(size_t(64) * 384 + 64) * 4 + 3] == 255 && Half[3] == 0, "a mip at half size keeps the round faces");
		Atlas S;
		Paint(Tune.For("scout"), S, 128);
		SIMTEST_CHECK(S.Width() == 384 && Alpha(S.Pixel(64, 64)) == 255, "a smaller picture paints the same faces");
	}

	// ---- 3. on every kind's dash ----
	SIMTEST_SECTION("3. on every kind's dash");
	Json Works;
	std::map<std::string, CabSeat> Cabs;
	SIMTEST_CHECK(Json::ParseFile("Data/Fix/works.json", Works, &Err), "Data/Fix/works.json reads");
	SIMTEST_CHECK(DeadIronSim::ReadCabsFile("Data/Vehicles/cabs.json", Cabs, &Err), "Data/Vehicles/cabs.json reads");
	int Kinds = 0;
	for (const auto& [Kind, Entry] : Works.O)
	{
		if (Kind[0] == '_') continue;
		DashLayout L;
		char What[256];
		std::snprintf(What, sizeof What, "%s: her dials laid out from works.json", Kind.c_str());
		if (!SIMTEST_CHECK(LayoutFrom(Entry, Tune, Tune.For(Kind), L), What)) continue;
		Kinds++;
		// Out of the dash's face: works.json's points are 4 mm out; the bezels' fronts 8 mm, the model's still needles 11.5 mm.
		const double FaceOut = 0.004 + Tune.FaceOut, NeedleOut = 0.004 + Tune.NeedleOut;
		std::snprintf(What, sizeof What, "%s: faces %.1f mm out, clear of the model's still needles (11.5 mm) by a millimetre", Kind.c_str(), FaceOut * 1000);
		SIMTEST_CHECK(FaceOut >= 0.0125, What);
		std::snprintf(What, sizeof What, "%s: needles (2 mm thick) stand off their faces", Kind.c_str());
		SIMTEST_CHECK(NeedleOut - 0.001 >= FaceOut + 0.0005, What);
		SIMTEST_NEAR(L.Right.Dot(L.Up), 0.0, 1e-12, "the dash's directions are square");
		SIMTEST_NEAR(L.Up.Cross(L.Out).Dot(L.Right), 1.0, 1e-12, "and right-handed (x right, up its face, out at the driver)");
		// Not over each other.
		bool bApart = true;
		const DashSpot* Spots[DialCount + LampCount];
		for (int i = 0; i < DialCount; i++) Spots[i] = &L.Faces[i];
		for (int i = 0; i < LampCount; i++) Spots[DialCount + i] = &L.Lamps[i];
		for (int i = 0; i < DialCount + LampCount; i++)
			for (int j = i + 1; j < DialCount + LampCount; j++)
				if ((Spots[i]->Middle - Spots[j]->Middle).Length() < Spots[i]->Radius + Spots[j]->Radius - 1e-9)
				{
					std::printf("       %s: spot %d and %d overlap\n", Kind.c_str(), i, j);
					bApart = false;
				}
		std::snprintf(What, sizeof What, "%s: no face or lamp over another", Kind.c_str());
		SIMTEST_CHECK(bApart, What);
		// The needles: up at half, left at nothing, right at full, as the driver sees them.
		for (int d = 0; d < DialCount; d++)
		{
			const V3 Lo = NeedleTip(L, EDial(d), 0.0) - L.Pivot[d], Mid = NeedleTip(L, EDial(d), 0.5) - L.Pivot[d], Hi = NeedleTip(L, EDial(d), 1.0) - L.Pivot[d];
			if (!(Lo.Dot(L.Right) < 0 && Lo.Dot(L.Up) < 0 && Mid.Dot(L.Up) > 0 && Hi.Dot(L.Right) > 0 && Hi.Dot(L.Up) < 0 && Mid.Length() < L.Faces[d].Radius))
			{
				std::snprintf(What, sizeof What, "%s: dial %d's needle swings lower left to lower right inside its face", Kind.c_str(), d);
				SIMTEST_CHECK(false, What);
			}
		}
		// The quads: every corner on its face's plane, their pictures the right tiles.
		Atlas Small;
		Paint(Tune.For(Kind), Small, 64);
		const std::vector<Quad> Qs = Quads(L, Small);
		size_t Plain = 0, Bezel = 0;
		for (const Quad& Q : Qs) (Q.bBezel ? Bezel : Plain)++;
		std::snprintf(What, sizeof What, "%s: six faces (the speedometer too), three lamps and the speedometer's bezel", Kind.c_str());
		SIMTEST_CHECK(Plain == size_t(DialCount + LampCount) && Bezel == size_t(2 * BezelSides), What);
		bool bFlat = true;
		for (const Quad& Q : Qs)
			if (!Q.bBezel)
				for (int c = 0; c < 4; c++) bFlat &= std::fabs((Q.P[c] - Qs[0].P[0]).Dot(L.Out)) < 5e-4;   // (works.json keeps 4 places)
		std::snprintf(What, sizeof What, "%s: the faces lie in one plane, out of the dash", Kind.c_str());
		SIMTEST_CHECK(bFlat, What);
		SIMTEST_CHECK(Qs.size() > 4 && Qs[4].U[0] < Qs[4].U[1] && Qs[4].V[2] < Qs[4].V[1], "the rev counter's picture is the right way up (v runs down, u right)");
		{
			// The speedometer: the rev counter's size, in its own tile, its bezel's lip proud of its face and
			// its drum back through the dash's face.
			double U0 = 0, V0 = 0, U1 = 1, V1 = 1;
			Small.TileUv(SpeedTile, U0, V0, U1, V1);
			const Quad& Sq = Qs[size_t(Speed)];
			std::snprintf(What, sizeof What, "%s: the speedometer is the rev counter's size and wears its own picture", Kind.c_str());
			SIMTEST_CHECK(Near(L.Faces[Speed].Radius, L.Faces[Revs].Radius, 1e-12) && Near(Sq.U[0], U0, 1e-9) && Near(Sq.V[0], V1, 1e-9), What);
			double Proud = -1, Deep = 1;
			for (const Quad& Q : Qs)
				if (Q.bBezel)
					for (int c = 0; c < 4; c++)
					{
						const double O = (Q.P[c] - L.Faces[Speed].Middle).Dot(L.Out);
						Proud = std::max(Proud, O);
						Deep = std::min(Deep, O);
					}
			std::snprintf(What, sizeof What, "%s: its bezel stands 2 mm proud of the face and goes back past the dash's face (%.1f mm .. %.1f mm)", Kind.c_str(), Deep * 1000, Proud * 1000);
			SIMTEST_CHECK(Near(Proud, 0.002, 1e-6) && Deep < -L.FaceDepth, What);
			// In front of its driver (seen through the wheel) where the kind has a seat.
			const auto Seat = Cabs.find(Kind);
			if (Seat != Cabs.end())
			{
				std::snprintf(What, sizeof What, "%s: the speedometer is in front of the driver (%.0f cm aside of the eye)", Kind.c_str(), std::fabs(L.Faces[Speed].Middle.x - Seat->second.Eye.x) * 100);
				SIMTEST_CHECK(std::fabs(L.Faces[Speed].Middle.x - Seat->second.Eye.x) < 0.2, What);
			}
		}

		// Facing her driver, near enough to read, seen with nothing of her between.
		const auto Seat = Cabs.find(Kind);
		if (Seat == Cabs.end()) continue;
		const V3 Eye0 = Seat->second.Eye;
		std::vector<FTri> Tris;
		const bool bModel = LoadKind(Kind, Tris);
		const V3 Eye = Eye0;
		for (int d = 0; d < DialCount; d++)
		{
			const V3 To = L.Faces[d].Middle - Eye;
			std::snprintf(What, sizeof What, "%s: dial %d faces her driver and is within 1.5 m of his eye", Kind.c_str(), d);
			SIMTEST_CHECK(To.Dot(L.Out) < 0 && To.Length() < 1.5, What);
			if (!bModel) continue;
			const double Len = To.Length();
			const V3 Dir = To * (1.0 / Len);
			double First = 1e9;
			std::string By;
			for (const FTri& T : Tris)
			{
				const double t = RayHit(Eye, Dir, T);
				if (t > 0 && t < First) First = t, By = T.Part;
			}
			// (The model's own bezel round it and the still needle behind are allowed: they are under the face.)
			std::snprintf(What, sizeof What, "%s: dial %d seen from the seat (first met %.2f m of %.2f, by %s)", Kind.c_str(), d, First, Len, By.c_str());
			SIMTEST_CHECK(First >= Len - 0.002 || First > 1e8, What);
		}
	}
	SIMTEST_CHECK(Kinds >= 8, "every kind in works.json has her dials");

	// ---- 4. the HUD ----
	SIMTEST_SECTION("4. the HUD's line");
	SIMTEST_CHECK(GearName(-1) == "R" && GearName(0) == "N" && GearName(3) == "3", "gears: R, N, 1..");
	SIMTEST_CHECK(DriveName(4, false, false) == "2WD" && DriveName(4, true, false) == "4WD", "a four-wheeler: 2WD, or 4WD with her front axle in");
	SIMTEST_CHECK(DriveName(6, false, false) == "4WD" && DriveName(6, true, false) == "6WD", "a six-wheeler: her two back axles (4WD), all six with the front in (6WD)");
	SIMTEST_CHECK(DriveName(0, false, true) == "TRACKS", "a tracked one says so");
	{
		DriveIn In;
		In.Gear = 2;
		In.Range = 0;
		In.bFourWD = true;
		In.Wheels = 6;
		In.bDiffLock = true;
		In.bHandbrake = false;
		std::vector<Cell> C = Cells(In);
		SIMTEST_CHECK(C.size() == 5, "five cells: gear, ratio, drive, diff, handbrake");
		SIMTEST_CHECK(C.size() == 5 && C[0].Value == "2" && C[1].Value == "LOW" && C[2].Value == "6WD" && C[3].Value == "LOCKED" && C[4].Value == "OFF", "they say 2, LOW, 6WD, LOCKED, OFF");
		SIMTEST_CHECK(C.size() == 5 && C[1].bWarn && C[3].bWarn && !C[4].bWarn, "low ratio and the diff locked catch the eye; the handbrake off doesn't");
		In.bHandbrake = true;
		SIMTEST_CHECK(Cells(In)[4].Value == "ON" && Cells(In)[4].bWarn, "the handbrake on does");
		In.Mph = 23;
		C = Cells(In);
		SIMTEST_CHECK(C.size() == 6 && C[0].Label == "SPEED" && C[0].Value == "23 MPH" && !C[0].bWarn && C[1].Label == "GEAR", "with the speedometer read, the speed leads: SPEED 23 MPH");
	}
	{
		// The speedometer off the back axle, as its cable from the transfer box (9.).
		const double R = 0.45;
		const double Ms = 10.0;   // 10 m/s, 22.4 mph
		SIMTEST_NEAR(SpeedoMph({Ms / R, Ms / R, Ms / R, Ms / R}, {true, true, false, false}, R), Ms * MphPerMs, 1e-9, "rolling at 10 m/s it reads 22.4 mph");
		SIMTEST_NEAR(SpeedoMph({-Ms / R, -Ms / R, -Ms / R, -Ms / R}, {true, true, false, false}, R), Ms * MphPerMs, 1e-9, "backwards it reads the same");
		SIMTEST_NEAR(SpeedoMph({0.0, 0.0, 2 * Ms / R, 2 * Ms / R}, {true, true, false, false}, R), 2 * Ms * MphPerMs, 1e-9, "the back wheels spinning in mud read high, whatever the front do");
		SIMTEST_NEAR(SpeedoMph({Ms / R, Ms / R, 0.0, 0.0}, {true, true, false, false}, R), 0.0, 1e-9, "locked back wheels sliding read nothing");
		SIMTEST_NEAR(SpeedoMph({0.0, 0.0, 2 * Ms / R, 0.0}, {true, true, false, false}, R), Ms * MphPerMs, 1e-9, "one back wheel spinning, the other still: half (the differential)");
		SIMTEST_NEAR(SpeedoMph({1, 1, 1, 1, 1, 1}, {true, true, false, false, false, false}, R), R * MphPerMs, 1e-9, "a six-wheeler: her two back axles");
		SIMTEST_NEAR(SpeedoMph({}, {}, R), 0.0, 1e-12, "no wheels, nothing");
		SIMTEST_NEAR(SpeedoMph({std::nan(""), 1.0}, {false, false}, R), R * MphPerMs, 1e-9, "a wheel that isn't a number is left out");
	}

	// ---- 5. the mouse in the cab ----
	SIMTEST_SECTION("5. the mouse in the cab");
	SIMTEST_CHECK(GripOf("master") == EGrip::Click && GripOf("stop") == EGrip::Click && GripOf("lamps") == EGrip::Click, "switches are clicked");
	SIMTEST_CHECK(GripOf("starter") == EGrip::Held, "the starter is held");
	for (const char* L : {"gear", "range", "fourWD", "diffLock", "handbrake", "handThrottle", "winch", "ctis"})
		SIMTEST_CHECK(GripOf(L) == EGrip::Lever, (std::string(L) + " is held and dragged").c_str());
	{
		const GripTuning T;
		LeverGrip G = TakeLever(2, 10);
		SIMTEST_CHECK(DragLever(G, T.Notch * 0.4, T) == 2, "a small drag stays in its notch");
		SIMTEST_CHECK(DragLever(G, T.Notch * 0.7, T) == 3, "dragged a notch's worth back, the next notch back");
		SIMTEST_CHECK(DragLever(G, -T.Notch * 4.0, T) == 0, "pushed hard forward it stops at the front");
		SIMTEST_CHECK(LetGoLever(G, false, T) == 0, "let go, it stays where dragged");
		LeverGrip C = TakeLever(4, 10);
		DragLever(C, 1.0, T);
		SIMTEST_CHECK(LetGoLever(C, false, T) == 3 && LetGoLever(C, true, T) == 5, "a click moves it a notch: forward, or back with the back click");
		LeverGrip Two = TakeLever(0, 1);
		SIMTEST_CHECK(LetGoLever(Two, false, T) == 1, "a click throws a two-place lever over");
		LeverGrip Winch = TakeLever(1, 2, 1);
		SIMTEST_CHECK(DragLever(Winch, T.Notch, T) == 2 && LetGoLever(Winch, false, T) == 1, "the winch lever, pulled back, winds in and springs home when let go");
		SIMTEST_NEAR(SteerDrag(0.0, 100.0, T), 100.0 * T.Steer, 1e-9, "dragged right, the wheel turns right");
		SIMTEST_NEAR(SteerDrag(0.9, 1000.0, T), 1.0, 1e-9, "no further than the lock");
	}
	int Wheels = 0;
	for (const auto& [Kind, Seat] : Cabs)
	{
		if (!Seat.Wheel.bHas) continue;
		++Wheels;
		const V3 Rim = Seat.Wheel.Rim(-0.8);   // ten o'clock, where a hand goes
		const V3 Dir = (Rim - Seat.Eye).Normalized();
		double Along = 0.0;
		SIMTEST_CHECK(PickWheel(Seat, Seat.Eye, Dir, Along) && Along > 0.2, (Kind + ": a look at her wheel's rim takes it").c_str());
		const V3 Away = (Seat.Wheel.Centre + V3(0.0, 0.8, 0.0) - Seat.Eye).Normalized();
		SIMTEST_CHECK(!PickWheel(Seat, Seat.Eye, Away, Along), (Kind + ": a look well over it doesn't").c_str());
		// ---- 6. behind the wheel ----
		const V3 Back = Seat.Eye - Seat.Wheel.Centre;
		char What[200];
		std::snprintf(What, sizeof What, "%s: her driver's eye is straight back from her wheel's middle (%.0f cm aside), behind it (%.0f cm) and above it (%.0f cm)",
			Kind.c_str(), std::fabs(Back.x) * 100, Back.z * 100, Back.y * 100);
		SIMTEST_CHECK(std::fabs(Back.x) < 0.03 && Back.z > 0.25 && Back.y > 0.2, What);
	}
	SIMTEST_CHECK(Wheels >= 7, "every wheeled kind has her wheel in cabs.json");

	// ---- 7. the view from behind ----
	SIMTEST_SECTION("7. the view from behind");
	{
		const ChaseTuning T;
		SIMTEST_NEAR(ChaseZoom(1.0, 1.0, T), T.Step, 1e-9, "a notch of the wheel moves it out a step");
		SIMTEST_NEAR(ChaseZoom(1.0, -50.0, T), T.Near, 1e-9, "no nearer than its limit");
		SIMTEST_NEAR(ChaseZoom(1.0, 50.0, T), T.Far, 1e-9, "no further than its limit");
		SIMTEST_CHECK(ChaseZoomHeld(1.0, -1, 0.5, T) < 1.0 && ChaseZoomHeld(1.0, 1, 0.5, T) > 1.0, "the D-pad held moves it in and out");
		SIMTEST_NEAR(TurnWith(90.0, 0.0, 0.0), 90.0, 1e-9, "left alone, it stays where you put it (no return to centre)");
		SIMTEST_NEAR(TurnWith(90.0, 10.0, 40.0), 120.0, 1e-9, "she turns, it keeps its angle round her");
		SIMTEST_NEAR(TurnWith(170.0, 170.0, -170.0), -170.0, 1e-9, "the short way round, across the seam");
		double Ang = 120.0, Her = 0.0;
		for (int I = 0; I < 600; ++I) { const double Was = Her; Her = std::fmod(Her + 0.5, 360.0); Ang = TurnWith(Ang, Was, Her); }
		SIMTEST_NEAR(std::fmod(Ang - Her + 720.0, 360.0), 120.0, 1e-6, "ten seconds of turning later, still 120 degrees round her");
	}

	// ---- 8. her levers move ----
	SIMTEST_SECTION("8. her levers move");
	{
		Json CabList;
		SIMTEST_CHECK(Json::ParseFile("Data/Vehicles/cabs.json", CabList), "Data/Vehicles/cabs.json reads");
		int KindsSeen = 0, Levers = 0;
		for (const auto& KV : CabList.O)
		{
			const std::string& Kind = KV.first;
			if (Kind[0] == '_') continue;
			std::vector<CabLever> List;
			if (!SIMTEST_CHECK(ReadLeversFile("Data/Vehicles/" + Kind + "/vehicle.json", List), (Kind + ": her vehicle.json lists her levers").c_str())) continue;
			KindsSeen++;
			// Her fixed fittings, by their triangles' middles (to the mm).
			std::map<long long, int> Fixed;
			auto Key = [](const V3& C) { return (llround(C.x * 1000) * 4000003LL + llround(C.y * 1000)) * 4000037LL + llround(C.z * 1000); };
			{
				std::vector<DeadIronWorkshop::GlbPrimitive> Prims;
				SIMTEST_CHECK(DeadIronWorkshop::ReadGlb("Data/Vehicles/" + Kind + "/parts/fixtures.glb", Prims), (Kind + ": her fixtures read").c_str());
				for (const auto& Prim : Prims)
				{
					const size_t N = Prim.Idx.empty() ? Prim.Pos.size() : Prim.Idx.size();
					auto At = [&](size_t i) { return Prim.Pos[Prim.Idx.empty() ? i : Prim.Idx[i]]; };
					for (size_t i = 0; i + 2 < N; i += 3)
					{
						const V3 C = (At(i) + At(i + 1) + At(i + 2)) * (1.0 / 3.0);
						Fixed[Key(V3(-C.x, C.y, -C.z))]++;
					}
				}
			}
			const Json* Controls = CabList.Get(Kind) ? CabList.Get(Kind)->Get("controls") : nullptr;
			for (size_t c = 0; Controls && c < Controls->Size(); c++)
			{
				const Json& Ctl = Controls->A[c];
				const std::string Id = Ctl.Str("id");
				if (GripOf(Id) != EGrip::Lever) continue;
				const CabLever* L = FindLever(List, Id);
				if (!SIMTEST_CHECK(L, (Kind + ": her " + Id + " is a lever of its own").c_str())) continue;
				Levers++;
				// Its mesh, upright about its pivot (design frame, about the pivot).
				std::vector<DeadIronWorkshop::GlbPrimitive> Prims;
				std::vector<V3> Pts;
				if (!SIMTEST_CHECK(DeadIronWorkshop::ReadGlb("Data/Vehicles/" + Kind + "/parts/" + L->Mesh + ".glb", Prims), (Kind + ": " + L->Mesh + ".glb reads").c_str())) continue;
				for (const auto& Prim : Prims)
				{
					const size_t N = Prim.Idx.empty() ? Prim.Pos.size() : Prim.Idx.size();
					for (size_t i = 0; i < N; i++)
					{
						const V3 G = Prim.Pos[Prim.Idx.empty() ? i : Prim.Idx[i]];
						Pts.push_back(V3(-G.x, G.y, -G.z));
					}
				}
				// Its places: every notch (every gear), and the values the truck sets between.
				std::vector<double> Values;
				if (L->Control == ELever::Stick)
					for (int g = -1; g <= L->Forward; g++) Values.push_back(g);
				else if (L->Control == ELever::Notch)
					for (const auto& N : L->Notches) Values.push_back(N.first);
				else
					Values = {0.0, 1.0};
				const Json* AtJ = Ctl.Get("at");
				const V3 Clicked = AtJ ? V3(AtJ->At(0), AtJ->At(1), AtJ->At(2)) : V3();
				double Nearest = 1e9, Spread = 0.0, Left = 1.0;
				std::vector<V3> Tips;
				// (cabs.json has a lever where it is clicked: at its knob in the middle of its throw.)
				std::vector<LeverPose> Poses;
				for (double Val : Values) Poses.push_back(PoseFor(*L, Val));
				if (L->Control != ELever::Stick)
				{
					LeverPose Middle;
					Middle.Angle = 0.5 * (Poses.front().Angle + Poses.back().Angle);
					Poses.push_back(Middle);
				}
				for (const LeverPose& Pose : Poses)
				{
					const Quat Q = LeverTurn(*L, Pose);
					size_t Same = 0;
					V3 Tip;
					double Far = -1;
					for (size_t i = 0; i < Pts.size(); i++)
					{
						const V3 P = L->Pivot + Pts[i].Rotated(Q);
						Nearest = std::min(Nearest, (P - Clicked).Length());
						if (Pts[i].Length() > Far) Far = Pts[i].Length(), Tip = P;
						if (i % 3 == 2)
						{
							const V3 C = (L->Pivot + Pts[i - 2].Rotated(Q) + L->Pivot + Pts[i - 1].Rotated(Q) + P) * (1.0 / 3.0);
							Same += Fixed.count(Key(C));
						}
					}
					Left = std::min(Left, double(Same) / double(std::max<size_t>(1, Pts.size() / 3)));
					for (const V3& T : Tips) Spread = std::max(Spread, (T - Tip).Length());
					Tips.push_back(Tip);
				}
				char What[240];
				std::snprintf(What, sizeof What, "%s: her %s's mesh is where the mouse takes it (%.1f cm from it at its nearest place)", Kind.c_str(), Id.c_str(), Nearest * 100);
				SIMTEST_CHECK(Nearest < 0.06, What);
				std::snprintf(What, sizeof What, "%s: her %s is no longer drawn in her fixed fittings too", Kind.c_str(), Id.c_str());
				SIMTEST_CHECK(Left < 0.05, What);
				std::snprintf(What, sizeof What, "%s: her %s's knob moves %.1f cm across its places", Kind.c_str(), Id.c_str(), Spread * 100);
				SIMTEST_CHECK(Spread > 0.04, What);
			}
			// The ones the mouse doesn't work (a tank's steering levers) are drawn as they are set too.
			for (const CabLever& L : List)
				if (L.Control == ELever::Pull)
					SIMTEST_CHECK(LeverSlide(L, PoseFor(L, 1.0)).Length() > 0.003 && LeverSlide(L, PoseFor(L, 0.0)).Length() < 1e-9,
						(Kind + ": her " + L.Id + " knob slides as it is set").c_str());
				else
					SIMTEST_CHECK(TurnAngle(LeverTurn(L, PoseFor(L, 1.0))) > 0.05 || TurnAngle(LeverTurn(L, PoseFor(L, -1.0))) > 0.05,
						(Kind + ": her " + L.Id + " turns as it is set").c_str());
		}
		SIMTEST_CHECK(KindsSeen >= 8 && Levers >= 50, "every cab's levers are meshes of their own");

		// Notch to notch at its own pace, and the stick through its gate (back to the crossway, across, in).
		CabLever Stick;
		Stick.Control = ELever::Stick;
		Stick.Forward = 5;
		LeverPose Now = PoseFor(Stick, 1), Want = PoseFor(Stick, 4);
		SIMTEST_CHECK(Now.Plane == 0.0 && Now.Depth == 1.0 && Want.Plane == 1.0 && Want.Depth == -1.0, "first is forward in the left of the gears, fourth back in the next");
		bool bAcrossOut = true, bCrossed = false;
		for (int i = 0; i < 200 && !(Now == Want); i++)
		{
			const LeverPose Next = StepPose(Stick, Now, Want, 1.0 / 60.0);
			if (Next.Plane != Now.Plane && std::fabs(Now.Depth) > 1e-9) bAcrossOut = false;
			if (Next.Plane != Now.Plane) bCrossed = true;
			Now = Next;
		}
		SIMTEST_CHECK(Now == Want, "the stick gets to fourth");
		SIMTEST_CHECK(bCrossed && bAcrossOut, "it goes across only in the crossway (never across a slot)");
		CabLever Notch;
		Notch.Notches = {{1, -0.35}, {0, 0.35}};
		const LeverPose High = PoseFor(Notch, 1), Low = PoseFor(Notch, 0);
		SIMTEST_NEAR(High.Angle, -0.35, 1e-9, "range in HIGH stands forward (Dead Iron's -0.35)");
		SIMTEST_NEAR(Low.Angle, 0.35, 1e-9, "in LOW, back");
		const LeverPose Mid = StepPose(Notch, High, Low, 0.05);
		SIMTEST_CHECK(Mid.Angle > High.Angle && Mid.Angle < Low.Angle, "it swings over, not jumps");
		CabLever Hand;
		Hand.Notches = {{0, -0.4}, {0.25, -0.2}, {0.5, 0.0}, {0.75, 0.2}, {1, 0.4}};
		SIMTEST_NEAR(PoseFor(Hand, 0.6).Angle, 0.08, 1e-9, "the hand throttle stands between its notches as the truck sets it");
		SIMTEST_NEAR(TurnAngle(LeverTurn(Notch, High)), 0.35, 1e-9, "a notched lever turns by its angle");
		// A dash knob pulled out and a button pressed in (Docs/CabInteriors.md), sliding at their own pace.
		CabLever Knob;
		Knob.Control = ELever::Pull;
		Knob.Travel = 0.02;
		Knob.Y = V3(0, 0, 1);
		SIMTEST_NEAR(LeverSlide(Knob, PoseFor(Knob, 1.0)).z, 0.02, 1e-9, "a pull knob set stands out by its travel along its Y");
		SIMTEST_NEAR(TurnAngle(LeverTurn(Knob, PoseFor(Knob, 1.0))), 0.0, 1e-9, "and doesn't turn");
		const LeverPose Half = StepPose(Knob, PoseFor(Knob, 0.0), PoseFor(Knob, 1.0), 0.04);
		SIMTEST_CHECK(Half.Slide > 0.0 && Half.Slide < 0.02, "it slides out, not jumps");
	}
	// ---- 9. each lever is taken where it stands ----
	// The person (30 Nov 2026): "When trying to move the blue lever it always seems to move the red - please
	// create more accurate hit spots". Every lever in every place, its neighbours in every place of theirs:
	// a look from her driver's eye at its knob, or at the middle of its shaft, takes it and nothing else.
	SIMTEST_SECTION("9. each lever is taken where it stands");
	for (const auto& [Kind, Rest] : Cabs)
	{
		std::vector<CabLever> List;
		if (!ReadLeversFile("Data/Vehicles/" + Kind + "/vehicle.json", List)) continue;
		auto ValuesOf = [](const CabLever& L) {
			std::vector<double> V;
			if (L.Control == ELever::Stick)
				for (int g = -1; g <= L.Forward; g++) V.push_back(g);
			else
				for (const auto& N : L.Notches) V.push_back(N.first);
			return V;
		};
		std::vector<const CabLever*> Live;
		for (const DeadIronSim::CabControl& C : Rest.Controls)
			if (const CabLever* L = FindLever(List, C.Id); L && !L->bSwitch && (L->Control == ELever::Notch || L->Control == ELever::Stick)) Live.push_back(L);
		int Looks = 0, Wrong = 0;
		std::string FirstWrong;
		for (const CabLever* L : Live)
			for (const CabLever* O : Live)
				for (double Lv : ValuesOf(*L))
					for (double Ov : ValuesOf(*O))
					{
						// Every lever but these two in its first place.
						CabSeat Seat = Rest;
						for (DeadIronSim::CabControl& C : Seat.Controls)
							if (const CabLever* Each = FindLever(List, C.Id); Each && std::find(Live.begin(), Live.end(), Each) != Live.end())
							{
								const double V = Each == L ? Lv : Each == O ? Ov : ValuesOf(*Each).front();
								LiveLever(C, C.At, *Each, PoseFor(*Each, V));
							}
						const DeadIronSim::CabControl* Mine = Seat.Find(L->Id);
						for (const V3& Aim : {Mine->At, (Mine->At + Mine->Base) * 0.5, Mine->Base + (Mine->At - Mine->Base) * 0.8})
						{
							const DeadIronSim::CabControl* Got = DeadIronSim::PickCabControl(Seat, Seat.Eye, (Aim - Seat.Eye).Normalized());
							Looks++;
							if (Got != Mine)
							{
								if (!Wrong++)
								{
									FirstWrong = L->Id + " at " + std::to_string(Lv) + " (" + O->Id + " at " + std::to_string(Ov) + "): took " + (Got ? Got->Id : std::string("nothing"));
									std::printf("    aim (%.3f %.3f %.3f) mine knob (%.3f %.3f %.3f) base (%.3f %.3f %.3f); got knob (%.3f %.3f %.3f) base (%.3f %.3f %.3f) eye (%.3f %.3f %.3f)\n", Aim.x, Aim.y, Aim.z, Mine->At.x, Mine->At.y, Mine->At.z, Mine->Base.x, Mine->Base.y, Mine->Base.z, Got ? Got->At.x : 0, Got ? Got->At.y : 0, Got ? Got->At.z : 0, Got ? Got->Base.x : 0, Got ? Got->Base.y : 0, Got ? Got->Base.z : 0, Seat.Eye.x, Seat.Eye.y, Seat.Eye.z);
								}
							}
						}
					}
		char What[400];
		std::snprintf(What, sizeof What, "%s: %d looks at her levers' knobs and shafts each take that lever (%d wrong; first %s)", Kind.c_str(), Looks, Wrong, FirstWrong.c_str());
		if (Looks) SIMTEST_CHECK(Wrong == 0, What);
	}

	return SimTest::Finish("dash_test");
}
