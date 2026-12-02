// The special machines' observers for the fault-finding charts (Data/Diagnosis/machines.json, stage D5;
// Docs/Diagnosis.md "Special machines (D5)"): each does its test on a copy of the bench as a player does it
// and says what they'd find, through the same small classifiers the game's hands show (Sim/Fix/
// MachineRules.h, namespace Read), so the board, the solver and what is seen can't disagree. None reads
// her fault list: each reads the state of the part the test looks at (TruckState::FaultIn on its slot).
#include <algorithm>

#include "Diagnosis/Observe.h"
#include "Fix/MachineRules.h"

namespace DeadIronDiagnosis
{
namespace ObserveMachinesDetail
{
namespace M = DeadIronFix::Machine;

bool Tracked(const Bench& B) { return B.Spec && B.Spec->Tracked; }
bool Has(const Bench& B, const char* Slot) { return B.Spec && B.Spec->HasSlot(Slot); }
bool Fitted(const Bench& B, const char* Upgrade) { return std::find(B.Upgrades.begin(), B.Upgrades.end(), Upgrade) != B.Upgrades.end(); }
// The side a player looks at: the one with something wrong to see (the one that came off, sags, is hot).
int Side(const Bench& B) { return M::Read::TrackSide(B.T); }

std::string TrackLying(const Bench& B) { return Tracked(B) ? M::Read::TrackLying(B.T, Side(B)) : ""; }
std::string TrackSag(const Bench& B) { return Tracked(B) ? M::Read::SagAnswer(M::TrackSag(B.T, Side(B))) : ""; }
std::string TensionerHolds(const Bench& B) { return Tracked(B) ? M::Read::TensionerHolds(B.T, Side(B)) : ""; }
std::string SprocketTeeth(const Bench& B) { return Tracked(B) ? M::Read::SprocketTeeth(B.T, Side(B)) : ""; }
std::string HubHeat(const Bench& B) { return Tracked(B) ? M::Read::HubHeat(B.T) : ""; }
// Her engine running and the winch lever worked, a look under her at the PTO's shaft.
std::string PtoShaft(const Bench& B) { return Has(B, "pto") ? M::Read::PtoShaft(B.T) : ""; }
std::string WinchDrum(const Bench& B) { return Has(B, "winch") ? M::Read::WinchDrum(B.T, Fitted(B, "winchElectric")) : ""; }
std::string CableStrands(const Bench& B) { return Has(B, "winch") ? M::Read::CableStrands(B.T) : ""; }
std::string WinchSlip(const Bench& B) { return Has(B, "winch") ? M::Read::WinchSlip(B.T) : ""; }
std::string RamLook(const Bench& B) { return M::Read::RamLook(B.T); }
std::string CraneHold(const Bench& B) { return M::Read::CraneHold(B.T); }
std::string CraneLift(const Bench& B) { return M::Read::CraneLift(B.T); }
std::string LegsDrop(const Bench& B) { return M::Read::LegsDrop(B.T); }
std::string DrawbarPlay(const Bench& B) { return Has(B, "coupling") ? M::Read::DrawbarPlay(B.T) : ""; }
std::string PlugPins(const Bench& B) { return Has(B, "trailerPlug") ? M::Read::PlugPins(B.T) : ""; }
std::string AirHiss(const Bench& B) { return M::Read::AirHissAt(B.T); }
std::string KitFuse(const Bench& B) { return M::Read::KitFuse(B.T); }
} // namespace ObserveMachinesDetail

void AddMachineObservers(ObserverTable& T)
{
	using namespace ObserveMachinesDetail;
	T.Add("track-lying", &TrackLying);
	T.Add("track-sag", &TrackSag);
	T.Add("tensioner-holds", &TensionerHolds);
	T.Add("sprocket-teeth", &SprocketTeeth);
	T.Add("hub-heat", &HubHeat);
	T.Add("pto-shaft", &PtoShaft);
	T.Add("winch-drum", &WinchDrum);
	T.Add("cable-strands", &CableStrands);
	T.Add("winch-slip", &WinchSlip);
	T.Add("ram-look", &RamLook);
	T.Add("crane-hold", &CraneHold);
	T.Add("crane-lift", &CraneLift);
	T.Add("legs-drop", &LegsDrop);
	T.Add("drawbar-play", &DrawbarPlay);
	T.Add("plug-pins", &PlugPins);
	T.Add("air-hiss", &AirHiss);
	T.Add("kit-fuse", &KitFuse);
}
} // namespace DeadIronDiagnosis
