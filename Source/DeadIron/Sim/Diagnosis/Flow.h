// The fault-finding board's flow chart (Docs/Diagnosis.md "The flow chart on the board"): a job card laid out
// as a flow diagram on a grid, for the whiteboard and the panel to draw (the person, 2026-12-01: "show a flow
// diagram for the fault resolution, not just a list of questions ... once diagnosed ... point to the right page
// in the manual ... and tell us what to do"). Plain C++ (SimTest/Diagnosis/flow_test).
//
// Down the middle (column 0): what she does, then each question answered in turn (a diamond, the answer given
// on the arrow down, the suspects it struck off on a short arrow to the right), then where the card is now:
//   asking   the question to answer now (lit), an arrow for each answer to what it would leave
//   found    the fault found, the manual's page for it, and the steps to put it right on the board
//   nothing  no one fault fits: the likeliest first, its page and steps (or: take an answer back)
//   several  the ones the tests can't tell apart
#pragma once

#include <string>
#include <vector>

#include "Diagnosis/Chart.h"

namespace DeadIronDiagnosis
{
enum class EFlowNode
{
	Start,     // what she does (the symptom), with how many suspects
	Asked,     // a question answered (diamond)
	Struck,    // the suspects one answer struck off (a small note to the right)
	Ask,       // the question to answer now (diamond, lit)
	Outcome,   // what one answer to it would leave
	Found,     // the fault found (or the likeliest, when no one fault fits)
	Manual,    // the manual's page for it
	Step,      // a numbered thing to do
	Stuck,     // nothing fits, or several the tests can't part
};

struct FlowNode
{
	EFlowNode Kind = EFlowNode::Start;
	std::string Title;   // the main words (short)
	std::string Text;    // a line or two under them (may be empty)
	int Col = 0, Row = 0;
	bool bLit = false;   // where the team is now
	int Number = 0;      // a Step's number
	std::string Check;   // Asked/Ask: the check's id
	std::string Fault;   // Found/Outcome (when it would find one)
};

struct FlowEdge
{
	int From = 0, To = 0;
	std::string Label;   // an answer's short words
	bool bTaken = false; // the way the team went
};

// The manual's page for a fault (looked up by the game: Data/Manuals/<kind>/pages.json "faults").
struct ManualRef
{
	std::string Book;    // "Lochaber Scout Shed Manual" (or the vehicle's name)
	int Page = -1;       // -1: no page for it
	std::string Heading; // the page's heading, if known
};

struct Flow
{
	std::vector<FlowNode> Nodes;
	std::vector<FlowEdge> Edges;
	int Cols = 1, Rows = 1;
	ECardState State = ECardState::NoSymptom;
	const FlowNode* Lit() const;
};

// The page for a fault in a vehicle's workshop manual: Data/Manuals/<kind>/pages.json (Docs/Manuals.md), its
// "faults" {fault id: page}, the book's "name" and the page's own heading (its "heads", the first carried over
// from the page before, so the last). Page -1 when the book isn't there or hasn't the fault.
ManualRef ManualFor(const std::string& PagesJsonPath, const std::string& FaultId);

// Where a check is done, in words for the board: "at her fuel filter", "at her left lamp", "in her cab".
std::string WhereSay(const std::string& Where);

// Lays the card out. Manual: the page for the found (or likeliest) fault, or null.
Flow BuildFlow(const Charts& C, const Card& K, const Vehicle& V, const ManualRef* Manual = nullptr);
// The steps to put a found fault right, as the board says them (the last always "Fixed it: try her again").
std::vector<std::string> FixSteps(const Suspect& S, const ManualRef* Manual);
} // namespace DeadIronDiagnosis
