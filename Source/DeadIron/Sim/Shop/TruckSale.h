// SELLING A WHOLE TRUCK (Docs/Shop.md "Selling a truck"), plain C++17 with no Unreal types.
//
// The economy plan (9 Dec 2026, approved by the person): a restored truck sells for a share of its
// refurbished price set by its real condition, so restoring pays. The refurbished price is the board's
// list price for the kind (Data/Contracts/prices.json "kinds", the same list the board charges from, so
// a repricing moves both together). The share comes from what a buyer would see if he surveyed her:
//
//   - BODY: every part the wreck survey counts (Sim/Wreck/Survey.h: its rust, holes, bends, dents, grime,
//     a working part's wear and faults), each scored 0 sound .. 1 past saving and weighed by its price
//     new, so a rotten engine counts for more than a rotten mirror. A part missing from her counts as
//     past saving. The mean score is set against what the same parts would score at the ages the board
//     sells a truck in each condition (Trade.h's conditions: new, rough runner, won't run, wreck, each
//     with its age and its share of the list price), and her share read off between them. So a truck is
//     worth about what the board asks for one like her, whatever the kind, and a repricing of the
//     conditions moves the sale with it.
//   - RUNNING: each fault she has now (Sim/Fix/Faults.h) takes a little more off, by how big a job it is
//     to put right (its Needs, 1 a quick fix .. 4 a workshop job), down to a floor.
//
// Buyers pay trade (Buyer), a little under the board's price for a truck as found (Margin), so buying a
// truck and selling it back untouched never pays: only the work in between does (SimTest/Sale checks it
// for every kind, condition and Economy level). Numbers: Data/Shop/prices.json "sale".
#pragma once

#include <string>
#include <vector>

#include "Shop/Trade.h"
#include "Wreck/Survey.h"

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronShop
{
struct SaleTuning
{
	// A truck as worn as the board's condition is worth this share of that condition's share (not new:
	// a found truck is a gamble, and the parts' ages vary truck to truck).
	double Margin = 0.85;
	int Seeds = 12;          // trucks dealt in each condition: the best of them is the reference
	double PerNeed = 0.07;   // each fault takes this share off per point of its Needs
	double MechFloor = 0.5;  // however much is wrong with her running, she keeps this share
	double Least = 0.03;     // never under this share (the scrap man's price for a whole truck)
	double Buyer = 0.8;      // buyers pay trade: this share of her value (an untouched truck sells for less than the board charges)
	// From prices.json's "sale" (missing values keep the defaults above).
	void Read(const DeadIronSim::Json& Prices);
};

// What a buyer sees of her.
struct SaleLook
{
	std::vector<DeadIronSurvey::PartLook> Parts;  // every part on her that the survey counts
	int Off = 0;                                  // parts missing from her (off, lying apart, sold)
	std::vector<int> FaultNeeds;                  // each fault she has now: its Needs (1 .. 4)
};

struct SaleValue
{
	double Score = 0;   // the mean body score (0 sound .. 1 past saving)
	double Body = 1;    // its share of the refurbished price, by the reference scores
	double Running = 1; // what her faults leave of it
	double Share = 1;   // of the refurbished price, all told
	int Pounds = 0;     // what a buyer pays, whole pounds
};

// The mean body score of those parts at an age (Sim/Condition Starting's rust and holes), the best of
// Seeds trucks dealt so: the reference for a condition.
double ScoreAtAge(const std::vector<DeadIronSurvey::PartLook>& Parts, double Age, const DeadIronSurvey::Tuning& Survey, int Seeds);
// The mean body score of her parts as they are, a missing part counting as past saving.
double BodyScore(const SaleLook& Look, const DeadIronSurvey::Tuning& Survey);
// Her value when refurbished she would list at Refurbished pounds; Conditions: the board's (Trade.h).
SaleValue Value(int Refurbished, const SaleLook& Look, const std::vector<VehicleCondition>& Conditions, const DeadIronSurvey::Tuning& Survey, const SaleTuning& T = SaleTuning());

// Plain words for her state, for the sale's line: "sound" / "tidy" / "fair" / "tired" / "rotten" / "scrap".
const char* BodyWords(double Score);
// "runs well" / "runs, with a fault or two" / "needs work to run".
const char* RunningWords(const SaleLook& Look);
// "A buyer offers 1,840 pounds for the Scout: body tidy, runs well, 2 parts missing. Click Sell again to take it."
std::string OfferLine(const std::string& Title, const SaleLook& Look, const SaleValue& V);
} // namespace DeadIronShop
