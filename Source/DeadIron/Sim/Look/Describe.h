// What the thing you are looking at is, said in the prompt box (the person, 30 Nov 2026: "when i roll my
// mouse over an object its should be described to me in the tooltip section"). Plain C++17, no Unreal
// types: Look/DILookDescriber finds what is looked at and says it; SimTest/Look checks every prop, tool,
// supply, truck and part has a name and a short description. Docs/Look.md.
//
// Data/Look/look.json holds the words, keyed "prop:<shed prop>", "kit:<item id>", "kind:<vehicle kind>",
// "class:<actor class>". A truck's part is said from her parts register: its own label, and how it comes off.
#pragma once

#include <map>
#include <string>

namespace DeadIronSim
{
struct Json;
}
namespace DeadIronWorkshop
{
struct Place;
}

namespace DeadIronDescribe
{
struct Thing
{
	std::string Name;   // "Axle stand"
	std::string About;  // one short sentence: what it is, what it is for
};

struct Book
{
	std::map<std::string, Thing> Things;
	bool Read(const DeadIronSim::Json& J);
	const Thing* Find(const std::string& Key) const;
};
bool ReadBookFile(const std::string& Path, Book& Out, std::string* Error = nullptr);

// The longest a description may be (characters), to sit on one line of the box.
constexpr size_t MostAbout = 96;

// An id as words: "metal_jerrycan_green" -> "Metal jerrycan green", "engineOil" -> "Engine oil".
std::string Humanise(const std::string& Id);
// A longer text's first sentence, cut at a word to Most characters (an upgrade's "gives").
std::string FirstSentence(const std::string& Text, size_t Most = MostAbout);
// A truck's part: its label, and how it comes off (on KindName, "the Ranger").
Thing OfPart(const DeadIronWorkshop::Place& P, const std::string& KindName);
// The line in the box: "Name: about" (or the name alone).
std::string Line(const Thing& T);
} // namespace DeadIronDescribe
