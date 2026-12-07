// SURVEYING A WRECK (Docs/Wreck.md "Surveying"), plain C++17 with no Unreal types. With the clipboard in
// hand, a left click on one of a wreck's parts surveys it: how it is (its rust, holes, dents, bends and
// dirt, and for a working part its wear and faults), graded from "Do nothing" to "Full restoration", and
// what it is worth in that state as a low-to-high range (a share of its price new in the parts book). The
// whole wreck's range adds up every part: surveyed parts by their grade's range, the rest by the widest
// range (anything from scrap to sound), so the range narrows as more is surveyed. Once enough is known it
// says whether it is worth taking home whole or stripping for its best parts. Numbers: Data/Wreck/wreck.json
// "survey".
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronSurvey
{
enum class Grade : uint8_t
{
	DoNothing,
	CleanUp,
	Repair,
	Rebuild,
	FullRestoration,
	Count
};
const char* GradeName(Grade G);   // "Do nothing" .. "Full restoration"
const char* GradeWork(Grade G);   // what it takes, a few words
bool GradeByName(const std::string& Name, Grade& Out);

struct Tuning
{
	// A part's score (0 sound .. 1 past saving) cut into grades: under Cuts[0] do nothing, ... over Cuts[3]
	// a full restoration.
	double Cuts[4] = {0.12, 0.32, 0.55, 0.8};
	// What it is worth in each grade, low and high, as a share of its price new.
	double Band[int(Grade::Count)][2] = {{0.40, 0.55}, {0.28, 0.42}, {0.16, 0.30}, {0.07, 0.18}, {0.02, 0.08}};
	// A part not yet surveyed: anything from the worst to the best.
	double Unknown[2] = {0.02, 0.55};
	// What counts toward the score: all rust, rusted right through, badly bent, dents (DentsFull m deep in
	// all), all grime; a working part's wear and each fault on it.
	double Rust = 0.5, Holes = 0.9, Bend = 0.8, Dent = 0.5, DentsFull = 0.3, Grime = 0.08, Wear = 0.85, Fault = 0.35;
	double HandMost = 150;    // kg: the best parts to carry home are under this (heavier: the crane)
	int Best = 3;             // how many best parts the advice names
	double StripShare = 0.55; // the best parts this share of the surveyed worth: strip it, don't take it whole
	double EnoughShare = 0.35; // the advice (and the contract's "surveyed") waits until this share of its parts are surveyed
	double MinKg = 5;         // only parts this heavy or more are surveyed (not every washer and fuse)

	void Read(const DeadIronSim::Json& J);
};

// One part as a surveyor sees it.
struct PartLook
{
	std::string Id, Label;
	double Rust = 0, Holes = 0, Bend = 0, Grime = 0;
	double DentDepth = 0;     // its dents' depths added up (m)
	double Wear = 0;          // a working part's wear (0..1), from the truck sim
	int Faults = 0;           // faults on it now
	double Mass = 0;          // kg
	int New = 0;              // its price new (pounds)
};

double Score(const PartLook& P, const Tuning& T);
Grade GradeOf(const PartLook& P, const Tuning& T);

struct Range
{
	int Low = 0, High = 0;
};
Range Worth(const PartLook& P, Grade G, const Tuning& T);
Range Unknown(const PartLook& P, const Tuning& T);

struct Summary
{
	int Parts = 0, Surveyed = 0, Off = 0;   // Off: parts missing from it or lying apart (not on it to survey)
	Range Total;                            // the whole wreck as it stands: surveyed and not
	Range Known;                            // the surveyed parts alone
	std::vector<std::string> Best;          // the best surveyed parts a person can carry, best first (labels)
	bool bAdvice = false;                   // enough is surveyed to say
	bool bStrip = false;                    // strip it for those (else take it home whole)
};
// Parts: every part on it now. Done: the grades given (by part id; parts no longer on it are passed over).
Summary Sum(const std::vector<PartLook>& Parts, const std::map<std::string, Grade>& Done, int Off, const Tuning& T);

// "1,900"
std::string Pounds(int N);
// "Driver's door: Repair (filler, welding or straightening, then paint). Worth 40 to 90 pounds."
std::string PartLine(const PartLook& P, Grade G, const Tuning& T);
// "Surveyed 12 of 48 parts (3 missing or lying apart). The wreck: 600 to 1,900 pounds. Strip it: ..."
std::string SummaryLine(const Summary& S);
// Short, for the CB's job list: "12/48 surveyed, 600 to 1,900 pounds".
std::string ShortLine(const Summary& S);
} // namespace DeadIronSurvey
