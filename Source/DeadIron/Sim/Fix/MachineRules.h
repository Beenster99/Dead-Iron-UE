// SPECIAL MACHINES' FAULTS (fault-finding stage D5): the rules for what a fault on a tank's tracks, a
// winch, its power take-off, a crane, its legs, a trailer and a fitted upgrade does, what can be seen,
// heard and measured of it, and what hands and a new spare do to it. Plain C++17, header only (no Unreal
// types, nothing to add to any build list): the truck sim's winch (Sim/Recovery), the crane (Sim/
// VehicleUpgrades/TruckCrane), the board's observers (Sim/Diagnosis/ObserveMachines.cpp) and the game's
// hands (Fix/DIMachineHands) all read the same numbers from here, so they can't disagree.
//
// As everywhere in Sim/Fix, nothing here knows which fault she "has": each rule reads the state of a
// part (TruckState::FaultIn on its slot) and the quantities follow from it. The faults themselves (how
// each is dealt, and whether she has it) are Sim/Fix/MachineFaults.inl, part of Faults().
//
// Where each lives (TruckState::Fit, by slot):
//   tracks (the Thane)   trackL/trackR: thrown, broken, seized (Dead Iron's own; Truck.cpp steps them)
//                        tensionerL/R: leaking (its grease ram won't hold: the track goes slack)
//                        sprocketL/R: worn (hooked teeth: the track jumps them pulling hard)
//   winch (front)        winch: shearPin, clutch (its safety clutch slips early), frayed (the cable),
//                        solenoid (an electric winch's: clicks, nothing turns)
//   power take-off       pto: selector (the PTO's selector fork worn: its lever goes in, nothing turns)
//   crane, davit, boom   the crane upgrade's own place (upg_<id>): ramSeal (the boom creeps down under a
//                        load), pump (it lifts only part of its rating, whining)
//   stabiliser legs      the legs upgrade's place: valve (their control valve stuck: they won't come down)
//   trailer              coupling: worn (her towing eye's bush worn oval: a clunk at every pull and stop)
//                        trailerPlug: corroded (green pins: her lamps stay dark)
//   air (compressor)     upg_compressor: airLeak (a split palm coupling: the tank never fills)
//   kit lamps            upg_<lamp>: fuse (the kit's in-line fuse blown: its lamps stay dark)
//
// Docs/Diagnosis.md "Special machines (D5)".
#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "Vehicle/Truck.h"

