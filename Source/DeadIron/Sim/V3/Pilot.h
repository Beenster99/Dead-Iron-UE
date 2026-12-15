// V3 VEHICLES (Docs/V3.md): the research-led pilot trucks. A V3 truck is an existing kind (its meshes, physics,
// parts, prices and workshop all its base kind's) with a variant name on it, and two switches from
// Data/V3/pilot.json: "mech" (the V3 mechanical layer) and "audio" (the V3 engine sound). With both off it
// drives and sounds exactly as its base kind, so the base kind stays the A/B baseline. Plain C++17, no Unreal.
#pragma once

#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronV3
{
struct Variant
{
	std::string Id;       // "v3": what a truck carries (ADITruck::Variant, TruckState::Variant)
	std::string Kind;     // its base kind: "surveyor"
	std::string Offer;    // its line on the shed's order board: "surveyor3"
	std::string Name;     // "Carrick Surveyor III: about..." (the board splits it like index.json's names)
	bool bMech = false;   // the V3 mechanical layer on
	bool bAudio = false;  // the V3 engine sound on
	// (15 Dec 2026, the person: "the original Surveyor can be removed from the game and the Carrick Surveyor 3
	// remain") It IS its base kind now: every truck of that kind carries it (ordered, found, a wreck, a career
	// fleet's, an old save's), and the board shows one line, the base kind's, under the variant's name.
	bool bOnly = false;
};

// Every variant in Data/V3/pilot.json ({"variants": {"<id>": {kind, offer, name, mech, audio}}}), in id order.
// A variant missing its kind or offer is left out (and named in Bad, if given).
std::vector<Variant> ReadVariants(const DeadIronSim::Json& Pilot, std::vector<std::string>* Bad = nullptr);
const Variant* FindById(const std::vector<Variant>& All, const std::string& Id);
const Variant* FindByOffer(const std::vector<Variant>& All, const std::string& Offer);
// The variant every truck of Kind carries ("only": it replaced its base kind), or null.
const Variant* OnlyFor(const std::vector<Variant>& All, const std::string& Kind);
} // namespace DeadIronV3
