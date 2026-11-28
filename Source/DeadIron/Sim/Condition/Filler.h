// FILLING RUST HOLES (Docs/Condition.md): the person's way (28 Nov 2026), "fill the hole with a mix,
// smooth it down, then prime with the rest of the panel". Kept simple and hard to get wrong: with the
// body filler in hand, hold the button at a holed panel. First the filler goes into its holes (Filled
// 0 to 1: they close from their ragged edges inward), then, still holding, it is sanded smooth (Sanded
// 0 to 1). Nothing to aim, nothing to spoil; letting go and coming back carries on where it stopped.
// Then the primer and paint go on over the filler with the rest of the panel, as normal.
//
// The rules: the filler only goes on clean metal (blast the panel first: filler won't key to rust or
// old paint) and only into a panel that has holes. Primer and paint wait until the filler is sanded
// (they would show every lump). Blasting doesn't take the filler out.
#pragma once

#include <string>

namespace DeadIronWorkshop
{
struct PartFinish;
}

namespace DeadIronCondition
{
struct FillerTuning
{
	// Seconds held: a little to start, then by how far it has rusted through (a panel at Holes 0.5,
	// an old wreck's worst, takes about 12 s to fill and 8 s to sand).
	double FillBase = 4, FillPerHoles = 16;
	double SandBase = 3, SandPerHoles = 10;
	// How the material draws a part partly filled: its holes' open edge drawn in by this much of the
	// rust field per share filled.
	double CloseBy = 0.5;
};
const FillerTuning& FillerTune();

enum class EFillStage
{
	Fill,
	Sand,
	Done,
};

// Whether a part has holes the filler is for: its rust-through on sheet metal (Holey).
bool HasHoles(const std::string& Part, const DeadIronWorkshop::PartFinish& F);
// "" if the filler can be worked on it now, else why not.
std::string FillCheck(const std::string& Part, const DeadIronWorkshop::PartFinish& F);
// Where it has got to.
EFillStage FillStage(const DeadIronWorkshop::PartFinish& F);
// Holding the filler on it for Dt: fills, then sands. Returns how far along the stage it is now (0..1).
double StepFiller(DeadIronWorkshop::PartFinish& F, double Dt, const FillerTuning& T = FillerTune());
// Why primer or paint won't go on yet (filler not finished or not sanded), or null.
const char* FillerBeforePrimer(const DeadIronWorkshop::PartFinish& F);
// The rust field's cut below which its holes are still open (the material's OpenCut): the hole cut
// itself with no filler, lower as it is filled, -1 (none open) once filled.
double OpenCut(double HoleCut, double Filled, const FillerTuning& T = FillerTune());
} // namespace DeadIronCondition
