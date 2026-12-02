// THE MAP BAKER'S PROGRESS (map baker, Docs/MapBaker.md "Baking"): what the Make a Map page shows while a
// bake runs, read from bake.py's lines. Plain C++17 (SimTest bake_progress_test), shared with the game
// (MapBaker/DIMapBakeJob reads the lines, UI/DIMenus draws the bars).
//
// bake.py says, once at the start:   BAKE STEPS Finding the place|OpenStreetMap|Heights|...
// then, whenever anything happens:   BAKE 34.0 [3/9 48] Heights: LiDAR tile 5 of 12 (0:41)
// and at the end:                    BAKE DONE <folder>   or   BAKE FAILED <why>
// (an older baker's plain "BAKE 40 survey tile 2 of 3" still reads: the whole bake's percent and words.)
//
// From those: the whole bake's bar, and one bar per stage (done ones full, this one partly, the rest
// empty), each with its name and percent. The bars never go back: a line that says less than was already
// shown (a step's own percentage starting again) doesn't move a bar backwards.
//
// The screen's layout is fixed while a bake runs (BakeScreen below): the same rows at the same heights from
// the first line to the last, so nothing is remade or moves while the numbers change.
#pragma once

#include <string>
#include <vector>

namespace DeadIronSim
{
struct FBakeStage
{
	std::string Name;
	float Frac = 0.f;		// 0 to 1
	enum class EState { ToCome, Now, Done } State = EState::ToCome;
};

struct FBakeProgress
{
	float Percent = 0.f;			// the whole bake, 0 to 100
	int Step = 0, Steps = 0;		// this stage, 1-based, of how many (0: not said)
	float StepPercent = 0.f;		// how far through this stage
	std::string StepName, Detail;	// "Heights", "LiDAR tile 5 of 12 (0:41)"
	std::string What;				// the words after the numbers (an older baker's whole line)
	std::vector<std::string> StepNames;	// from BAKE STEPS (empty: not said)
	bool bDone = false, bFailed = false;
	std::string Result;				// the pack folder, or why it failed

	void Reset() { *this = FBakeProgress(); }
	// Reads one line; true if it was one of the baker's (BAKE ...).
	bool Line(const std::string& L);
	// Every stage, in order: from BAKE STEPS, or "Step n" for any not named, as many as the bake has.
	std::vector<FBakeStage> Stages() const;
	// The whole bake, 0 to 1.
	float Overall() const;
};

// "34%" (whole numbers; never shows 100% until the bake is done).
std::string PercentText(float Percent, bool bDone);

// The bake screen's rows, top to bottom, at fixed heights (Slate units, before the UI scale). The page's
// other rows sit under them; the panel is 880 wide with 34 each side for its margins.
namespace BakeScreen
{
constexpr float Width = 812.f;			  // inside the panel's margins
constexpr float NameWidth = 230.f;		  // a stage's name, left of its bar
constexpr float PercentWidth = 70.f;	  // its percent, right of its bar
constexpr float BarGap = 12.f;
constexpr float HeadHeight = 30.f;		  // "Baking My Grampians: Heights" and the time so far
constexpr float OverallHeight = 34.f;	  // the whole bake's bar, taller than the stages'
constexpr float StageHeight = 24.f;		  // each stage: name, bar, percent
constexpr float StageBar = 12.f;		  // a stage's bar, centred in its row
constexpr float OverallBar = 22.f;
constexpr float DetailHeight = 26.f;	  // what it's doing now
constexpr float WarnHeight = 26.f;		  // "Nothing heard from the baker..." (kept, empty, when all's well)
constexpr float Gap = 8.f;				  // between the head, the overall bar, the stages and the detail
constexpr int MaxStages = 12;

struct FBox
{
	std::string What;	// "head", "overall", "stage 3", "detail", "warn"
	float X = 0.f, Y = 0.f, W = 0.f, H = 0.f;
};
// The boxes for a bake of Stages stages (the bar part of each stage row is its own box: "stage n bar").
std::vector<FBox> Layout(int Stages);
float Height(int Stages);
// "" if no two boxes overlap and all lie inside Width; else what's wrong.
std::string Check(const std::vector<FBox>& Boxes);
}
}
