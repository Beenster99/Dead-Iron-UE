// A PART'S CONDITION (Docs/Condition.md): how rusty it is, how far rusted through, its dents and the
// paint chipped off round them, in plain C++17. Dead Iron's restore.ts conditionOf and its wrecks'
// decay (reference/dead-iron-64766a9 src/sim/restore.ts, decay.ts, view/truck/wreckage.ts dealDents),
// laid onto the workshop's finish (Sim/Workshop/Finish.h PartFinish: Rust, Holes, Dents), so the
// sandblaster, primer and paint work on the same numbers:
//   - RUST (0..1) is where the rust field says (RustField.h): edges, seams, lower lips, floors water
//     lies on and low on her first, spreading inward as she ages; thick scale where it is deepest.
//     Blasting takes it off (all of it from a good blast); bare steel left flash-rusts.
//   - HOLES (0..1): from age HolesFrom her sheet metal (the "paint" surface of a body panel: not her
//     frame, engine or wheels, which pit instead) is rusted through where the field is lowest. Blasting,
//     primer and paint don't close a hole: it stays open until the panel is welded or changed.
//   - DENTS: from knocks (Damage.h) and an old wreck's years (DealWreck), kept per part in its own
//     frame. Each knock cracks the paint off round it (Chip): bare metal that rusts as blasted steel
//     does once it has stood FlashAfter. A coat of primer or paint covers the chips; the dent stays.
// Every part is a little different (Starting: her age, give or take, by the part), so one door can be
// sound and the other rotten.
#pragma once

#include <string>
#include <vector>

#include "Condition/Damage.h"
#include "Condition/PartDent.h"

namespace DeadIronWorkshop
{
struct PartFinish;
}

namespace DeadIronCondition
{
struct ConditionTuning
{
	double RustOfAge = 0.6;      // a part's rust as its age (as the workshop had it: Age * 0.6)
	double PartSpread = 0.3;     // each part's rust and rust-through, give or take this share
	double ChipDepth = 0.08;     // a knock this deep (m) cracks all the paint off round it
	double ChipRustAfter = 20 * 60;   // as Finish's FlashAfter: bare metal at a chip starts to rust
	double ChipRustFull = 4 * 3600;   // and is all rust this long after
	int MostDents = 8;           // a part keeps its deepest this many
};
const ConditionTuning& ConditionTune();

// Whether a part's surface rusts right through (sheet metal: a body panel's "paint" surface) rather than
// pitting (her frame, engine, a wheel's disc, mechanical parts).
bool Holey(const std::string& Part, const std::string& SurfaceTag);
// Whether a part can be dented (a body panel or her shell; not a wheel, axle, spring, shaft or the
// engine's insides).
bool Dentable(const std::string& Part);
// How likely an old wreck's dents fall on this part (bumpers, doors, wings, the grille, bonnet, bed
// sides and tailgate most; the person, 28 Nov 2026).
double DentWeight(const std::string& Part);

// A part's starting rust and rust-through, its age give or take by the part (Seed: the truck's).
void Starting(DeadIronWorkshop::PartFinish& F, const std::string& Part, double Age, int Seed);

// What the material needs: the rust field's cuts for this finish (-1 none).
struct Cuts
{
	double Bloom = -1, Thick = -1, Hole = -1;
};
Cuts CutsOf(double Rust, double Holes);

// A part's shape for putting dents on it: its triangles in its own frame (glTF axes, m), its pivot on
// her (glTF frame of the whole vehicle), and which triangles are painted sheet (outward-facing metal).
struct PartGeom
{
	std::string Id;
	DeadIronSim::V3 Pivot;
	std::vector<DeadIronSim::V3> Pos;
	std::vector<uint32_t> Idx;
	std::vector<bool> Painted;   // by triangle
	DeadIronSim::V3 Lo, Hi;      // its box (own frame)
	void Bound();
};
// Her design frame (m: x right, y up, forward -z) to a part's own frame, and back.
DeadIronSim::V3 DesignToPart(const PartGeom& G, const DeadIronSim::V3& D);
DeadIronSim::V3 DirToPart(const DeadIronSim::V3& D);
DeadIronSim::V3 PartToDesign(const PartGeom& G, const DeadIronSim::V3& P);

// A knock (design frame) put onto a part: found on its drawn surface along the way in, within R of it.
// False if it doesn't reach the part.
bool DentOn(const Knock& K, const PartGeom& G, PartDent& Out);
// A dent added to a finish: one within Merge of another is the same dent, as deep and wide as the
// worse of them; the deepest MostDents are kept. Cracks the paint off round it (none on bare metal).
void AddDent(DeadIronWorkshop::PartFinish& F, const PartDent& D);
// An old wreck's dents (Dead Iron dealDents, CONFIG.decay.wreck): Age 0..1, dealt from Seed onto her
// parts' outer painted faces (more on the parts DentWeight favours), each with its chips long rusted.
// Returns the parts' dents, by index into Parts.
std::vector<std::vector<PartDent>> DealWreck(const std::vector<PartGeom>& Parts, double Age, int Seed);

// Time passing for the chips (Finish's Weather calls it): bare metal at each chip stands and rusts.
void WeatherChips(DeadIronWorkshop::PartFinish& F, double Dt);
// A coat (primer, paint, or a blast taking it all back to steel) covers the chips.
void CoverChips(DeadIronWorkshop::PartFinish& F);
// How rusty a chip's bare metal has gone (0..1).
double ChipRust(const PartDent& D);
// The dents as drawn (crumpled), in the part's own frame.
std::vector<Dent> DrawnDents(const std::vector<PartDent>& Dents);
} // namespace DeadIronCondition
