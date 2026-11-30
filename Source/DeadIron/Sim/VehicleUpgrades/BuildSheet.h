// A truck's build sheet (Docs/VehicleUpgrades.md "Balance and paths", plan stage V6), plain C++: what is
// fitted to her and what each changed, in a player's words, for the pause menu's Your trucks page.
//
//   Helper springs (sound): rear springs 35 % stiffer; rear dampers 25 % firmer
//   Loading crane (worn: gives 60 % of it): lifts 900 kg close in, out to 3.6 m
//
// Each line comes from the upgrade's own row: its tuning edits (a table of what each tuning number is,
// below in BuildSheet.cpp) and its other work (a crane, legs, a guard, the kit it carries, gauges, a
// press, lamps). Her allowance heads it: how much of the weight her engine can carry the upgrades use.
#pragma once

#include <string>
#include <vector>

#include "VehicleUpgrades.h"

namespace DeadIronVehicleUpgrades
{
struct SheetLine
{
	std::string Id, Label;
	std::string State;               // "sound", "worn: gives 60 % of it", "does nothing: needs an onboard compressor on her to work"
	std::vector<std::string> Does;   // "rear springs 35 % stiffer"
	double Kg = 0;
};

struct Sheet
{
	double UsedKg = 0, AllowanceKg = 0;
	std::vector<SheetLine> Lines;
	// "Upgrades weigh 196 kg of the 1012 kg her engine can carry" ("Nothing fitted" when empty).
	std::string Heading() const;
};

// What one edit of U does, in words ("" if it says nothing alone: a block's inner numbers).
std::string EditWords(const Edit& E);
// Whether the sheet's table knows a tuning number (an upgrade editing one it doesn't is a test failure).
bool KnowsPath(const std::string& Path);
// Everything U does (its edits' words, then its other work).
std::vector<std::string> DoesWords(const Upgrade& U);
// Her sheet: F what is on her (id, effect share 1 sound .. 0 worn out), in the book's order.
Sheet BuildSheet(const Book& B, const Fitted& F, double AllowanceKg);
} // namespace DeadIronVehicleUpgrades
