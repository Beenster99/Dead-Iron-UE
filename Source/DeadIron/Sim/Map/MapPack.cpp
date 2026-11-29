#include "Map/MapPack.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "Vehicle/SimJson.h"

namespace DeadIronSim
{
namespace
{
bool Fail(std::string* Error, const std::string& What)
{
	if (Error) *Error = What;
	return false;
}
} // namespace

bool MapPack::Read(const Json& J, std::string* Error)
{
	if (!J.IsObject()) return Fail(Error, "map.json is not an object");
	const int F = int(J.Num("format", 0));
	if (F < 1 || F > Format) return Fail(Error, "map.json format " + std::to_string(F) + " is not one this game reads");
	Id = J.Str("id");
	Name = J.Str("name");
	About = J.Str("about");
	Level = J.Str("level");
	Offered = J.Bool("offered");
	Baked = J.Bool("baked");
	Seed = uint32_t(J.Num("seed", 0));
	Shorten = J.Num("shorten", 1.0);
	Extra.clear();
	if (const Json* E = J.Get("extra"))
		for (const auto& KV : E->O) Extra[KV.first] = KV.second.S;
	Credits.clear();
	if (const Json* C = J.Get("credits"))
		for (const Json& L : C->A) Credits.push_back(L.S);
	if (!ValidId(Id)) return Fail(Error, "map.json id '" + Id + "' is not a map id");
	if (Name.empty()) return Fail(Error, "map.json has no name");
	if (Level.rfind("/Game/", 0) != 0) return Fail(Error, "map.json level '" + Level + "' is not a /Game level");
	if (Baked && Level != BakedLevel) return Fail(Error, std::string("a baked map is drawn in ") + BakedLevel);
	if (!(Shorten > 0.05 && Shorten <= 1.0)) return Fail(Error, "map.json shorten is not in (0.05, 1]");
	return true;
}

bool MapPack::Load(const std::string& Dir, std::string* Error)
{
	Json J;
	std::string E;
	if (!Json::ParseFile(Dir + "/map.json", J, &E)) return Fail(Error, Dir + "/map.json: " + E);
	if (!Read(J, Error)) return false;
	const std::string Folder = std::filesystem::path(Dir).filename().string();
	if (!Folder.empty() && Folder != Id)
	{
		// The estate's folder is "Estate", its id "estate": compare without case.
		std::string Low = Folder;
		std::transform(Low.begin(), Low.end(), Low.begin(), [](unsigned char C) { return char(std::tolower(C)); });
		if (Low != Id) return Fail(Error, "map.json id '" + Id + "' is not its folder's name '" + Folder + "'");
	}
	return Check(Dir, Error);
}

std::string MapPack::ExtraFile(const std::string& Key) const
{
	const auto It = Extra.find(Key);
	return It == Extra.end() ? std::string() : It->second;
}

bool MapPack::Check(const std::string& Dir, std::string* Error)
{
	namespace fs = std::filesystem;
	std::error_code Ec;
	if (!fs::is_regular_file(fs::path(Dir) / "estate_ground.json", Ec)) return Fail(Error, Dir + " has no estate_ground.json");
	if (!fs::is_regular_file(fs::path(Dir) / "features.json", Ec)) return Fail(Error, Dir + " has no features.json");
	if (!fs::is_regular_file(fs::path(Dir) / "Ground" / "g_0_0.bin", Ec)) return Fail(Error, Dir + " has no Ground/g_0_0.bin");
	return true;
}

std::string MapPack::Fingerprint(const std::string& Dir)
{
	namespace fs = std::filesystem;
	std::vector<std::string> Files;
	std::error_code Ec;
	const fs::path Root(Dir);
	for (fs::recursive_directory_iterator It(Root, Ec), End; !Ec && It != End; It.increment(Ec))
	{
		if (!It->is_regular_file(Ec)) continue;
		std::string Rel = fs::relative(It->path(), Root, Ec).generic_string();
		if (Rel == "map.json") continue;
		Files.push_back(Rel);
	}
	std::sort(Files.begin(), Files.end());
	// FNV-1a, 64 bit: each path, a 0, its size, its bytes.
	uint64_t H = 1469598103934665603ull;
	auto Mix = [&H](const unsigned char* P, size_t N) {
		for (size_t I = 0; I < N; ++I)
		{
			H ^= P[I];
			H *= 1099511628211ull;
		}
	};
	std::vector<unsigned char> Buf(1 << 16);
	for (const std::string& Rel : Files)
	{
		Mix(reinterpret_cast<const unsigned char*>(Rel.c_str()), Rel.size() + 1);
		std::ifstream In(Root / Rel, std::ios::binary);
		uint64_t Size = 0;
		while (In)
		{
			In.read(reinterpret_cast<char*>(Buf.data()), std::streamsize(Buf.size()));
			const size_t Got = size_t(In.gcount());
			if (!Got) break;
			Mix(Buf.data(), Got);
			Size += Got;
		}
		Mix(reinterpret_cast<const unsigned char*>(&Size), sizeof(Size));
	}
	char Out[17];
	std::snprintf(Out, sizeof(Out), "%016llx", static_cast<unsigned long long>(H));
	return Out;
}

bool MapPack::ValidId(const std::string& Id)
{
	if (Id.empty() || Id.size() > 40 || Id.front() == '-' || Id.back() == '-') return false;
	for (char C : Id)
		if (!((C >= 'a' && C <= 'z') || (C >= '0' && C <= '9') || C == '-')) return false;
	return true;
}

std::string MapPack::IdFromName(const std::string& Name)
{
	std::string Out;
	for (char C : Name)
	{
		if (C >= 'A' && C <= 'Z') C = char(C - 'A' + 'a');
		if ((C >= 'a' && C <= 'z') || (C >= '0' && C <= '9')) Out += C;
		else if (!Out.empty() && Out.back() != '-') Out += '-';
		if (Out.size() >= 40) break;
	}
	while (!Out.empty() && Out.back() == '-') Out.pop_back();
	return Out.empty() ? std::string("map") : Out;
}
} // namespace DeadIronSim
