// Her oil dipstick as it is drawn (the person, 1 Dec 2026: "dipstick should lift up and actually show the
// level of oil on it"), plain C++17, drawn by Fix/UDIFillerLook. Dead Iron's controls/Dipstick.ts: a
// steel blade 40 cm long with an orange ring to pull it by and two notches near its foot, LOW 3 cm and
// FULL 9 cm up. The oil wets it from the foot up to where the sump's level reaches (full: the FULL notch),
// fresh oil amber, old oil black.
//
// Drawn out (a left click), it is pulled straight up out of its tube, then turned side on and held up in
// front of the one looking, a little tipped, foot down, so the wet end and the notches can be read. Put
// back, the same played backwards. Units: cm, seconds, any frame with Up the truck's up.
#pragma once

#include "Vehicle/VecMath.h"

namespace DeadIronFix
{
using DeadIronSim::V3;

namespace Dip
{
constexpr double Length = 40.0;     // the blade, ring to foot
constexpr double Low = 3.0;         // the LOW notch, up from the foot
constexpr double Full = 9.0;        // the FULL notch
constexpr double PullTime = 0.9;    // all the way out and up to look at (or back)
constexpr double PullShare = 0.55;  // of which the straight pull out of the tube
constexpr double Clear = 4.0;       // its foot this far over the tube's top once out
constexpr double Toward = 14.0;     // held this far toward the one looking
constexpr double Tip = 0.42;        // how far its foot drops below level, held up (radians from level)
}

// How wet the blade is from its foot (cm): the sump's level (DipstickMark, 1 = full) against the notches.
double WetLength(double OilMark);
// The words for a level as the notches read (the inset's).
const char* MarkWords(double OilMark);
// Its oil's colour: fresh amber to old black by how spent (0 .. 1, Drain's OilDirt). r, g, b 0 .. 1.
void OilColour(double Dirt, double& R, double& G, double& B);

// How far out it is (0 home, 1 held up to read), moved on Dt toward out or home.
double StepOut(double Out, bool bWantOut, double Dt);

// Where it is at Out: Root is the ring's foot (the top of the blade), Along the way from the foot up to
// the ring (unit), Face the way the blade's flat side looks (unit: toward the viewer once out).
struct DipPose
{
	V3 Root, Along, Face;
};
// Top: the tube's mouth; Up: her up; ToViewer: from the tube toward the one looking (any length; only
// its part across Up is used).
DipPose PoseAt(double Out, const V3& Top, const V3& Up, const V3& ToViewer);
} // namespace DeadIronFix
