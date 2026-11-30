// DIAGNOSIS: for every fault a truck can really be found with, what it sounds and looks like, how to
// check for it, and how to put it right, in plain words for players. Two uses:
//
// - The help's "Diagnosing faults" section (Data/Help/Topics/diagnose*.md) says the same in full: each
//   fault here names the topic and the "## " heading that covers it (SimTest/Fix/diagnosis_test checks
//   every modelled fault has one, and that the topic and heading are there).
// - "What's wrong with her?" (F1 at or in a truck): the cheat. The game knows what is wrong with her, so
//   it writes a help page for this one truck, now: her faults in the order to see to them, each with the
//   exact steps, and her water and oil if she is low. HerFaultsTopic makes that page's text; the help
//   screen parses it like any topic file (Sim/Help).
//
// Plain C++17, no Unreal types. Docs/Diagnosis.md.
#pragma once

#include <string>
#include <vector>

namespace DeadIronFix
{
struct Diagnosis
{
	const char* Fault;    // the fault's id (Faults.h)
	const char* Name;     // what a player calls it: the "## " heading in Topic
	const char* Topic;    // the help topic that covers it (Data/Help/Topics/<Topic>.md)
	int Order;            // which to see to first: lower first (what stops her starting, then the rest)
	const char* Symptom;  // what she does, in one line
	const char* Cheat;    // what it is on THIS truck, said straight
	std::vector<const char*> Steps;   // what to do, in order ("{wheel}": the wheel's number, 1 first)
};

// Every fault the truck sim models, by Order.
const std::vector<Diagnosis>& Diagnoses();
const Diagnosis* DiagnosisOf(const std::string& Fault);

// One truck as the help sees her (on any machine: the fault ids come replicated in the fix view).
struct HerLook
{
	std::string Name;                    // "Ranger"
	std::vector<std::string> Faults;     // her faults now, by id (FaultsOf), any order
	double Water = 1;                    // her radiator, 0..1 (CoolantLevel)
	double Oil = 1;                      // on her dipstick, 0..1 (DipstickMark)
	bool bRunning = false;
	bool bStopPulled = false;            // the cab's stop knob out (a petrol engine's: her choke)
	bool bPetrol = false;                // a petrol engine: her stop knob is her choke (Docs/SparkPlugs.md)
	bool bMasterOff = false;             // the master switch off
};

// Below these she wants topping up (she is found at 45 % water and 55 % oil).
constexpr double LowWater = 0.8;
constexpr double LowOil = 0.75;

// Whether there is anything for the page to say: a fault, or low on water or oil.
bool HasTrouble(const HerLook& Her);

// The page's id and title, and its whole text as a help topic file (front matter and body).
constexpr const char* HerFaultsId = "her-faults";
constexpr const char* HerFaultsTitle = "What's wrong with her?";
std::string HerFaultsTopic(const HerLook& Her);

// "wheel2" -> 3 (the parts book's numbering, 1 first); 0 if the slot isn't a wheel.
int WheelNumber(const char* Slot);
} // namespace DeadIronFix
