// HOW BAD A WRECK IS: Dead Iron's job classes and the scout's report (src/sim/severity.ts at 64766a9),
// in plain C++17 with no Unreal types. Docs/Severity.md; numbers in Data/Severity/severity.json.
//
// Every fault says what putting it right takes (Fix/Faults.h FaultDef::Needs), and a truck is the worst
// of what is wrong with her now, one of four classes of job:
//   1  quick fixes: mended with what a truck carries (tools, supplies);
//   2  carried parts: a part carried out to her (a starter, a radiator, a wheel...);
//   3  a crane job: a major part lifted in (her engine);
//   4  low loader or tow: not mended out there (a stripped gearbox).
// A part missing from one of her catalogue slots counts too: a major one (over `handMost` kg, or an
// axle) as a crane job, any other as a carried part.
//
// Nothing in the game says a truck's class. It is what a scout works out from the same checks as any
// other diagnosis, and reports; the board then says what that class needs brought out. A good report
// (the class she really was when found) is paid once, when her job is done.
//
// The host keeps all of it: dealing a class onto a truck, where she was found, and the reports. The
// Unreal side (Source/DeadIron/Severity) replicates the reports and asks these functions.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct TruckState;
}
namespace DeadIronFix
{
struct FixState;
struct FixSpec;
}
namespace DeadIronWorkshop
{
class Register;
}

namespace DeadIronSeverity
{
// A class of job, as the board says it.
struct ClassInfo
{
	std::string Name, Short, Bring;
};

struct Tuning
{
	std::vector<ClassInfo> Classes;   // 1..4 at [0..3]
	std::vector<int> Estate{1, 2, 3, 4};
	double LockFrom = 25;             // m
	double HandMost = 150;            // kg
	int Scouted = 60;                 // pounds

	bool LoadFile(const std::string& Path, std::string* Error = nullptr);
};

// What a class needs: null for anything but 1..4.
const ClassInfo* ClassOf(const Tuning& Tu, int Cls);

// One truck as severity sees her: her sim state, what the fixing keeps, her kind's fix numbers, and her
// kind's parts register (for how heavy a missing part is; may be null: then only her engine counts as
// major).
struct Subject
{
	DeadIronSim::TruckState* T = nullptr;
	DeadIronFix::FixState* F = nullptr;
	const DeadIronFix::FixSpec* S = nullptr;
	const DeadIronWorkshop::Register* Reg = nullptr;
};

// The class of job she is now (0: nothing wrong that the classes count).
int SeverityOf(const Subject& Of, const Tuning& Tu);

// Dead Iron's small random stream from a number (the same number, the same stream; Park and Miller's).
std::function<double()> Stream(double Seed);

// The classes `N` trucks in trouble are dealt, in order: all different while there are classes enough,
// shuffled by `Seed`. All 0 if Tu.Estate is empty.
std::vector<int> EstateClasses(double Seed, int N, const Tuning& Tu);

// Where and what she was when found: what a report is checked against.
struct Found
{
	bool bSet = false;
	double X = 0, Z = 0;   // sim metres, x east, z south
	int Cls = 0;
};

// Makes her a job of class `Cls` (0: as she is), from `Seed`: if what she has is less, one fault of exactly
// that class (one her kind can have, one the sim models, one dealt to wrecks) is dealt on top. Returns
// where she lies and what she now is. (A class-1 job with nothing wrong is dealt a quick fault, so every
// one has something to find.)
Found DealClass(const Subject& Of, int Cls, double Seed, const Tuning& Tu);

// A set of trucks in trouble made jobs of different classes: the classes shuffled by where they all lie,
// each one's fault by where she lies (Dead Iron dealJobs).
std::vector<Found> DealJobs(const std::vector<Subject>& Trucks, const Tuning& Tu);

// Whether a report on her may still be made or changed: she lies within LockFrom of where she was found.
bool ReportOpen(const DeadIronSim::TruckState& T, const Found& At, const Tuning& Tu);

// The team's reports, by truck (her id or contract tag). The host's: saved and replicated by the caller.
class Reports
{
public:
	struct Line
	{
		int Cls = 0;
		std::string By;
	};
	// A scout's report: she is a job of class Cls (0 takes it back). False (Why says why) if not taken:
	// she was never found, she has been moved, or Cls is not 0..4.
	bool Report(const std::string& Id, const DeadIronSim::TruckState& T, const Found& At, int Cls, const std::string& By, const Tuning& Tu,
				std::string* Why = nullptr);
	int Of(const std::string& Id) const;
	const Line* LineOf(const std::string& Id) const;
	// Whether the report on her was right: what she was when found.
	bool Good(const std::string& Id, const Found& At) const;
	void Forget(const std::string& Id);
	const std::map<std::string, Line>& All() const { return Lines; }
	void Clear() { Lines.clear(); }

private:
	std::map<std::string, Line> Lines;
};
} // namespace DeadIronSeverity
