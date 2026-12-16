// How far each tyre is drawn squashed (Docs/VehicleLook.md), from what the truck sim knows of it: its
// pressure (Sim/Vehicle WheelState.Pressure) and the load on it (WheelState.Load). Plain C++17.
//
// The truck sim already stands a tyre that is down on pressure lower on its rim (Truck.cpp: the wheel's
// radius on the ground is Radius - FlatDrop * (1 - Pressure)), so its hub is drawn that much nearer the
// ground: Flat is that drop, and the tyre's shader flattens the bottom of the tread by it so the tread
// meets the ground instead of sinking into it. The rest of its real deflection under its load at its
// pressure (the stiffness model below) is Sag: it lowers the drawn hub by that (only the drawing: the
// sim's spring is untouched) and the shader flattens the tread by it too, so the contact patch stays on
// the ground. Bulge is how far the lower sidewalls push out sideways.
//
// The shader (Tools/vehicle_look/tyre_squash.hlsl) moves the rubber's vertices; SimTest/VehicleLook
// runs the same file on the Ranger's real tyre mesh.
#pragma once

#include <cstdint>

namespace DeadIronLook
{
struct FTyreIn
{
	double Radius = 0.6;     // m (VehicleSpec Wheel.Radius)
	double Width = 0.35;     // m (VehicleSpec Wheel.Width)
	double FlatDrop = 0.15;  // m (VehicleSpec Tyre.FlatDrop): how far a tyre with no air stands lower
	double Pressure = 1;     // share of road pressure (WheelState.Pressure)
	double Load = 0;         // N (WheelState.Load)
	double StaticLoad = 1;   // N: her weight shared over her wheels
	bool Contact = true;     // on the ground (WheelState.Contact)
	double Section = 0;      // m: its sidewall's height (0: SectionOf(Radius, Width))
};

struct FTyreSquash
{
	double Flat = 0;  // m: the sim's own drop for low pressure (already in its hub height)
	double Sag = 0;   // m: the give under load, drawn by lowering the hub
	double Bulge = 0; // m: each lower sidewall's push outward
	double Deflection() const { return Flat + Sag; } // m: the tread flattened by this, below the drawn hub
};

// The look's tuning: a real tyre's vertical stiffness (15 Dec 2026, the foot pump thread: "the tyre deforms
// exactly as it would in real life"). A pneumatic tyre carries its load two ways: the air in it (stiffness
// in proportion to its pressure) and its own casing (a small share, there with no air at all). So it gives
//   deflection = load / (K * (Casing + (1 - Casing) * pressure share))
// where K is set so that at road pressure, under her own share of her weight, it gives RatedDeflection of its
// section height (the tyre makers' design point, 13-17% for a truck tyre), and it can give no further than
// down onto its rim (RimDeflection of the section height). More load squashes it in proportion; less air
// squashes it much more (at the big trucks' 30% "sand" setting about three times as much). The section
// height is the sidewall's, from the tyre's size (SectionOf) unless given.
constexpr double RatedDeflection = 0.13;  // share of the section height at road pressure under her share of her weight
constexpr double Casing = 0.12;           // share of its stiffness at road pressure that the casing gives with no air
// (16 Dec 2026, the person: a let-down tyre "does not bow out or deform like a deflated tyre it just sinks into
// the ground". The look had been held to 30% of the radius as well, which on the small trucks is less than the
// sim's own 15 cm drop, so the tread was drawn into the ground. The only limit is now the rim, and the sim's drop
// is always drawn in full.)
constexpr double RimDeflection = 0.9;     // share of the section height: no further than its rim (the shader's limit too)
// The sidewalls' bulge, each side, as a share of the tyre's width against the deflection's share of the
// section height (x): Width * (BulgeLinear * x + BulgeSquare * x^2), fitted to a truck tyre's section width
// growing a few % at its design deflection and, flat on the rim, each wall folded outward like an arc whose chord
// has shortened by the deflection (sagitta sqrt(3 c (L - c) / 8) on top of its own curve). Then the softer the air,
// the slacker the wall and the further it balloons for the same give (the person, 16 Dec 2026: "the tyre wall should
// bulge out more on the half down state"): times 1 + Slack * (1 - pressure share). Half down the Scout's walls stand
// out about 3 cm, flat about 5.
constexpr double BulgeLinear = 0.122;
constexpr double BulgeSquare = 0.080;
constexpr double Slack = 1.6;
constexpr double MostBulge = 0.22;         // share of the width

// A tyre's sidewall (section) height from its radius and width (m): a period cross-ply's is about as tall as
// it is wide, and never more than 45% of its overall radius (the rim is the rest).
double SectionOf(double Radius, double Width);
FTyreSquash Squash(const FTyreIn& In);
// The sidewalls' bulge for a deflection (m) on a tyre this wide (m), of this section height (m), at this share of
// its road pressure.
double BulgeOf(double Deflection, double Width, double Section, double Pressure = 1);
// The pressure share a drawn Flat stands for (the sim's drop is FlatDrop * (1 - pressure)).
double PressureOf(double Flat, double FlatDrop);

// For the snapshot: metres to whole millimetres in a byte, and back.
uint8_t ToMm(double Metres);
double FromMm(uint8_t Mm);
} // namespace DeadIronLook
