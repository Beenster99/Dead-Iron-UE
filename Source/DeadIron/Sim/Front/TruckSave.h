// What of a truck lasts from one sitting to the next, as text a saved game carries (Docs/Menus.md "Saved
// games", the trucks section: Vehicle/DITruckSaves). The person, 0.13.0 playtest: "continuing an existing
// game deletes my trucks". Until then no truck was saved at all.
//
// Four parts, each a few lines of "key value value ...", read back key by key: a line a later build doesn't
// know is passed over, and a line a save hasn't got leaves that as the truck was stood. Numbers are written
// in full (17 figures), so what comes back is what went in.
//   - her sim's lasting state (DeadIronSim::TruckState): her switches, fuel, oil, water, batteries, warmth,
//     tyres, rusted brakes, the parts in her slots with their wear and faults, her own wear. Not where she
//     is or how fast (the game stands her where she was), and not what is worked out step by step;
//   - her teardown (DeadIronWorkshop::Teardown): parts off, bolts out or slack, panels open, cab up, age;
//   - each part's finish (DeadIronWorkshop::PartFinish): rust, grime, blast, paint, dents, holes, plates;
//   - her fixing's state (DeadIronFix::FixState): caps, plugs, taps, bleed screw, stop lever, booster.
// Plain C++: SimTest/Front checks every field comes back.
#pragma once

#include <string>

namespace DeadIronSim { struct TruckState; }
namespace DeadIronWorkshop { class Teardown; struct PartFinish; }
namespace DeadIronFix { struct FixState; }

namespace DeadIronSave
{
std::string SaveTruck(const DeadIronSim::TruckState& S);
// Onto a truck just stood (made for her kind, her fixing dealt): false if the text held no line of it.
bool LoadTruck(const std::string& Text, DeadIronSim::TruckState& S);

std::string SaveTeardown(const DeadIronWorkshop::Teardown& T);
bool LoadTeardown(const std::string& Text, DeadIronWorkshop::Teardown& T);

std::string SaveFinish(const DeadIronWorkshop::PartFinish& F);
bool LoadFinish(const std::string& Text, DeadIronWorkshop::PartFinish& F);

std::string SaveFix(const DeadIronFix::FixState& F);
bool LoadFix(const std::string& Text, DeadIronFix::FixState& F);
} // namespace DeadIronSave
