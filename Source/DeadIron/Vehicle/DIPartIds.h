// A part's id as the data spells it, from an FName (the person, 1 Dec 2026: the torque wrench said "The
// Wheel1: nothing to undo there" at a wheel full of nuts).
//
// A packaged game keeps one spelling for each FName, the first one made: "wheel0" to "wheel3" come out as
// "Wheel0" to "Wheel3" (the engine crane's castor wheels are named so, and made first), "fan" as "Fan" and
// so on. The editor keeps each FName's own spelling, so a test run there never shows it. The rules (plain
// C++, std::string ids) and the data files match ids exactly, so every FName id going over to them goes
// through Std here, which gives the spelling every Data/Vehicles/*/vehicle.json uses (its parts' ids, and
// the kinds). Anything else comes back as its FName spells it. Tools/workshop/wheel_nuts.py --check fails
// a Std(FName) helper anywhere that goes straight to ToString.
#pragma once

#include "CoreMinimal.h"
#include <string>

namespace DIPartIds
{
// The data's own spelling of a part's (or a kind's) id.
FString Canon(FName Id);
std::string Std(FName Id);
}
