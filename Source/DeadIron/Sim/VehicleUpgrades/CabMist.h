// Her windows misting inside, plain C++17 (vehicle upgrades V4, Docs/VehicleUpgrades.md "V4": the heater
// and demister). Someone in her cab on a wet or cold day breathes her glass misty, slowly; with no one in
// she clears slowly. A heater and demister blowing her warm water's heat on the glass clears it in
// seconds once her engine is warm. The mist never gets thicker than Most: a misted cab is harder to see
// out of, never blind. MistedPane is how much it clouds a pane of her glass (0.8.0: the pane went from a
// tenth to over a third opaque a face, and as her glass is drawn two sided that let the bright sky's
// reflection fill the Scout's windscreen white, from the seat and from outside).
#pragma once

namespace DeadIronVehicleUpgrades
{
struct MistTuning
{
	double Rise = 1.0 / 300.0;   // share a second at its worst (someone in, raining, cold)
	double Fall = 1.0 / 400.0;   // share a second with no one in, or dry and warm
	double Clear = 1.0 / 15.0;   // share a second with the demister on and her water warm
	double WarmFrom = 45.0;      // her water (deg C) at which the demister starts to blow warm
	double WarmFull = 75.0;      // .. and fully warm
	double Most = 0.5;
	// Her glass at the most mist: this much more opaque a face (never past PaneMost) and this much more dust.
	double PaneOpacity = 0.05;
	double PaneMost = 0.17;
	double PaneDust = 0.2;
};

// A pane of her glass as drawn: opacity a face (the glass material is two sided) and its dust.
struct PaneLook
{
	double Opacity = 0;
	double Dust = 0;
};

// How much of the view comes through a pane drawn two sided at this opacity a face: 0 blind .. 1 clear.
double SeeThrough(double FaceOpacity);

struct MistIn
{
	bool bOccupied = false;   // someone in her cab
	double Damp = 0;          // the weather's wet: rain or fog, 0..1
	double Cold = 0;          // night, 0..1 (cold glass)
	bool bDemister = false;   // a heater and demister on her, its switch on
	double WaterTemp = 0;     // her water, deg C
};

// What the demister blows at her glass: 0 cold .. 1 warm.
double DemistHeat(const MistIn& In, const MistTuning& T);
// Her mist (0..Most) after Dt seconds.
double StepMist(double Mist, const MistIn& In, const MistTuning& T, double Dt);
// A clean pane (its own opacity and dust) clouded by her mist (0..Most). Never less opaque than it was.
PaneLook MistedPane(const PaneLook& Clean, double Mist, const MistTuning& T);
} // namespace DeadIronVehicleUpgrades
