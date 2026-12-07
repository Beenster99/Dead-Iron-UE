// V3 RESEARCH DATA (Docs/V3.md, milestone M2): the person's M35A2 workbook as the game reads it, from
// Data/V3/research/*.json (written by Tools/v3/import_workbook.py; never edited by hand). Authored definitions only:
// what a truck HAS (its active fault instances, its condition) is runtime state kept elsewhere (M3). Every row keeps
// the workbook's stable id; Load checks every reference again so a hand-edited file can't slip through.
// Plain C++17, no Unreal.
#pragma once

#include <map>
#include <string>
#include <vector>

namespace DeadIronV3
{
// When a fault's effect applies (the workbook's "Activation gate").
enum class EGate
{
	Always, // whenever its system operates
	Load,   // under load
	Cold,   // cold only (ambient below a tunable threshold)
};

struct Component
{
	std::string Id, System, Name;
};

struct Fault
{
	std::string Id, Component, System, Mode;
	int Severity = 1;
	std::vector<std::string> Symptoms, Tests, Repairs;
	std::string Output;   // the output key it lowers (or raises, for a MAX key)
	double Value = 1;     // the output's value while it is active, 0..1
	EGate Gate = EGate::Always;
	bool bCore = false;   // Core: enabled; Extension: off unless asked for by id
};

struct Output
{
	std::string Id;
	double Healthy = 1;
	bool bMax = false;    // MAX (a leak, a drag: higher is worse); else MIN
};

struct Test
{
	std::string Id, Action;
	double Seconds = 0, Cost = 0;
};

struct Outcome
{
	std::string Test, Fault, Abnormal, Normal;
};

struct Repair
{
	std::string Id, Fault, Component, Action;
	double Seconds = 0, Cost = 0;
};

struct Wreck
{
	std::string Id, Name, History, Terrain, Risk;
	std::vector<std::string> Fixed, Pool;
};

struct Case
{
	std::string Id, Scenario;
	std::vector<std::string> Faults;
	bool bCore = false;
};

struct Research
{
	std::map<std::string, Component> Components;
	std::map<std::string, Fault> Faults;
	std::map<std::string, Output> Outputs;
	std::map<std::string, Test> Tests;
	std::vector<Outcome> Outcomes;
	std::map<std::string, Repair> Repairs;
	std::map<std::string, Wreck> Wrecks;
	std::map<std::string, Case> Cases;

	// Reads Data/V3/research under Dir (the project's folder, "" for the working one). False, with every
	// problem in Errors, when a file is missing, an id repeats or a reference names no row.
	bool Load(const std::string& Dir, std::vector<std::string>* Errors = nullptr);

	const Fault* FindFault(const std::string& Id) const;
	// The outcomes a test can show, one per fault it can find.
	std::vector<const Outcome*> OutcomesOf(const std::string& TestId) const;
};
} // namespace DeadIronV3
