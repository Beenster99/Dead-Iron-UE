// A pack the map baker made (Tools/mapbaker/test_bake.py --keep), read by the game's own readers: map.json
// as a baked map, its ground loaded and keeping the ground contract, the yard level, a fingerprint.
// CI's mapbaker job builds and runs this; by hand: baked_pack_check <pack folder>.
#include <cmath>
#include <cstdio>
#include <string>

#include "Map/EstateGround.h"
#include "Map/MapPack.h"
#include "simtest.h"

using namespace DeadIronSim;

int main(int argc, char** argv)
{
	if (argc < 2) { std::printf("usage: baked_pack_check <pack folder>\n"); return 2; }
	const std::string Dir = argv[1];
	std::string Err;
	SIMTEST_SECTION("map.json");
	MapPack P;
	const bool PackOk = P.Load(Dir, &Err);
	SIMTEST_CHECK(PackOk, ("the pack's map.json reads " + Err).c_str());
	if (!PackOk) return SimTest::Finish("baked_pack_check");
	SIMTEST_CHECK(P.Baked && P.Level == MapPack::BakedLevel, "a baked map, drawn in the baked level");
	SIMTEST_CHECK(MapPack::Check(Dir, &Err), ("the pack has what a map needs " + Err).c_str());
	const std::string Fp = MapPack::Fingerprint(Dir);
	SIMTEST_CHECK(Fp.size() == 16 && Fp == MapPack::Fingerprint(Dir), "a steady fingerprint");
	std::printf("  %s '%s', fingerprint %s\n", P.Id.c_str(), P.Name.c_str(), Fp.c_str());

	SIMTEST_SECTION("The ground");
	FEstateGround G;
	const bool Ok = G.Load(Dir, &Err);
	SIMTEST_CHECK(Ok, ("the ground loads " + Err).c_str());
	if (!Ok) return SimTest::Finish("baked_pack_check");
	SIMTEST_CHECK(G.Nx == 2001 && G.Nz == 2001 && G.Cell() == 2.0, "4 km on the 2 m grid");
	double Lo = 1e9, Hi = -1e9;
	bool Finite = true;
	for (int J = 0; J < G.Nz; J += 7)
		for (int I = 0; I < G.Nx; I += 7)
		{
			const double H = G.At(I, J);
			Finite = Finite && std::isfinite(H);
			Lo = std::min(Lo, H), Hi = std::max(Hi, H);
		}
	SIMTEST_CHECK(Finite && Hi - Lo > 50 && Hi - Lo < 1000, "real heights everywhere, a hillside's worth");
	FEstateSurvey Survey(G);
	const double X = G.X0 + 1000 * 2.0, Z = G.Z0 + 1000 * 2.0;
	SIMTEST_NEAR(Survey.Height(X, Z), G.At(1000, 1000), 1e-9, "the survey is the ground (the ground contract)");
	return SimTest::Finish("baked_pack_check");
}
