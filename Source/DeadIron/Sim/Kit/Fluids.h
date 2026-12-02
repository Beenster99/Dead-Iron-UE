// The cans fluids come in, drawn so you can see how full they are, and the fluid sloshing in them
// (the person, 2026-11-30: "make the fluid (oil and water) slosh about in the semi-transparent
// container (same as Torque Shed UE)"). Ported from the person's Torque Shed UE
// (Source/TorqueShedProto/Shed/TorqueFluidModels.cpp): lathed and lofted shapes built at run time, no
// imported models. Plain C++17, no Unreal types; the game draws them in Kit/DIFluidCan and
// Fix/DIFillerCap, SimTest/Fluids checks them.
//
// The plastic is see-through and the fluid inside is a solid that the material cuts off flat at its
// surface, a plane the game tips every frame against how the can is swung (Slosh) and raises and lowers
// with the level (SurfaceHeight). The liquid is always a wall's thickness inside the plastic, so the two
// never fight for the same pixels (the person: keep a close eye on z-fighting).
//
// Units: cm. A can's frame: x its front (the spout's side), y across, z up, its bottom's middle at 0.
#pragma once

#include <string>
#include <vector>

namespace DeadIronFluid
{
struct Vec
{
	double X = 0.0, Y = 0.0, Z = 0.0;
};

// A mesh: positions, normals (out of the surface), UVs, a label mask per vertex (the shell's printed
// label where it is 1) and triangles (three indices each) wound so that Unreal sees their front face on
// the side their normals point to.
struct Geo
{
	std::vector<Vec> P, N;
	std::vector<float> U, V, Label;
	std::vector<int> T;
	int Add(const Vec& Pos, const Vec& Nrm, float Uu, float Vv, float L = 0.0f);
	void Tri(int A, int B, int C);
	int Triangles() const { return int(T.size() / 3); }
	bool Empty() const { return T.size() < 3; }
};

// One cross-section of a lofted shape: a superellipse (Exp 2 an ellipse, 4-6 a rounded rectangle) of
// half sizes A (along x) and B (along y), at height Z, its middle at (OffX, OffY).
struct Ring
{
	double Z = 0.0, A = 1.0, B = 1.0, Exp = 2.0, OffX = 0.0, OffY = 0.0;
};

enum class EShape
{
	None,
	JerryCan,    // diesel: a plastic jerry can, a bridge handle on top, the spout at the front corner
	WaterBottle, // water: a big square clear bottle, its neck at the front and a handle moulded in at the back
	OilBottle,   // engine oil: a bottle with a label round it and a clear strip down its side
	DrainTub,    // the drain tub: a low, wide open tub with a rolled lip, slid under a truck to catch her oil or coolant
	WasteDrum,   // the waste oil drum: an upright drum with a wide funnel moulded in its top, the tubs tipped into it
};

// A can as drawn.
struct Vessel
{
	EShape Shape = EShape::None;
	double Litres = 0.0;
	Geo Shell, Cap, Liquid;
	std::vector<Ring> Body;   // its outside, bottom up
	std::vector<Ring> Inner;  // the fluid's body (inside the plastic), bottom up
	std::vector<double> HeightAt; // the surface's height for fill 0, 1/32 .. 1 (cm)
	double AxisX = 0.0, AxisY = 0.0; // the fluid's middle across
	double Freq = 1.6;        // how fast it sloshes (Hz): a big can slower than a bottle
	Vec Spout;                // the top of its open neck (the cap off): where it pours from
	double SpoutRadius = 2.0; // the neck's bore
	double InnerLitres = 0.0; // what the inside holds full (litres)
};

// The shape a kit kind is drawn as ("jerry", "water", "engineOil", "gearOil", "brakeFluid", "drainTub", "wasteDrum"); None for
// anything else. (The tub and the drum have no cap: Cap is empty. Their Spout is the lip they are tipped
// over, and the drum's the mouth of its funnel, where a tub is tipped into it.)
EShape ShapeOf(const std::string& Kind);
// Builds a kind's can for Litres of fluid. False for a kind that isn't a fluid can.
bool Build(const std::string& Kind, double Litres, Vessel& Out);
// The fluid's surface height (cm, the can's frame) when it is Fill full (0..1).
double SurfaceHeight(const Vessel& V, double Fill);
// The ring of a lofted profile at height Z (straight between its rings, clamped at its ends).
Ring RingAt(const std::vector<Ring>& Rings, double Z);
// The point of Ring at angle T (rad) round it.
void SuperPoint(const Ring& R, double T, double& X, double& Y);
// The area of a ring's cross-section (cm^2).
double RingArea(const Ring& R);

// A filler cap on a truck (Dead Iron's liveParts.ts `cap`): a short drum and the bar across its top to
// turn it by, Radius cm, its underside at 0, z up.
void CapShape(double Radius, Geo& Out);
// How tall a cap is (its drum and bar, cm).
double CapHeight(double Radius);

// Plain shapes drawn by the game itself (the dipstick, a filler's open neck), the same sizes as the engine's
// basic shapes so a scale of size / 100 gives the size: a 100 cm cube and a cylinder 100 cm across and
// 100 cm tall about z, both centred on the origin; and a ring (torus) about y of radius Big through its
// tube's middle and Small round its tube. Drawn as the game's own meshes, not the engine's grey boxes (the
// release's placeholder check counts those: 0.8.0 build 15 found the dipstick's ring).
void BoxShape(Geo& Out);
void CylinderShape(int Sides, Geo& Out);
void TorusShape(double Big, double Small, int Around, int Round, Geo& Out);

// A filler's open neck as seen with its cap off (the person, 1 Dec 2026: "the engine oil cap and radiator cap
// should show a hole (not a flat surface)"): a short round neck of Inner cm bore and Outer cm outside, Height cm
// tall, its rim's lip turned in. Rim: its outside (from Skirt cm below the floor, down into whatever it stands
// on, so it never floats over a lower surface), the top of its rim and a chamfer into the bore (drawn in metal).
// Throat: the bore's wall facing in (drawn black). Floor: its floor (black, or her water). The origin is the
// floor's middle, z up.
void NeckShape(double Inner, double Outer, double Height, double Skirt, int Sides, Geo& Rim, Geo& Throat, Geo& Floor);

// The surface's swing: a damped spring that leans the surface against how the can is accelerated and
// settles (Torque Shed UE's ATorqueShedItems::Tick).
struct Slosh
{
	double TiltX = 0.0, TiltY = 0.0; // the surface's slope (world x, y: how far it rises a cm along each)
	double RateX = 0.0, RateY = 0.0; // and how fast that is changing (a second)
	Vec LastPos, LastVel;
	bool bStarted = false;
	double Clock = 0.0;
};
// One frame: where the can is now (world, cm) and the frame time. Gives the surface's normal (world,
// unit, pointing up out of the fluid).
Vec StepSlosh(Slosh& S, const Vec& Pos, double Dt, double Freq);
// How hard it is swinging (slope a second).
double Swinging(const Slosh& S);
} // namespace DeadIronFluid
