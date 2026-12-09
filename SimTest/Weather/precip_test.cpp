// The falling rain and snow's plain parts (Sim/Weather/Precip, Docs/Weather.md "Rain and snow"): the
// cover picture, the looks from drizzle to a blizzard, the gusts.
#include "Weather/Precip.h"

#include <cmath>
#include <cstdio>

using namespace DeadIronSim;

static int Fails = 0;
static void Check(bool Ok, const char* What)
{
	std::printf("%s  %s\n", Ok ? "ok  " : "FAIL", What);
	if (!Ok) ++Fails;
}

int main()
{
	// --- The cover picture ---
	FCoverGrid G(16, 50.0);
	G.Centre(0, 0);
	Check(G.StopZ(10.0, 10.0) == FCoverGrid::Open, "a cell never looked at is open");
	std::vector<std::pair<int, int>> Next;
	G.Next(1, 4, Next);
	Check(Next.size() == 1 && Next[0].first == 0 && Next[0].second == 0, "the camera's own cell is looked at first");
	G.Next(9, 4, Next);
	bool Ring = Next.size() == 9;
	for (auto& C : Next) Ring = Ring && std::abs(C.first) <= 1 && std::abs(C.second) <= 1;
	Check(Ring, "then the cells round it, nearest first");
	// A roof 4 m up over cells 2..5, the ground at 0 elsewhere: fill the whole window.
	for (int K = 0; K < 40; ++K)
	{
		G.Next(64, 2, Next);
		for (auto& C : Next) G.Set(C.first, C.second, (C.first >= 2 && C.first <= 5) ? 400.0f : 0.0f);
	}
	Check(G.StopZ(3 * 50.0 + 10.0, 20.0) == 400.0f && G.StopZ(-30.0, -30.0) == 0.0f, "the roof and the ground each stop the rain at their height");
	Check(G.Dirty(), "a change is waiting to go to the texture");
	G.Taken();
	G.Set(3, 0, 400.0f);
	Check(!G.Dirty(), "the same again sends nothing");
	// A burn's surface in cell (-2, 0): the drop rings there, nowhere else.
	G.Set(-2, 0, -20.0f, true);
	Check(G.Dirty() && G.WaterAt(-2 * 50.0 + 10.0, 10.0) && !G.WaterAt(-30.0, -30.0) && !G.WaterAt(3 * 50.0 + 10.0, 20.0),
		"water's surface is marked as water, the ground and the roof aren't");
	G.Taken();
	G.Set(-2, 0, -20.0f, false);
	Check(G.Dirty() && !G.WaterAt(-2 * 50.0 + 10.0, 10.0), "water gone (dried up) is sent again");
	G.Set(-2, 0, 0.0f);
	G.Taken();
	std::vector<FCoverGrid::FEdge> E;
	G.Edges(100.0f, 7, E);
	bool AtEaves = !E.empty();
	for (auto& Ed : E) AtEaves = AtEaves && (Ed.Cx == 2 || Ed.Cx == 5) && std::fabs(Ed.Fall - 400.0f) < 0.1f;
	Check(AtEaves, "water runs off at the roof's two edges, a 4 m fall");
	// The texel a point is kept in is the one the material reads: floor(x / cell) mod N.
	const int S = G.SlotOf(FCoverGrid::CellOf(3 * 50.0 + 10.0, 50.0));
	Check(G.Texels()[(size_t)G.SlotOf(0) * 16 + S] == 400.0f, "the texture holds the roof where the material looks for it");
	// Moving off: cells that leave the window are let go (open), new ones wait to be looked at.
	G.Centre(20, 0);
	Check(G.StopZ(3 * 50.0 + 10.0, 20.0) == FCoverGrid::Open && !G.Known(20, 0), "moving away forgets what is out of the window");
	bool AnyOld = false;
	for (float Z : G.Texels()) AnyOld = AnyOld || Z == 400.0f;
	for (uint8_t W : G.WaterTexels()) AnyOld = AnyOld || W != 0;
	Check(!AnyOld, "no far cell's cover is left in a near cell's slot");
	G.Centre(-1000000, 1000000);
	G.Next(1, 2, Next);
	Check(Next.size() == 1 && Next[0].first == -1000000 && G.SlotOf(-1000000) >= 0, "far from the origin, negative cells wrap into the texture");

	// --- The looks ---
	const FPrecipLook Dry = PrecipLook(0.0, 0.0, 10.0);
	const FPrecipLook Drizzle = PrecipLook(0.3, 0.0, 10.0);
	const FPrecipLook Steady = PrecipLook(1.5, 0.0, 10.0);
	const FPrecipLook Heavy = PrecipLook(6.0, 0.0, 10.0);
	const FPrecipLook Storm = PrecipLook(9.0, 0.0, 10.0);
	Check(Dry.Near == 0.0 && Dry.Far == 0.0, "nothing falls in the dry");
	Check(Drizzle.Near < Steady.Near && Steady.Near < Heavy.Near && Heavy.Near <= Storm.Near && Storm.Near == 1.0, "more drops the harder it rains");
	Check(Drizzle.Far < 0.01 && Heavy.Far > 0.95, "drizzle has no far sheets, a downpour fades into the distance");
	Check(Drizzle.Fall < Heavy.Fall && Drizzle.Alpha < Heavy.Alpha, "drizzle falls slower and fainter");
	Check(Steady.Mist == 0.0 && Storm.Mist > 0.9, "the mist rises only in heavy rain");
	const FPrecipLook Snow = PrecipLook(0.0, 2.0, -2.0);
	Check(Snow.Snow == 1.0 && Snow.Fall < 150.0 && Snow.Stretch < 0.01 && Snow.Swirl > 10.0 && Snow.Splash == 0.0, "snow drifts down slowly as flakes, no splashes");
	const FPrecipLook Sleet = PrecipLook(1.0, 1.0, 1.5);
	Check(Sleet.Snow > 0.4 && Sleet.Snow < 0.6 && Sleet.Fall > Snow.Fall && Sleet.Fall < Steady.Fall, "sleet is between");
	Check(SnowShare(-1.0) == 1.0 && SnowShare(4.0) == 0.0 && SnowShare(1.5) > 0.3 && SnowShare(1.5) < 0.7, "snow at or under freezing, sleet just above, rain over 2.5 C");

	// --- Gusts ---
	double Lo = 1.0, Hi = 0.0, Calm = 0.0;
	for (int T = 0; T < 600; ++T)
	{
		const double Gu = GustAt(T * 0.5, 12.0, 22.0);
		Lo = std::fmin(Lo, Gu);
		Hi = std::fmax(Hi, Gu);
		Calm = std::fmax(Calm, GustAt(T * 0.5, 2.0, 2.0));
	}
	Check(Lo < 0.1 && Hi > 0.5 && Hi <= 1.0, "a gale gusts and lulls");
	Check(Calm == 0.0, "no gusts in still air");
	Check(GustAt(37.25, 12.0, 22.0) == GustAt(37.25, 12.0, 22.0), "the same gust on every machine");

	std::printf("%s (%d failed)\n", Fails ? "FAILED" : "PASSED", Fails);
	return Fails ? 1 : 0;
}
