// The kit's item table (Sim/Kit/Items: Data/Kit/items.json), loaded once for the whole game, both sides.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Kit/Items.h"

namespace DIKit
{
// The table (empty if items.json would not load: the reason is logged once).
const DeadIronKit::ItemTable& Table();
// A kind's row, or null.
const DeadIronKit::ItemKind* Kind(FName Id);
// A kind's name for the screen ("Jerry can of diesel"), or the id itself.
FString Name(FName Id);
// Whether a kind is a tool every player always has to hand.
bool IsTool(FName Id);
FName ToName(const std::string& S);
std::string ToStd(FName N);
} // namespace DIKit
