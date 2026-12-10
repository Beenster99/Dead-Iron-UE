// CLOSING THE GAME LOOP, stage L3: restore or break (Docs/RestoreOrBreak.md). Wants on the CB, plain C++17 with
// no Unreal types.
//
// The plan (approved by the person 9 Dec 2026): you can ask over the radio for someone to listen out for a
// part, and other yards call with wants of their own, so a spare gearbox on your shelf can be sold. The AI
// despatcher is on hold, so these are the CB's own fixed lines (the call log and the "Parts wanted" page).
//
//   - OTHER YARDS' WANTS: every few shop days a yard may call wanting a big part for one of the kinds the team
//     knows, in at least some grade, paying a share of its price new (more than Mr Hughes's scrap money), open
//     for some days. Dealt from the game's seed and the day, so they are the same on every machine and after a
//     load. Only a part that came off a truck (not one bought from the book or Mr Hughes) can fill one.
//   - LISTENING OUT: the team asks about a part. After a wait by its kind's rarity someone has a used one,
//     offered at a share of its scarce price and held for some days; it comes on the parts van once bought.
//
// Numbers: Data/Loop/scarcity.json "wants". SimTest/Loop checks it.
#pragma once

#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "Loop/Scarcity.h"
#include "Wreck/Survey.h"

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronLoop
{
struct WantsTuning
{
	int Every = 2;           // shop days between chances of a yard's call
	double Chance = 0.4;     // the chance of a call in each of a window's slots
	int Most = 2;            // slots a window
	int Open = 6;            // days a want stays open
	double Pay[3] = {0.5, 0.42, 0.32};   // a share of its price new by the grade it must be at least (Do nothing .. Repair)
	int FindDays[int(ERarity::Count)] = {1, 2, 4, 6};
	double Offer = 0.35;     // a found part's price, a share of its price new (with its premium)
	int Hold = 4;            // days a found part is held for the team
	std::vector<std::string> Callers = {"Hamish at the Tayinloan yard"};
	void Read(const DeadIronSim::Json& ScarcityJson);
};

// A part a want can be for: a big part of a kind the team knows.
struct WantablePart
{
	std::string Kind, KindTitle, Place, Label;
	int New = 0;   // its price new, with its premium
};

// Another yard's want.
struct YardWant
{
	int Id = 0;              // unique: the window and its slot
	std::string Kind, KindTitle, Place, Label, Caller;
	DeadIronSurvey::Grade AtLeast = DeadIronSurvey::Grade::Repair;
	int Pay = 0;
	int From = 0, Until = 0; // shop days: open From <= day < Until
	bool operator==(const YardWant& O) const;
	// "Hamish at the Tayinloan yard wants a Colossus gearbox, Repair or better: 1,200 pounds."
	std::string Words() const;
	// One line of words for the network (a guest's page); and read back.
	std::string Save() const;
	bool Load(const std::string& Line);
};

// The yards' wants open on Day (not those already Filled, by id), from Seed; Parts: what they may want (in a
// fixed order: the same list on every machine). None while Parts is empty.
std::vector<YardWant> YardWants(uint32_t Seed, int Day, const std::vector<WantablePart>& Parts, const std::set<int>& Filled, const WantsTuning& T = WantsTuning());
// Whether a part of that grade fills a want (its kind, its place, good enough).
bool Fills(const YardWant& W, const std::string& Kind, const std::string& Place, DeadIronSurvey::Grade G);

// The team listening out for a part.
struct Ask
{
	int Id = 0;
	std::string Kind, KindTitle, Place, Label;
	int AskedDay = 0;
	int FoundDay = 0;        // when someone has one (Found sets it)
	int Price = 0;           // what they want for it
	std::string Caller;
	bool bBought = false;
	bool operator==(const Ask& O) const;
	// Open: asked and not yet found or bought, or found and still held.
	bool Held(int Day, const WantsTuning& T) const { return !bBought && Day >= FoundDay && Day < FoundDay + T.Hold; }
	bool Lapsed(int Day, const WantsTuning& T) const { return !bBought && Day >= FoundDay + T.Hold; }
	// One line of words for a saved game or the network; and read back.
	std::string Save() const;
	bool Load(const std::string& Line);
	// The call when it is found: "Ewan at Glenbarr garage has a used Colossus gearbox for you: 1,050 pounds, held 4 days."
	std::string FoundWords(const WantsTuning& T) const;
};
// A new ask for a part (its price new with its premium, its kind's rarity), made on Day: when it will be
// found, by whom and at what price, from Seed and its id.
Ask MakeAsk(int Id, const WantablePart& P, ERarity R, int Day, uint32_t Seed, const WantsTuning& T = WantsTuning());
} // namespace DeadIronLoop
