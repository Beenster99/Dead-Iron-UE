// What has to come off a vehicle, and in what order, before one of its parts can be taken off: worked out by
// the game's own teardown rules (Sim/Workshop/PartsRegister: a part's `under` list, what hangs `on` it, a
// bonnet to open, a corner to jack), on a vehicle as it comes. The workshop manuals (Tools/manual) print it on
// each job's page as "Remove first", and SimTest/Manuals checks every book still says what the game does.
// Plain C++17, no Unreal types.
#pragma once

#include <string>
#include <vector>

namespace DeadIronWorkshop
{
class Register;
}

namespace DeadIronManuals
{
struct Step
{
	enum class EKind { Open, Tip, Jack, Off };   // Tip: a cab that tips forward instead of a bonnet (the Drover)
	EKind Kind = EKind::Off;
	std::string Id;    // the part taken off, or the bonnet panel opened, or the wheel jacked
	bool bCrane = false;   // an Off over the hands' limit: on the engine crane
	// "off:headlampL", "open:bonnetL", "tip:cab", "jack:wheelFL" (how pages.json writes it).
	std::string Text() const;
	static bool Parse(const std::string& S, Step& Out);
};

// Everything to do, in order, before Id can be lifted off a vehicle as it comes. Error (and an empty list)
// when the rules can't free it.
std::vector<Step> RemoveFirst(const DeadIronWorkshop::Register& R, const std::string& Id, std::string* Error = nullptr);
// Plays Steps on a vehicle as it comes, undoing each part's fixings, and says whether Id can then come off
// (Why: what stopped it).
bool FreesIt(const DeadIronWorkshop::Register& R, const std::string& Id, const std::vector<Step>& Steps, std::string* Why = nullptr);
} // namespace DeadIronManuals
