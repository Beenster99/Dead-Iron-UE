// Vehicle upgrades stage V6: the build sheet (Sim/VehicleUpgrades/BuildSheet, Docs/VehicleUpgrades.md
// "Balance and paths"). Every upgrade says in words what it does, every tuning number an upgrade edits is
// in the sheet's table, and a sheet reads a truck's state: sound, worn (its share), or doing nothing for
// want of another upgrade.
#include <cmath>
#include <cstdio>
#include <string>

#include "simtest.h"
#include "VehicleUpgrades/BuildSheet.h"
#include "VehicleUpgrades/VehicleUpgrades.h"

using namespace DeadIronVehicleUpgrades;

static bool Has(const std::vector<std::string>& V, const std::string& Bit)
{
	for (const std::string& S : V)
		if (S.find(Bit) != std::string::npos) return true;
	return false;
}

int main()
{
	std::string Err;
	Book B;
	SIMTEST_CHECK(B.LoadFile("Data/VehicleUpgrades/upgrades.json", &Err), ("the upgrades read " + Err).c_str());

	int Silent = 0;
	for (const Upgrade& U : B.List)
	{
		const std::vector<std::string> W = DoesWords(U);
		if (W.empty()) { ++Silent; std::printf("  %s says nothing on the build sheet\n", U.Id.c_str()); }
		for (const Edit& E : U.Edits)
			if (!KnowsPath(E.Path))
			{
				++Silent;
				std::printf("  %s: %s has no words\n", U.Id.c_str(), E.Path.c_str());
			}
	}
	SIMTEST_CHECK(Silent == 0, "every upgrade, and each tuning number it changes, reads on the build sheet");

	const Upgrade* Springs = B.Find("helperSprings");
	SIMTEST_CHECK(Springs && Has(DoesWords(*Springs), "rear springs") && Has(DoesWords(*Springs), "% stiffer"),
				  "helper springs read as stiffer rear springs");

	const Sheet Empty = BuildSheet(B, {}, 600);
	SIMTEST_CHECK(Empty.Lines.empty() && Empty.Heading().find("Nothing fitted") != std::string::npos, "a bare truck's sheet says nothing is fitted");

	const Sheet S = BuildSheet(B, {{"helperSprings", 1.0}, {"airHorns", 1.0}, {"spotLamps", 0.6}}, 600);
	SIMTEST_CHECK(S.Lines.size() == 3, "three upgrades, three lines");
	bool bSound = false, bWorn = false, bIdle = false;
	double Kg = 0;
	for (const SheetLine& L : S.Lines)
	{
		std::printf("  %s (%s): %s\n", L.Label.c_str(), L.State.c_str(), L.Does.empty() ? "" : L.Does[0].c_str());
		Kg += L.Kg;
		if (L.Id == "helperSprings") bSound = L.State == "sound";
		if (L.Id == "spotLamps") bWorn = L.State.find("60 %") != std::string::npos;
		if (L.Id == "airHorns") bIdle = L.State.find("does nothing") != std::string::npos && L.State.find("compressor") != std::string::npos;
	}
	SIMTEST_CHECK(bSound, "sound springs read sound");
	SIMTEST_CHECK(bWorn, "worn lamps read as giving 60 % of it");
	SIMTEST_CHECK(bIdle, "air horns without a compressor do nothing and say why");
	SIMTEST_CHECK(std::abs(S.UsedKg - Kg) < 0.01 && S.Heading().find("of the 600 kg") != std::string::npos, "the heading weighs what is fitted against her allowance");
	std::printf("  %s\n", S.Heading().c_str());

	const Sheet Fixed = BuildSheet(B, {{"airHorns", 1.0}, {"compressor", 1.0}}, 600);
	bool bHorns = false;
	for (const SheetLine& L : Fixed.Lines)
		if (L.Id == "airHorns") bHorns = L.State == "sound";
	SIMTEST_CHECK(bHorns, "with a compressor fitted the air horns are sound");
	return SimTest::Finish("build_sheet_test");
}
