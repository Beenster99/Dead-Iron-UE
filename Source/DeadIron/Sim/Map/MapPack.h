// A MAP PACK: one folder that is everything a map is (Docs/Map.md "Map packs"). The Saddell estate is
// one (Data/Maps/Estate, shipped with the game); a map a player bakes is another (Saved/Maps/<id>, made
// by the map baker in the game). Every part of the game that reads a map's data (the ground, the
// water, the trees, the ground plants, the job director) reads it from the current map's pack, never
// from a fixed path, so a baked map plays exactly like the estate.
//
// The pack's map.json says what it is:
//   format   1
//   id       the folder's name: a-z, 0-9 and '-', 1 to 40 of them
//   name     what the menus show ("Saddell estate")
//   about    a line under it
//   level    the Unreal level that draws it: the estate's own (/Game/Maps/Estate), or the one level
//            every baked map is drawn in (/Game/Maps/Baked)
//   offered  true: in Host game's list of maps
//   baked    true: made by the map baker (drawn from the pack at load, not from cooked meshes)
//   seed     the procedural layer's seed (baked maps): every machine works from the same one
//   shorten  how far the real distances were squashed (1, 0.5, 0.333...)
//   extra    named files elsewhere in the project the map uses ("landmarks": ...), project-relative
//   credits  the data the map is made from, one line each
// Plain C++17.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;

struct MapPack
{
	static constexpr int Format = 1;
	// The level every baked map is drawn in.
	static constexpr const char* BakedLevel = "/Game/Maps/Baked";

	std::string Id;
	std::string Name;
	std::string About;
	std::string Level;
	bool Offered = false;
	bool Baked = false;
	uint32_t Seed = 0;
	double Shorten = 1.0;
	std::map<std::string, std::string> Extra;
	std::vector<std::string> Credits;

	// Reads Dir/map.json and checks the pack has what every map needs (Check).
	bool Load(const std::string& Dir, std::string* Error = nullptr);
	bool Read(const Json& J, std::string* Error = nullptr);
	// The named extra file (project-relative), or empty.
	std::string ExtraFile(const std::string& Key) const;

	// What every map's folder holds: the ground (estate_ground.json and Ground/g_*.bin) and what lies on
	// it (features.json). The trees (Trees/) and plants (Foliage/) are optional: a map without them is bare.
	static bool Check(const std::string& Dir, std::string* Error = nullptr);
	// The pack's fingerprint: 16 hex digits over every file in it but map.json (their paths, sorted, and
	// their bytes). Two machines with the same fingerprint have the same map.
	static std::string Fingerprint(const std::string& Dir);
	// A map id: a-z, 0-9 and '-', 1 to 40, not starting or ending with '-'.
	static bool ValidId(const std::string& Id);
	// An id made from a name ("My Grampians!" -> "my-grampians").
	static std::string IdFromName(const std::string& Name);
};
} // namespace DeadIronSim
