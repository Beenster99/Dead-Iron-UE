// A map sent to a friend (Sim/Map/MapTransfer, map baker M4): a pack folder packed and unpacked is the same
// map (its fingerprint), and a blob that is short, padded or names a path outside the folder is refused
// with nothing written outside.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include "Map/MapPack.h"
#include "Map/MapTransfer.h"
#include "simtest.h"

using namespace DeadIronSim;
namespace fs = std::filesystem;

static void Write(const fs::path& P, const std::string& S)
{
	fs::create_directories(P.parent_path());
	std::ofstream(P, std::ios::binary) << S;
}

int main()
{
	const fs::path Tmp = fs::temp_directory_path() / "di_map_transfer_test";
	fs::remove_all(Tmp);
	const fs::path Src = Tmp / "src" / "my-hill";
	Write(Src / "map.json", R"({"format":1,"id":"my-hill","name":"My hill","level":"/Game/Maps/Baked","baked":true,"offered":true})");
	Write(Src / "estate_ground.json", "{}");
	Write(Src / "features.json", "{}");
	std::string Big(300000, '\0');
	for (size_t I = 0; I < Big.size(); ++I) Big[I] = char((I * 2654435761u) >> 13);
	Write(Src / "Ground" / "g_0_0.bin", Big);
	Write(Src / "Trees" / "t_0_0.bin", "trees");

	SIMTEST_SECTION("Round trip");
	std::string Err;
	const std::vector<uint8_t> Blob = PackMapFolder(Src.string(), &Err);
	SIMTEST_CHECK(Blob.size() > Big.size(), ("packed " + Err).c_str());
	const fs::path Dst = Tmp / "dst" / "my-hill";
	SIMTEST_CHECK(UnpackMapFolder(Blob.data(), Blob.size(), Dst.string(), &Err), ("unpacked " + Err).c_str());
	SIMTEST_CHECK(MapPack::Fingerprint(Src.string()) == MapPack::Fingerprint(Dst.string()), "the same map (fingerprint)");
	MapPack P;
	SIMTEST_CHECK(P.Load(Dst.string(), &Err) && P.Baked, ("its map.json reads " + Err).c_str());

	SIMTEST_SECTION("Refused");
	SIMTEST_CHECK(!SafeMapPath("../x") && !SafeMapPath("/etc/x") && !SafeMapPath("a/../../x") && !SafeMapPath("C:/x") &&
					  !SafeMapPath("a\\b") && !SafeMapPath("a//b") && !SafeMapPath("./a") && SafeMapPath("Ground/g_0_0.bin"),
		"only plain paths inside the folder");
	{
		std::vector<uint8_t> Short(Blob.begin(), Blob.begin() + Blob.size() / 2);
		SIMTEST_CHECK(!UnpackMapFolder(Short.data(), Short.size(), (Tmp / "short").string(), &Err), "a blob cut short");
		std::vector<uint8_t> Long = Blob;
		Long.push_back(0);
		SIMTEST_CHECK(!UnpackMapFolder(Long.data(), Long.size(), (Tmp / "long").string(), &Err), "a blob with extra bytes");
	}
	{
		// One good file, then one escaping the folder: refused before anything is written.
		std::vector<uint8_t> Evil = {'D', 'I', 'M', 'X', 2, 0, 0, 0};
		auto Add = [&Evil](const std::string& Rel, const std::string& Body) {
			Evil.push_back(uint8_t(Rel.size())), Evil.push_back(0);
			Evil.insert(Evil.end(), Rel.begin(), Rel.end());
			for (int I = 0; I < 8; ++I) Evil.push_back(uint8_t((Body.size() >> (8 * I)) & 0xff));
			Evil.insert(Evil.end(), Body.begin(), Body.end());
		};
		Add("map.json", "{}");
		Add("../escaped.txt", "x");
		const fs::path Into = Tmp / "evil" / "inside";
		SIMTEST_CHECK(!UnpackMapFolder(Evil.data(), Evil.size(), Into.string(), &Err), "a path out of the folder");
		SIMTEST_CHECK(!fs::exists(Tmp / "evil" / "escaped.txt") && !fs::exists(Into / "map.json"), "and nothing written at all");
	}
	fs::remove_all(Tmp);
	return SimTest::Finish("map_transfer_test");
}
