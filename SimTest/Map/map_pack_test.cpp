// Map packs (Source/DeadIron/Sim/Map/MapPack, Docs/Map.md "Map packs"). Run from the repository root (ctest does).
#include <filesystem>
#include <fstream>
#include <string>

#include "Map/MapPack.h"
#include "simtest.h"

using namespace DeadIronSim;
namespace fs = std::filesystem;

static void Write(const fs::path& P, const std::string& Text)
{
	fs::create_directories(P.parent_path());
	std::ofstream(P, std::ios::binary) << Text;
}

int main()
{
	std::string Err;

	SIMTEST_SECTION("The estate's pack");
	MapPack E;
	SIMTEST_CHECK(E.Load("Data/Maps/Estate", &Err), ("Data/Maps/Estate/map.json loads " + Err).c_str());
	SIMTEST_CHECK(E.Id == "estate", "its id is estate");
	SIMTEST_CHECK(E.Level == "/Game/Maps/Estate", "it is drawn in /Game/Maps/Estate");
	SIMTEST_CHECK(E.Offered && !E.Baked, "it is offered, and not baked");
	SIMTEST_CHECK(!E.Credits.empty(), "it credits its data");
	for (const char* K : {"landmarks", "posts", "jobs"})
	{
		const std::string F = E.ExtraFile(K);
		SIMTEST_CHECK(!F.empty() && fs::is_regular_file(F), ("its extra '" + std::string(K) + "' is there: " + F).c_str());
	}

	SIMTEST_SECTION("Every pack under Data/Maps");
	int Packs = 0;
	for (const auto& D : fs::directory_iterator("Data/Maps"))
	{
		if (!fs::is_regular_file(D.path() / "map.json")) continue;
		MapPack P;
		Err.clear();
		SIMTEST_CHECK(P.Load(D.path().generic_string(), &Err), (D.path().generic_string() + " loads " + Err).c_str());
		SIMTEST_CHECK(!P.Baked, "a shipped map is not a baked one (baked maps live in Saved/Maps)");
		++Packs;
	}
	SIMTEST_CHECK(Packs >= 1, "there is at least one map pack");

	SIMTEST_SECTION("Ids");
	SIMTEST_CHECK(MapPack::ValidId("estate") && MapPack::ValidId("my-grampians-2"), "plain ids are ids");
	SIMTEST_CHECK(!MapPack::ValidId("") && !MapPack::ValidId("-x") && !MapPack::ValidId("x-") && !MapPack::ValidId("A") &&
			!MapPack::ValidId("a b") && !MapPack::ValidId("../x") && !MapPack::ValidId(std::string(41, 'a')),
		"empty, edged with '-', capitals, spaces, paths and over 40 are not");
	SIMTEST_CHECK(MapPack::IdFromName("My Grampians!") == "my-grampians", "a name makes an id");
	SIMTEST_CHECK(MapPack::IdFromName("  ") == "map", "a name with nothing in it makes 'map'");
	SIMTEST_CHECK(MapPack::ValidId(MapPack::IdFromName(std::string(80, 'Q') + " hill")), "a long name makes a valid id");

	SIMTEST_SECTION("Reading map.json");
	const fs::path Tmp = fs::temp_directory_path() / "di_map_pack_test";
	fs::remove_all(Tmp);
	const fs::path Dir = Tmp / "my-hill";
	Write(Dir / "estate_ground.json", "{}");
	Write(Dir / "features.json", "{}");
	Write(Dir / "Ground" / "g_0_0.bin", "DIG2");
	Write(Dir / "map.json", R"({"format":1,"id":"my-hill","name":"My hill","level":"/Game/Maps/Baked","baked":true,"offered":true,"seed":1234,"shorten":0.5})");
	MapPack B;
	SIMTEST_CHECK(B.Load(Dir.generic_string(), &Err), ("a baked pack loads " + Err).c_str());
	SIMTEST_CHECK(B.Baked && B.Seed == 1234 && B.Shorten == 0.5, "its seed and shortening are read");
	SIMTEST_CHECK(B.ExtraFile("landmarks").empty(), "a map with no extras has none");
	Write(Dir / "map.json", R"({"format":1,"id":"other","name":"My hill","level":"/Game/Maps/Baked","baked":true})");
	SIMTEST_CHECK(!B.Load(Dir.generic_string(), &Err), "an id that isn't its folder's name is refused");
	Write(Dir / "map.json", R"({"format":1,"id":"my-hill","name":"My hill","level":"/Game/Maps/Estate","baked":true})");
	SIMTEST_CHECK(!B.Load(Dir.generic_string(), &Err), "a baked map not drawn in the baked level is refused");
	Write(Dir / "map.json", R"({"format":9,"id":"my-hill","name":"My hill","level":"/Game/Maps/Baked","baked":true})");
	SIMTEST_CHECK(!B.Load(Dir.generic_string(), &Err), "a newer format is refused");
	Write(Dir / "map.json", R"({"format":1,"id":"my-hill","name":"My hill","level":"/Game/Maps/Baked","baked":true})");
	fs::remove(Dir / "features.json");
	SIMTEST_CHECK(!B.Load(Dir.generic_string(), &Err), "a pack with no features.json is refused");
	Write(Dir / "features.json", "{}");

	SIMTEST_SECTION("Fingerprint");
	const std::string F0 = MapPack::Fingerprint(Dir.generic_string());
	SIMTEST_CHECK(F0.size() == 16, "16 hex digits");
	SIMTEST_CHECK(MapPack::Fingerprint(Dir.generic_string()) == F0, "the same pack, the same fingerprint");
	Write(Dir / "map.json", R"({"format":1,"id":"my-hill","name":"Renamed","level":"/Game/Maps/Baked","baked":true})");
	SIMTEST_CHECK(MapPack::Fingerprint(Dir.generic_string()) == F0, "map.json isn't in it");
	const fs::path Copy = Tmp / "copy" / "my-hill";
	fs::create_directories(Copy.parent_path());
	fs::copy(Dir, Copy, fs::copy_options::recursive);
	SIMTEST_CHECK(MapPack::Fingerprint(Copy.generic_string()) == F0, "a copy elsewhere has the same fingerprint");
	Write(Copy / "Ground" / "g_0_0.bin", "DIG3");
	SIMTEST_CHECK(MapPack::Fingerprint(Copy.generic_string()) != F0, "one byte changed, a different fingerprint");
	Write(Copy / "Ground" / "g_0_0.bin", "DIG2");
	fs::rename(Copy / "features.json", Copy / "features2.json");
	SIMTEST_CHECK(MapPack::Fingerprint(Copy.generic_string()) != F0, "a file renamed, a different fingerprint");
	fs::remove_all(Tmp);

	return SimTest::Finish("map_pack_test");
}
