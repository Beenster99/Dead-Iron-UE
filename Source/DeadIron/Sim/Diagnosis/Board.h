// The fault-finding board's state (Docs/Diagnosis.md "The fault-finding board", stage D1): the one whiteboard
// on the shed wall, the bay its drop-down points at, a job card for every truck that has had one (kept with
// the truck, so a card follows her from bay to bay and out into the field on the clipboard), whether the
// board shows one question at a time (guided, the default) or the whole chart, and the casebook of cards
// solved. Plain C++: the game (Source/DeadIron/Diagnosis) holds one on the host, changes it only by
// commands (one line each, so they travel as one string from a guest's hands to the host), and sends its
// Save() text to everyone; SimTest/Diagnosis/board_test.cpp works it.
#pragma once

#include <string>
#include <vector>

#include "Diagnosis/Chart.h"

namespace DeadIronDiagnosis
{
// One truck's card on the board.
struct BoardCard
{
	std::string Truck;   // the truck's name in the world (stable across saves)
	std::string Kind;    // her kind ("ranger")
	Card K;
};

// A solved card, for the casebook: what she did, what it was, who worked it, how many questions it took.
struct CaseEntry
{
	std::string Kind, Truck, Symptom, Fault, Who;
	int Asked = 0;        // answers given in the round that found it
	int ByTest = 0;       // of them, written by the test itself
	double At = 0;        // game time it was put right (s)
};

struct Board
{
	static constexpr int Bays = 4;
	static constexpr size_t CasebookMax = 200;

	int Bay = 2;          // the drop-down: bays 1..4 left to right walking in (2 is the truck bay over the pit)
	bool bWhole = false;  // the whole chart (advanced), else one question at a time
	std::vector<BoardCard> Cards;
	std::vector<CaseEntry> Casebook;   // oldest first

	BoardCard* CardOf(const std::string& Truck);
	const BoardCard* CardOf(const std::string& Truck) const;

	// Applies one command (Line, its words split by tabs; build one with Command()). With charts, every id
	// in it must be on them (else Err says why and nothing changes). Commands:
	//   bay <1-4> | mode <guided|whole>
	//   symptom <truck> <kind> <symptom>     a new card on her for what she does (the old one is dropped)
	//   answer <truck> <check> <answer> <who> <0|1 by test> <at>
	//   clear <truck> <check>                take an answer back
	//   skip <truck> <check>                 "can't do this now"
	//   fixed <truck> <fault> <who> <at>     that suspect put right: into the casebook, answers cleared, try her again
	//   drop <truck>                         a new card (no symptom yet)
	bool Apply(const std::string& Line, const Charts* C, std::string* Err = nullptr);

	// The whole board as text (what the host sends and saves), and back. Load replaces everything.
	std::string Save() const;
	bool Load(const std::string& Text);
};

// A command line from its words (tabs and newlines in a word become spaces).
std::string Command(const std::vector<std::string>& Words);
std::vector<std::string> Words(const std::string& Line);
} // namespace DeadIronDiagnosis
