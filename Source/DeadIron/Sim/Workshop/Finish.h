// A part's paint: Torque Shed's paint job rules (torque-shed-ue Shed/TorqueBuildSubsystem: the item's
// PaintQ, Primer, bPrimerTop, Coat, CoatQ and how Paint, Prime and Coat go on and look), in plain C++17,
// with one stage Torque Shed hasn't got: SANDBLASTING back to bare metal.
//
// The order of work on a part (all of it in the material, never stacked geometry, so nothing can fight
// in the depth buffer):
//   1. As she came: Dead Iron's own paint (army olive, a livery) gone dull, with her rust (0..1).
//   2. Blasted: the old paint and rust taken off to bare steel. How clean depends on the blast job's
//      score; bare steel left unprimed flash-rusts again (Rust creeps back after FlashAfter seconds).
//   3. Primed: grey primer keys to bare metal (a good blast makes a better base for it).
//   4. Painted: a colour in a finish (gloss, matte, metallic, chrome, patina: Torque Shed's), or an
//      engine enamel; over good primer it keys on and comes out better (PrimerBonus).
//   5. Coated: clear or satin lacquer over the colour lifts it (LacquerBonus, once).
//
// Paint and primer won't go on a rusty part (MaxPaintRust, Torque Shed's 0.2): blast it first.
#pragma once

#include <cstdint>
#include <string>
#include <algorithm>
#include <vector>

#include "Condition/PartDent.h"
#include "Weld/PartPlate.h"

namespace DeadIronWorkshop
{
enum class EAct : uint8_t { Blast, Prime, Paint, Coat };

struct Rgb
{
	double R = 0.5, G = 0.5, B = 0.5;
};

// Torque Shed's spray colours (shed_state PAINTS) and finishes, its coats, its primer grey.
namespace Palette
{
constexpr int Count = 16;
Rgb Colour(int Index);
const char* Name(int Index);
constexpr int FinishCount = 5;
const char* Finish(int Index);         // gloss, matte, metallic, chrome, patina
const char* FinishName(const std::string& Finish);
int FinishIndex(const std::string& Finish);   // -1 if it isn't one
constexpr int CoatCount = 4;
const char* Coat(int Index);           // clear, satin_clear, enamel_black, enamel_silver
const char* CoatName(const std::string& Coat);
bool IsLacquer(const std::string& Coat);
inline Rgb Primer() { return {0.42, 0.43, 0.44}; }
// Bare blasted steel: a light, even grey with a fine matte tooth.
inline Rgb BareSteel() { return {0.56, 0.56, 0.55}; }
}

// Blasted bare steel as it is drawn (the person, 1 Dec 2026, a 0.7.1 screenshot: blasted areas drew
// black). Fully metallic, all its light is reflection, and where the shed has little to reflect (a room
// with no sky in it) that is black. Blasted steel is a dull, toothy grey: mostly metal with some of its
// light scattered, rough. The same numbers in M_DIVehiclePaint's work map (Tools/ue_build_workshop.py,
// checked by SimTest/Workshop) and in LookOf.
namespace BareLook
{
// (Mostly scattered light, like the clip's blasted casting: a light matt grey. 0.7 drew it a dark
// grey-brown in the shed, build 21.)
constexpr double Metallic = 0.4;
constexpr double Roughness = 0.6;
// What it shows however little there is to reflect: its colour's scattered share. Never near-black.
inline double DiffuseFloor() { return Palette::BareSteel().R * (1.0 - Metallic); }
}

// Dead Iron's own paint as the part came (from its surface in vehicle.json), and her age.
struct Factory
{
	Rgb Colour;
	double Metallic = 0, Roughness = 0.75;
};

// One part's (or her shell's) paint and rust: the paintable slots of its mesh only, its bare metal,
// rubber and glass stay as they are.
struct PartFinish
{
	double Rust = 0;              // 0 .. 1
	double Grime = 0;             // 0 .. 1 (dirt in it; blasting takes it off)
	bool bBlasted = false;        // taken back to bare metal (and nothing on it since)
	double BlastQ = 0;            // how clean the blast came out, 0 .. 1
	double Bare = 0;              // seconds it has stood bare since blasting
	// Torque Shed's item paint.
	int Colour = -1;              // index into the palette; -1 as it came
	std::string Finish;           // "" as it came
	double PaintQ = -1;           // -1: the factory's
	double Primer = 0;            // primer's quality, 0: none
	bool bPrimerTop = false;
	std::string Coat;
	double CoatQ = 0;
	// Its condition (Sim/Condition, Docs/Condition.md): how far rusted through (0..1; holes stay open
	// whatever is sprayed on them, until filled), and its dents with the paint chipped off round them.
	double Holes = 0;
	std::vector<DeadIronCondition::PartDent> Dents;
	// Its holes filled with body filler (0..1 of the way), and the filler sanded smooth (0..1): Sim/
	// Condition/Filler.h. Primer and paint then go over the filler with the rest of the panel.
	double Filled = 0, Sanded = 0;
	// How bent it is (Sim/Repair, Docs/Repair.md): 0 straight .. 1 badly bent. Only ever taken back
	// toward 0 by the repair tools (the winch, the jack, the bench press, the portable ram).
	double Bend = 0;
	// Steel plates stuck over its holes and welded round (Sim/Weld/Plate.h, Docs/Weld.md): another way to
	// close them than filler. Once every hole is under a welded plate the part is sound (Holes 0).
	std::vector<DeadIronWeld::PartPlate> Plates;

