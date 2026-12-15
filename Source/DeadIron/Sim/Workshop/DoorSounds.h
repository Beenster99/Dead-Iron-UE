// What a hinged door, bonnet, lid or tailgate sounds like, and when (Docs/Sound.md "Doors and bonnets").
// The person, 15 Dec 2026: "the close door noises dont actually slam when the door closes - they make a noise
// when you click the door. So a creak (when pressed) and a slam when closed would be better (assume the same for
// ALL doors with a variety of squeek and slam noises". So a click creaks it, whichever way it swings, and it slams
// only when its swing reaches shut. Four voices by the size of the panel, six takes of each
// (Data/Sounds/Workshop/door_{creak,slam}_<voice>_<n>.wav, Tools/sound/make_door_sounds.py).
#pragma once

#include <cstdint>
#include <string>

#include "Workshop/PartsRegister.h"

namespace DeadIronWorkshop
{
enum class EDoorVoice : uint8_t { Cab, Locker, Tail, Bonnet };

constexpr int DoorTakes = 6;

inline const char* DoorVoiceName(EDoorVoice V)
{
	switch (V)
	{
	case EDoorVoice::Locker: return "locker";
	case EDoorVoice::Tail: return "tail";
	case EDoorVoice::Bonnet: return "bonnet";
	default: return "cab";
	}
}

// A hinged place's voice: a bonnet, its side panels and a lid the bonnet's; a locker door the locker's; a
// tailgate, a tail door or window (drawn as body) and a trailer's rear doors the tail's; the rest (her cab doors,
// the Wayfarer's rear passenger doors) the cab's.
inline EDoorVoice DoorVoiceOf(const Place& P, bool bTrailer)
{
	if (P.Drawn == EDrawn::Bonnet || P.Drawn == EDrawn::Lid) return EDoorVoice::Bonnet;
	if (P.Id.rfind("locker", 0) == 0) return EDoorVoice::Locker;
	if (P.Drawn != EDrawn::Door || bTrailer) return EDoorVoice::Tail;
	return EDoorVoice::Cab;
}

// The file of a take ("door_creak_cab_3").
inline std::string DoorSoundName(bool bSlam, EDoorVoice V, int Take)
{
	return std::string(bSlam ? "door_slam_" : "door_creak_") + DoorVoiceName(V) + "_" + std::to_string(((Take % DoorTakes) + DoorTakes) % DoorTakes);
}

// It slams the moment its swing (0 shut .. 1 open) reaches shut from open, never while it stands shut.
inline bool DoorSlams(double Was, double Now) { return Was > 0.0 && Now <= 0.0; }

// A take not the last one heard (Pick: any 0..DoorTakes-2), so two presses in a row never sound the same.
inline int NextDoorTake(int Last, int Pick)
{
	const int T = ((Pick % (DoorTakes - 1)) + (DoorTakes - 1)) % (DoorTakes - 1);
	return (Last >= 0 && T >= Last) ? T + 1 : T;
}
} // namespace DeadIronWorkshop
