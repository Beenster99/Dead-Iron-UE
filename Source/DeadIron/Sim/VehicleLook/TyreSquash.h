// How far each tyre is drawn squashed (Docs/VehicleLook.md), from what the truck sim knows of it: its
// pressure (Sim/Vehicle WheelState.Pressure) and the load on it (WheelState.Load). Plain C++17.
//
// The truck sim already stands a tyre that is down on pressure lower on its rim (Truck.cpp: the wheel's
// radius on the ground is Radius - FlatDrop * (1 - Pressure)), so its hub is drawn that much nearer the
// ground: Flat is that drop, and the tyre's shader flattens the bottom of the tread by it so the tread
// meets the ground instead of sinking into it. A tyre at full pressure still gives a little under her
// weight: Sag lowers the drawn hub by that (only the drawing: the sim's spring is untouched) and the
// shader flattens the tread by it too, so the contact patch stays on the ground. Bulge is how far the
// lower sidewalls push out sideways.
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
};

struct FTyreSquash
{
	double Flat = 0;  // m: the sim's own drop for low pressure (already in its hub height)
	double Sag = 0;   // m: the give under load, drawn by lowering the hub
	double Bulge = 0; // m: each lower sidewall's push outward
	double Deflection() const { return Flat + Sag; } // m: the tread flattened by this, below the drawn hub
};

// The look's tuning.
constexpr double SagAtRest = 0.022;   // share of the radius a tyre at road pressure gives under its share of her weight
constexpr double SagMostLoads = 2.5;  // a load this many times her share squashes it no further
constexpr double SagSoftTyre = 0.8;   // a soft tyre gives this much more under the same load (at no air)
constexpr double BulgeShare = 0.32;   // sidewall bulge per deflection
constexpr double MostDeflection = 0.3; // share of the radius, all told
constexpr double MostBulge = 0.2;     // share of the width

FTyreSquash Squash(const FTyreIn& In);
// The sidewalls' bulge for a deflection (m) on a tyre this wide (m).
double BulgeOf(double Deflection, double Width);

// For the snapshot: metres to whole millimetres in a byte, and back.
uint8_t ToMm(double Metres);
double FromMm(uint8_t Mm);
} // namespace DeadIronLook