	bool Repainted() const { return !Finish.empty() || bPrimerTop; }
	bool operator==(const PartFinish& O) const;
	bool operator!=(const PartFinish& O) const { return !(*this == O); }
};

struct FinishTuning
{
	double MaxPaintRust = 0.2;    // Torque Shed: too rusty to paint above this
	double PrimerBonus = 0.08;
	double LacquerBonus = 0.06;
	double HandCoat = 0.82;       // a coat with no score sent (a test's)
	double BlastClean = 0.9;      // a blast this good leaves no rust at all
	double FlashAfter = 20 * 60;  // seconds bare steel stands before it starts to flash-rust
	double FlashRate = 0.05 / 3600;   // rust a second after that (an hour: 5 %)
	double BlastKey = 0.1;        // primer over a good blast keys better, up to this much
};

// One coat or blast as the job sent it to the host.
struct Job
{
	EAct Act = EAct::Paint;
	int Colour = 0;               // Paint: the palette index
	std::string Finish;           // Paint: gloss .. patina; Coat: clear .. enamel_silver
	double Quality = 0;           // the spray or blast job's score, 0 .. 1 (0: none, a hand coat)
	double Runs = 0;              // how much ran (paint) or was over-blasted (blast)
};

// "" or why it won't go on: too rusty, already in primer, already that colour, lacquer over primer...
std::string Check(const PartFinish& F, const Job& J, const FinishTuning& T = FinishTuning());
// Puts the coat or blast on (call Check first). Returns the words for it ("Primed the door: a good coat").
std::string Apply(PartFinish& F, const Job& J, const std::string& What, const FinishTuning& T = FinishTuning());
// Time passing: bare steel flash-rusts.
void Weather(PartFinish& F, double Dt, const FinishTuning& T = FinishTuning());
// "a perfect coat", "patchy, with runs" (Torque Shed JobWord).
std::string JobWord(double Q, double Overdone = 0);

// When a pass finishes a part as a whole, by itself: the share of the part done. Blasting at 90 % (the
// person, 0.13.0 playtest, 9 Dec 2026: "We should up the target to 90% coverage before it auto completes"; it
// was 80 %, 1 Dec 2026), priming and painting at 90 % too (the person's rule since the 0.13.0 playtest: all
// three auto-complete at 90 %; they were 80 % from 1 Dec 2026, "an auto complete on 80% like the sandblasting").
constexpr double BlastAutoDone = 0.9;
constexpr double SprayAutoDone = 0.9;
inline double AutoDoneShare(EAct A) { return A == EAct::Blast ? BlastAutoDone : SprayAutoDone; }
// A pass's score once it finishes by itself: the mark covered counts as all of it (the rest is done with it).
// A blast at its mark leaves no rust behind; a primer or paint coat keeps what its runs and dry spray cost
// it, scaled up from the share it reached (its score is the share covered times its finish), so a clean coat
// finished at the mark scores as whole. Short of the mark, and a lacquer coat, keep their own score.
inline double AutoDoneQuality(EAct A, double Share, double Q)
{
	if (A == EAct::Coat || Share < AutoDoneShare(A)) return Q;
	if (A == EAct::Blast) return std::max(Q, std::min(1.0, Share / BlastAutoDone));
	return std::max(Q, std::min(1.0, Q / SprayAutoDone));
}

// How the paintable slots are drawn: colour, metal, roughness, and the rust and bare steel showing
// (Torque Shed FinishLook for a repainted part; else the factory paint, blasted steel or her rust).
struct Look
{
	Rgb Colour;
	double Metallic = 0, Roughness = 0.75;
	double Rust = 0;     // the material lays rust over it by this much
	double Bare = 0;     // and bare blasted steel (1: all of it)
	double Grime = 0;
	double Patchy = 0;   // a poor coat: 1 - quality, the material breaks it up by this much
};
Look LookOf(const PartFinish& F, const Factory& Own);
} // namespace DeadIronWorkshop