namespace DeadIronFix
{
namespace Machine
{
using DeadIronSim::TruckState;

inline const char* Side(const char* Left, const char* Right, int S) { return S ? Right : Left; }
inline const char* TrackSlot(int S) { return Side("trackL", "trackR", S); }
inline const char* TensionerSlot(int S) { return Side("tensionerL", "tensionerR", S); }
inline const char* SprocketSlot(int S) { return Side("sprocketL", "sprocketR", S); }

// The crane upgrades (each its own place, upg_<id>) and the legs that steady them: a crane fault is on
// whichever of these is on her (Data/VehicleUpgrades/upgrades.json, "crane" and "legs" blocks).
inline const std::vector<std::string>& CranePlaces()
{
	static const std::vector<std::string> L = {"upg_loadingCrane", "upg_heavyCrane", "upg_partsDavit", "upg_surveyorJib", "upg_longBoom", "upg_twinBoom", "upg_aFrame"};
	return L;
}
inline const std::vector<std::string>& LegPlaces()
{
	static const std::vector<std::string> L = {"upg_stabiliserLegs", "upg_outriggers"};
	return L;
}
// The lamp kits: each has an in-line fuse of its own on its feed.
inline const std::vector<std::string>& LampPlaces()
{
	static const std::vector<std::string> L = {"upg_spotLamps", "upg_floodLamps", "upg_roofLampBar", "upg_workLamps", "upg_searchlight", "upg_spotlightRing"};
	return L;
}
constexpr const char* CompressorPlace = "upg_compressor";

// The most of a fault over a list of places (those on her: a place with nothing in it reads 0).
inline double MostOf(const TruckState& T, const std::vector<std::string>& Places, const char* Fault)
{
	double M = 0;
	for (const std::string& P : Places) M = std::max(M, T.FaultIn(P.c_str(), Fault));
	return M;
}
inline void SetOn(TruckState& T, const std::vector<std::string>& Places, const char* Fault, double Amount)
{
	for (const std::string& P : Places) T.SetFault(P.c_str(), Fault, Amount);
}

// ---------------------------------------------------------------------------------------------------
// TRACKS

// How far her top run sags midway between sprocket and idler (m), as a straight edge laid along the
// guard shows it: a tight track a few centimetres, a slack one a hand's breadth or more. -1: the track
// is off her (thrown or parted), nothing to measure.
constexpr double TightSag = 0.03, SlackSag = 0.13, SagLimit = 0.07;
inline double TrackSag(const TruckState& T, int S)
{
	if (T.FaultIn(TrackSlot(S), "thrown") > 0 || T.FaultIn(TrackSlot(S), "broken") > 0) return -1;
	return T.Slack[S] ? SlackSag : TightSag;
}
inline bool TrackOff(const TruckState& T, int S) { return T.FaultIn(TrackSlot(S), "thrown") > 0 || T.FaultIn(TrackSlot(S), "broken") > 0; }
inline bool TrackParted(const TruckState& T, int S) { return T.FaultIn(TrackSlot(S), "broken") > 0; }

// A sprocket's teeth as seen: square-topped when sound, hooked and sharp when worn.
inline bool SprocketHooked(const TruckState& T, int S) { return T.FaultIn(SprocketSlot(S), "worn") > 0; }
// A worn sprocket lets a slack track ride off sooner: its StepTracks throw time is this share.
constexpr double WornThrowShare = 0.5;
inline double ThrowTimeShare(const TruckState& T, int S) { return SprocketHooked(T, S) ? WornThrowShare : 1.0; }

// Her road wheels' hubs felt after a run: a seized one is dragged under its track and gets hot.
inline bool HubHot(const TruckState& T, int S) { return !TrackOff(T, S) && T.FaultIn(TrackSlot(S), "seized") > 0; }

// The spanner on a track's tensioner (the grease ram's valve on the idler's arm): slackened lets the idler
// back so the track can be walked on or off; tightened takes it up. A leaking ram won't hold: grease weeps
// out and the idler creeps back. Returns "" when done, else why not, in the hands' words.
inline std::string SetTensioner(TruckState& T, int S, bool bTight)
{
	if (S < 0 || S > 1) return "no track there";
	if (T.IsGone(TensionerSlot(S))) return "her tensioner is off";
	if (!bTight)
	{
		if (T.Slack[S]) return "it's slack already";
		T.Slack[S] = true;
		return std::string();
	}
	if (TrackOff(T, S)) return TrackParted(T, S) ? "the track has parted: a new link first, then walk it on" : "the track is off its sprocket: walk it back on slack first (slowly forward in first)";
	if (T.FaultIn(TensionerSlot(S), "leaking") > 0) return "grease weeps out round the ram: it won't hold. A new tensioner";
	if (!T.Slack[S]) return "it's tight already";
	T.Slack[S] = false;
	return std::string();
}

// Penetrating oil on a side's road wheels' hubs: a seized one's bearing loosens to OilFrees of its grip
// (Dead Iron's track.oilFrees), and driving her to and fro then wears it free (StepMachines).
inline bool OilRoadWheels(TruckState& T, int S, double OilFrees)
{
	const double Seized = T.FaultIn(TrackSlot(S), "seized");
	if (Seized <= 0 || T.FaultIn(TrackSlot(S), "oiled") > 0) return false;
	T.SetFault(TrackSlot(S), "seized", Seized * OilFrees);
	T.SetFault(TrackSlot(S), "oiled", 1);
	return true;
}
// How fast an oiled road wheel wears free as the track runs over it (of its grip a metre).
constexpr double OiledWearsFree = 0.012;

// ---------------------------------------------------------------------------------------------------
// THE WINCH AND ITS POWER TAKE-OFF (the front winch: her rear winch, an upgrade, has its own gear)

// Whether her PTO's output shaft turns with the winch lever worked and her engine running (the shaft is
// seen under her, between gearbox and winch): a worn selector fork never engages it.
inline bool PtoTurns(const TruckState& T) { return T.Engine.Running && T.FaultIn("pto", "selector") <= 0; }
// Whether the front winch's drum is driven at all: an engine-driven one through the PTO and its shear pin
// (a sheared pin: the shaft spins, the drum doesn't); an electric one by its solenoid (burnt: it clicks).
inline bool WinchDriven(const TruckState& T, bool bElectric)
{
	if (bElectric) return T.FaultIn("winch", "solenoid") <= 0;
	return T.FaultIn("winch", "shearPin") <= 0 && T.FaultIn("pto", "selector") <= 0;
}
// The share of her winch's rated pull it holds before something gives: a worn safety clutch slips early
// (the drum squeals round); a frayed cable stretches and pings, strands parting, long before its rating.
inline double WinchHold(const TruckState& T)
{
	const double Clutch = 1 - 0.65 * T.FaultIn("winch", "clutch");
	const double Cable = 1 - 0.55 * T.FaultIn("winch", "frayed");
	return std::clamp(std::min(Clutch, Cable), 0.1, 1.0);
}
// Where it gives: the drum slipping (the clutch) or the cable stretching (frayed).
inline bool WinchClutchSlips(const TruckState& T) { return T.FaultIn("winch", "clutch") > 0; }
inline bool CableFrayed(const TruckState& T) { return T.FaultIn("winch", "frayed") > 0; }
// What a pull against a post shows, for the slip test: the share of rating it held.
constexpr double WinchSlipTest = 0.8; // a sound winch holds this share of its rating without slipping

// ---------------------------------------------------------------------------------------------------
// CRANES, DAVITS AND BOOMS, AND THEIR LEGS

// The share of its rating her crane's pump lifts (a worn pump can't make the pressure: it whines and stalls).
inline double CraneLiftShare(const TruckState& T) { return 1 - 0.55 * MostOf(T, CranePlaces(), "pump"); }
// How fast the hook creeps down with a load on it (m/s at its full rating; less with less on): a leaking
// ram seal lets the oil by, and the boom sinks.
constexpr double CreepAtRating = 0.012;
inline double CraneCreep(const TruckState& T, double LoadShare)
{
	return CreepAtRating * MostOf(T, CranePlaces(), "ramSeal") * std::clamp(LoadShare, 0.0, 1.0);
}
// Her ram as seen: wet with hydraulic oil down its rod (a leaking seal), or dry.
inline bool RamOily(const TruckState& T) { return MostOf(T, CranePlaces(), "ramSeal") > 0; }
// Whether her legs come down when their valve is worked (stuck: they don't move, the pump labours).
inline bool LegsWork(const TruckState& T) { return MostOf(T, LegPlaces(), "valve") <= 0; }

// ---------------------------------------------------------------------------------------------------
// TRAILERS

// The play in her coupling (m), felt rocking the drawbar on its pin with her coupled: a worn towing eye's
// bush is oval and the bar clunks back and forth.
constexpr double SoundPlay = 0.002, WornPlay = 0.018;
inline double CouplingPlay(const TruckState& T) { return SoundPlay + (WornPlay - SoundPlay) * T.FaultIn("coupling", "worn"); }
// Whether her lamps light from her tug's switch (the plug's pins green with corrosion: nothing gets through).
inline bool TrailerLampsLight(const TruckState& T) { return T.FaultIn("trailerPlug", "corroded") <= 0; }
inline bool PlugGreen(const TruckState& T) { return T.FaultIn("trailerPlug", "corroded") > 0; }

// ---------------------------------------------------------------------------------------------------
// FITTED UPGRADES

// The compressor's tank (share of full it reaches, running): a split palm coupling lets it out as fast as
// it comes in (a hiss at the coupling), so air horns, the tyre pressure kit and trailer air brakes starve.
inline double AirTankFull(const TruckState& T) { return T.FaultIn(CompressorPlace, "airLeak") > 0 ? 0.15 : 1.0; }
inline bool AirHiss(const TruckState& T) { return T.Engine.Running && T.FaultIn(CompressorPlace, "airLeak") > 0; }
// Whether a lamp kit lights on its switch: its in-line fuse blown, not (her own lamps are not on it).
inline bool KitLampLit(const TruckState& T, const std::string& Place) { return T.FaultIn(Place.c_str(), "fuse") <= 0; }
inline bool AnyKitFuseBlown(const TruckState& T) { return MostOf(T, LampPlaces(), "fuse") > 0; }
// The share an upgrade still works with, for its faults (multiplies its effect where its effect is used:
// the lamps it lights, the air it gives). 1 for one with nothing wrong.
inline double UpgradeWorks(const TruckState& T, const std::string& Place)
{
	if (Place == CompressorPlace) return T.FaultIn(CompressorPlace, "airLeak") > 0 ? 0.0 : 1.0;
	for (const std::string& L : LampPlaces())
		if (L == Place) return KitLampLit(T, Place) ? 1.0 : 0.0;
	return 1.0;
}

// ---------------------------------------------------------------------------------------------------
// SPARES: a new one fitted where it goes mends the fault it is for (Data/Kit/items.json "spare" items,
// each a Blender model: Tools/tools/blender_machine_spares.py). Side: 0 left, 1 right for a track's; Place:
// the upgrade's place for a crane's, legs' or lamp kit's (or "" for whichever has the fault).

struct SpareFor
{
	const char* Item;   // the kit item
	const char* Slot;   // its slot ("" : by side or place)
	const char* Fault;  // what it mends
	const char* Name;   // the part, in words
};
inline const std::vector<SpareFor>& Spares()
{
	static const std::vector<SpareFor> L = {
		{"trackLink", "", "broken", "track link and pin"},
		{"tensioner", "", "leaking", "track tensioner"},
		{"sprocketRing", "", "worn", "sprocket ring"},
		{"shearPin", "winch", "shearPin", "winch shear pin"},
		{"winchClutch", "winch", "clutch", "winch safety clutch"},
		{"winchCable", "winch", "frayed", "winch cable"},
		{"winchSolenoid", "winch", "solenoid", "winch solenoid pack"},
		{"ptoSelector", "pto", "selector", "PTO selector fork"},
		{"ramSeals", "", "ramSeal", "crane ram seal kit"},
		{"cranePump", "", "pump", "crane hydraulic pump"},
		{"legValve", "", "valve", "leg control valve"},
		{"trailerPlug", "trailerPlug", "corroded", "seven-pin trailer plug"},
		{"towEye", "coupling", "worn", "towing eye"},
		{"airCoupling", CompressorPlace, "airLeak", "air line palm coupling"},
		{"kitFuse", "", "fuse", "in-line fuse holder"},
	};
	return L;
}
inline const SpareFor* SpareOf(const std::string& Item)
{
	for (const SpareFor& S : Spares())
		if (Item == S.Item) return &S;
	return nullptr;
}
// The slots a spare can go in on her (by side for a track's, the places for a crane's, legs' or lamps').
inline std::vector<std::string> SpareSlots(const SpareFor& S)
{
	const std::string It = S.Item;
	if (It == "trackLink") return {"trackL", "trackR"};
	if (It == "tensioner") return {"tensionerL", "tensionerR"};
	if (It == "sprocketRing") return {"sprocketL", "sprocketR"};
	if (It == "ramSeals" || It == "cranePump") return CranePlaces();
	if (It == "legValve") return LegPlaces();
	if (It == "kitFuse") return LampPlaces();
	return {S.Slot};
}
// The spare fitted at a slot: mends its fault there. A new track link joins a parted track (it is still
// off: walk it on); a new tensioner holds once tightened (it goes in slack). "" when done, else why not.
inline std::string FitSpare(TruckState& T, const std::string& Item, const std::string& Slot)
{
	const SpareFor* S = SpareOf(Item);
	if (!S) return "that isn't a spare for her";
	const std::vector<std::string> Ok = SpareSlots(*S);
	if (std::find(Ok.begin(), Ok.end(), Slot) == Ok.end()) return std::string("that ") + S->Name + " doesn't go there";
	if (T.IsGone(Slot.c_str())) return "nothing there to fit it to";
	if (T.FaultIn(Slot.c_str(), S->Fault) <= 0) return std::string("her ") + S->Name + " is sound: keep the spare";
	T.SetFault(Slot.c_str(), S->Fault, 0);
	// A crane's ram and pump, the legs' valve and the lamp kits' fuse are one system however many of its
	// places she has fitted (the fault is dealt on all of them): the one spare mends it.
	if (Item == "ramSeals" || Item == "cranePump" || Item == "legValve" || Item == "kitFuse")
		for (const std::string& P : Ok)
			if (!T.IsGone(P.c_str())) T.SetFault(P.c_str(), S->Fault, 0);
	if (Item == "trackLink") T.SetFault(Slot.c_str(), "thrown", 1);
	if (Item == "tensioner") T.Slack[Slot == "tensionerR" ? 1 : 0] = true;
	return std::string();
}

// ---------------------------------------------------------------------------------------------------
// READINGS: each check of the board's machines chart (Data/Diagnosis/machines.json) as a small pure
// classifier, giving the check's answer id. The board's observers (Sim/Diagnosis/ObserveMachines.cpp)
// and the game's hands (Fix/DIMachineHands, when the player really does the test) both call these, so
// the board, the solver and what is seen can't disagree. Side: the side the player looks at (the
// observers ask about the side with something wrong, as a player would look at the one that came off).

namespace Read
{
// Which side to look at: the one with something wrong, else the left.
inline int TrackSide(const TruckState& T)
{
	for (int S = 0; S < 2; S++)
		if (TrackOff(T, S) || T.Slack[S] || SprocketHooked(T, S) || HubHot(T, S) || T.FaultIn(TensionerSlot(S), "leaking") > 0) return S;
	return 0;
}
// "track-lying": on, off-whole (off its sprocket in one piece), parted.
inline const char* TrackLying(const TruckState& T, int S)
{
	if (TrackParted(T, S)) return "parted";
	return TrackOff(T, S) ? "off-whole" : "on";
}
// "track-sag": few-cm (tight), hand-breadth (slack), off (nothing to measure).
inline const char* SagAnswer(double SagM)
{
	if (SagM < 0) return "off";
	return SagM > SagLimit ? "hand-breadth" : "few-cm";
}
// "tensioner-holds": holds, weeps (a leaking ram won't hold), track-off (can't be taken up with it off).
inline const char* TensionerHolds(const TruckState& T, int S)
{
	if (TrackOff(T, S)) return "track-off";
	return T.FaultIn(TensionerSlot(S), "leaking") > 0 ? "weeps" : "holds";
}
// "sprocket-teeth": square, hooked.
inline const char* SprocketTeeth(const TruckState& T, int S) { return SprocketHooked(T, S) ? "hooked" : "square"; }
// "hub-heat": all-warm, one-side-hot.
inline const char* HubHeat(const TruckState& T) { return HubHot(T, 0) || HubHot(T, 1) ? "one-side-hot" : "all-warm"; }
// "pto-shaft": turns, still (engine running, the winch lever worked).
inline const char* PtoShaft(const TruckState& T) { return T.FaultIn("pto", "selector") > 0 ? "still" : "turns"; }
// "winch-drum": turns, still, clicks (an electric one's dead solenoid).
inline const char* WinchDrum(const TruckState& T, bool bElectric)
{
	if (bElectric) return T.FaultIn("winch", "solenoid") > 0 ? "clicks" : "turns";
	return WinchDriven(T, false) ? "turns" : "still";
}
// "cable-strands": sound, broken-strands.
inline const char* CableStrands(const TruckState& T) { return CableFrayed(T) ? "broken-strands" : "sound"; }
// "winch-slip": a pull against a post at WinchSlipTest of its rating: holds, drum-slips, cable-pings.
inline const char* WinchSlip(const TruckState& T)
{
	if (WinchHold(T) >= WinchSlipTest) return "holds";
	return CableFrayed(T) && (1 - 0.55 * T.FaultIn("winch", "frayed")) <= (1 - 0.65 * T.FaultIn("winch", "clutch")) ? "cable-pings" : "drum-slips";
}
// "ram-look": dry, oily.
inline const char* RamLook(const TruckState& T) { return RamOily(T) ? "oily" : "dry"; }
// "crane-hold": a load hung on the hook for a minute: holds, creeps (more than a centimetre).
inline const char* CraneHold(const TruckState& T) { return CraneCreep(T, 0.8) * 60 > 0.01 ? "creeps" : "holds"; }
// "crane-lift": its test load at the rating plate's reach (legs down if she has them): lifts, stalls.
inline const char* CraneLift(const TruckState& T) { return CraneLiftShare(T) >= 0.9 && LegsWork(T) ? "lifts" : "stalls"; }
// "legs-drop": drop, stay-up.
inline const char* LegsDrop(const TruckState& T) { return LegsWork(T) ? "drop" : "stay-up"; }
// "drawbar-play": tight, clunks (the drawbar rocked on its pin, coupled).
inline const char* DrawbarPlay(const TruckState& T) { return CouplingPlay(T) > 0.008 ? "clunks" : "tight"; }
// "plug-pins": bright, green.
inline const char* PlugPins(const TruckState& T) { return PlugGreen(T) ? "green" : "bright"; }
// "trailer-lamps": lit, dark (her tug's lamps on).
inline const char* TrailerLamps(const TruckState& T) { return TrailerLampsLight(T) ? "lit" : "dark"; }
// "air-hiss": none, hiss (listening at the compressor, her engine running).
inline const char* AirHissAt(const TruckState& T) { return T.FaultIn(CompressorPlace, "airLeak") > 0 ? "hiss" : "none"; }
// "kit-fuse": clear, blackened (the lamp kit's fuse holder looked at).
inline const char* KitFuse(const TruckState& T) { return AnyKitFuseBlown(T) ? "blackened" : "clear"; }
} // namespace Read

// ---------------------------------------------------------------------------------------------------
// EACH TICK (the host, after her steps)

// What the machines did this tick, for the sound layers (Fix/DIMachineFaults: each an extra sound over her
// own, never in place of one: the person's rule, Docs/Diagnosis.md).
enum EMachineEvent : uint32_t
{
	MvJump = 1u << 0,     // a worn sprocket's teeth jumped under her track: a hard clack
	MvHiss = 1u << 1,     // air leaking at the compressor's coupling (running)
	MvFreed = 1u << 2,    // an oiled road wheel turned free
	MvClunk = 1u << 3,    // a worn towing eye took up its play
};

struct MachineTick
{
	double PullTime[2] = {0, 0}; // how long each side has been pulling hard on a worn sprocket (s)
};

constexpr double JumpEvery = 2.2;   // s of hard pulling between a worn sprocket's jumps
inline uint32_t StepMachines(TruckState& T, MachineTick& M, double Dt)
{
	uint32_t Ev = 0;
	const bool Tracked = T.Spec && T.Spec->Tracked;
	for (int S = 0; Tracked && S < 2; S++)
	{
		// A leaking tensioner's ram creeps back: the track is slack again.
		if (T.FaultIn(TensionerSlot(S), "leaking") > 0 && !TrackOff(T, S)) T.Slack[S] = true;
		// A worn sprocket jumps its teeth under the track when she pulls hard in gear.
		const bool Hard = SprocketHooked(T, S) && !TrackOff(T, S) && T.Engine.Running && T.Gear != 0 && T.Throttle > 0.6 && std::fabs(T.Speed) < 3.0;
		M.PullTime[S] = Hard ? M.PullTime[S] + Dt : 0;
		if (M.PullTime[S] > JumpEvery)
		{
			M.PullTime[S] = 0;
			Ev |= MvJump;
		}
		// An oiled seized road wheel wears free as the track runs over it.
		const double Seized = T.FaultIn(TrackSlot(S), "seized");
		if (Seized > 0 && T.FaultIn(TrackSlot(S), "oiled") > 0)
		{
			const double Left = std::max(0.0, Seized - OiledWearsFree * std::fabs(T.Speed) * Dt);
			T.SetFault(TrackSlot(S), "seized", Left);
			if (Left <= 0)
			{
				T.SetFault(TrackSlot(S), "oiled", 0);
				Ev |= MvFreed;
			}
		}
	}
	if (AirHiss(T)) Ev |= MvHiss;
	return Ev;
}
} // namespace Machine
} // namespace DeadIronFix
