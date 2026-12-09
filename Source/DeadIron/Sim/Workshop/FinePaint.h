// The fine work mask (the person, 1 Dec 2026: "fine spray ... beautiful surface being revealed", like the
// restoration clip): what has been blasted, primed and painted, about a millimetre at a time, painted into
// a texture laid over the part by its own unwrap (UV channel 3, Tools/vehicles/ue_import_vehicles.py).
// Plain C++17 so it is tested in SimTest/Workshop; the Unreal side (Workshop/DIWorkPaint) does the same
// sums on the GPU, in M_WorkBrush (Tools/ue_build_workshop.py), whose constants SimTest checks match.
//
// The coarse work map (WorkMap, 2 cm points) stays the rules: what is done, the 80 % that finishes a part,
// what is saved and sent. This is only how it looks: every machine paints its own from the jets it draws
// (everyone's firing and aim are replicated), and takes whole layers from the work map when it fills
// (a part finished at 80 % shows done everywhere) or when it first sees a part (a part done before).
//
//   UvRaster   the part's surface laid flat: for each texel of the mask, the point of the part it covers
//              and which way that faces (its triangles rasterised in UV space, then grown a few texels
//              past their edges so nothing shows a seam).
//   Brush      one frame of a jet on it: how much each texel gets. A soft round spot where the cone meets
//              the surface (Gaussian across the jet, its width growing with distance), only on faces
//              towards the nozzle, a little grainy at its edge as grit or droplets land.
//   Lay        what that does to a texel's layers (r bare, g primer, b paint, each 0..1): the blast cuts
//              to steel and strips what was over it; primer and paint build up pass by pass.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "Vehicle/VecMath.h"

namespace DeadIronWorkshop
{
using DeadIronSim::V3;

namespace FinePaint
{
// About a millimetre a texel on a door, never more than 2048 square (16 MB of mask, two of them).
constexpr double TexelCm = 0.1;
constexpr int MinRes = 256;
constexpr int MaxRes = 2048;
constexpr int Grow = 4;                   // texels a chart is grown past its edge

// The mask's size for a part with this much surface (cm^2) on its unwrap (which fills about 70 % of it).
int ResFor(double AreaCm2);

struct Texel
{
	V3 P, N;            // the part's own frame, cm
	bool bOn = false;   // on the surface
};

// Its triangles (positions and normals in its frame, UVs 0..1) laid into a Res x Res grid.
std::vector<Texel> UvRaster(const std::vector<V3>& Pos, const std::vector<V3>& Nrm, const std::vector<double>& U, const std::vector<double>& V,
	const std::vector<uint32_t>& Idx, int Res);

// The jet (all in the part's frame, cm).
struct Jet
{
	V3 Nozzle, Dir;      // Dir unit
	double Tan = 0.1;    // the cone's half-width over distance
	double Reach = 280;  // cm: nothing past this (M_WorkBrush's "along > 280.0"; parts go 2.4 m off: 0.11.0)
	double Rate = 1.0;   // how fast it builds, a share a second at the spot's middle
};

// The blaster and the guns: the blaster's cone is tight and cuts fast; the guns spread wider and build
// more slowly (two or three passes over a spot to cover it), as the clip's do.
Jet Blaster(const V3& Nozzle, const V3& Dir);
Jet Gun(const V3& Nozzle, const V3& Dir);
Jet PrimerGun(const V3& Nozzle, const V3& Dir);   // the gun's fan at primer's slower build

// How much texel T gets in Dt (0..1): the spot's Gaussian across the jet, only on a face towards the
// nozzle, a hair grainy (Grain: a 0..1 hash of where it is and when).
double Amount(const Jet& J, const Texel& T, double Dt, double Grain);

enum class ELayer : uint8_t { Blast, Prime, Paint };

struct Layers
{
	double Bare = 0, Primer = 0, Paint = 0;
};
// K of a pass laid on L.
Layers Lay(Layers L, ELayer What, double K);

// Constants M_WorkBrush uses (SimTest checks the material's text carries the same numbers).
constexpr double BlastTan = 0.07;     // a 4 degree half-angle: a 10 cm spot at 70 cm, as a hand blaster
constexpr double GunTan = 0.16;       // a 9 degree fan
// (0.13.0, the person: "The spinning of the object and the spray needs to be quicker": 6 to 9, the middle of the
// spot bare in about a ninth of a second; "The primer seemed to go on far too quickly": primer its own, slower
// rate, a coat in two or three steady passes.)
constexpr double BlastRate = 9.0;     // the middle of the spot bare in about a ninth of a second
constexpr double GunRate = 2.2;       // a pass at an easy pace lays most of a coat of colour
constexpr double PrimeRate = 1.0;     // primer: a pass lays under half a coat, it builds up over a few
constexpr double StripRate = 2.0;     // the blast takes primer and paint off twice as fast as it bares

// The spot a jet lays at Along cm from its nozzle, as the HUD's ring shows it (cm): two of its Gaussian's widths,
// out to where it lays an eighth of its middle's (0.13.0, the person: the ring must match where it hits).
inline double SpotRadius(double Along, bool bBlast) { return 2.0 * std::max(0.5, Along * (bBlast ? BlastTan : GunTan)); }
} // namespace FinePaint
} // namespace DeadIronWorkshop
