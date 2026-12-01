// Her oil dipstick as it is drawn (the person, 1 Dec 2026: "dipstick should lift up and actually show the
// level of oil on it"), plain C++17, drawn by Fix/UDIFillerLook. Dead Iron's controls/Dipstick.ts: a
// steel blade 40 cm long with a ring to pull it by and its marks near its foot, LOW 3 cm and FULL 9 cm up.
// The oil wets it from the foot up to where the sump's level reaches (full: the FULL mark), fresh oil amber,
// old oil black.
//
// Drawn out (a left click), it lifts straight up out of its tube until its foot is clear, and stays there
// upright, its flat side turned to the one looking; put back, it goes straight back down (0.9.0, the person:
// "they seem to go diagonal once pulled out. Just have them lift vertically and then go back in").
//
// Its look (the person's photos of a real one): a thin steel blade with a pointed tip, the hatched band
// between its marks, a yellow collar (a taper up into a flange) and a yellow ring handle; and the oil on it a
// wet film round the blade with a drop hanging at the tip, glossy and see-through, darker as it ages (0.9.0:
// "oil should not be a yellow strip or a brown strip, it needs to look like fluid"). Units: cm, seconds, any
// frame with Up the truck's up; the shapes in the stick's own frame: z along it from the ring's foot (0) down
// to its tip (-Length), x across the blade, y through it.
#pragma once

#include "Kit/Fluids.h"
#include "Vehicle/VecMath.h"

namespace DeadIronFix
{
using DeadIronSim::V3;

namespace Dip
{
constexpr double Length = 40.0;     // the blade, the ring's foot to its tip
constexpr double Low = 3.0;         // the LOW mark, up from the tip
constexpr double Full = 9.0;        // the FULL mark
constexpr double PullTime = 0.7;    // all the way out (or back)
constexpr double Clear = 4.0;       // its tip this far over the tube's mouth once out
// The blade: an oval strip this wide and thick, pointed over its last TipLength.
constexpr double BladeWide = 0.55, BladeThick = 0.12, TipLength = 0.8;
// The collar: a taper from the blade up to a flange, then a short stem to the ring.
constexpr double CollarFoot = -2.8;      // where the taper starts on the blade
constexpr double FlangeFoot = -1.25, FlangeTop = -0.8, FlangeR = 0.85, StemR = 0.42;
// The ring handle (in the blade's plane), its foot sunk in the stem's top: through its tube's middle, and
// round it; its middle RingBig + RingLift over the root.
constexpr double RingBig = 1.55, RingSmall = 0.3, RingLift = 0.25;
// The oil's film over the blade, and the drop at its tip.
constexpr double Film = 0.045, DropR = 0.34;
}

// How wet the blade is from its tip (cm): the sump's level (DipstickMark, 1 = full) against the marks.
double WetLength(double OilMark);
// The words for a level as the marks read (the inset's).
const char* MarkWords(double OilMark);
// Its oil's colour: fresh amber to old black by how spent (0 .. 1, Drain's OilDirt). r, g, b 0 .. 1.
void OilColour(double Dirt, double& R, double& G, double& B);
// How see-through the oil on it is (the film's opacity, 0 clear .. 1 solid): fresh oil shows the steel
// through it, old oil hides it.
double OilOpacity(double Dirt);

// How far out it is (0 home, 1 out), moved on Dt toward out or home.
double StepOut(double Out, bool bWantOut, double Dt);

// Where it is at Out: Root is the ring's foot (the top of the collar's stem), Along the way from the tip up to
// the ring (unit: always her up), Face the way the blade's flat side looks (unit: toward the viewer).
struct DipPose
{
	V3 Root, Along, Face;
};
// Top: the tube's mouth; Up: her up; ToViewer: from the tube toward the one looking (any length; only
// its part across Up is used).
DipPose PoseAt(double Out, const V3& Top, const V3& Up, const V3& ToViewer);
// How high the ring's foot is over the tube's mouth when it is all the way out.
double OutHeight();

// Whether a look from Eye along Dir (unit) is at the stick as it stands Out (from the tube's mouth up to its
// ring), within Radius cm of it plus Spread cm a metre away, and how far along the look (T, cm). So a stick
// drawn out can be put back by looking at it, not only at its tube (0.9.0: "They do not go back in").
bool AimsAt(const V3& Eye, const V3& Dir, const V3& Top, const V3& Up, double Out, double Radius, double Spread, double& T);

// The stick's shapes (its own frame, above). Steel: the blade. Marks: the LOW and FULL rings and the hatching
// between them (dark, a hair proud of the blade). Handle: the collar and the ring (yellow).
void StickShape(DeadIronFluid::Geo& Steel, DeadIronFluid::Geo& Marks, DeadIronFluid::Geo& Handle);
// The oil on it, Wet cm up from its tip: a film round the blade thinning to nothing at its top, a drop at the
// tip. Empty when dry.
void OilShape(double Wet, DeadIronFluid::Geo& Out);
} // namespace DeadIronFix
