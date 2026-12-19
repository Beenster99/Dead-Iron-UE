// The paper map, plain C++ (Docs/Director.md "The paper map and compass"). Ported from Dead Iron's printed
// sheet (src/view/paperMap.ts at 64766a9): the estate drawn once from the same numbers the ground is made
// of, as an Ordnance Survey sheet would show it:
//   - the land tinted by height (pale green low down, through buff, to warm brown on the tops) and
//     shaded as if lit from the north-west, with a contour every Contour m (every fifth heavier);
//   - the sea and the lochans (blue), the plantations (green), wet ground the bluer the softer.
// The ways, burns, trails, walls and marks are its top layers (Sim/Chart/MapLayers), drawn over it sharp at any zoom;
// the kilometre grid, the names, the yard, the wedges and the pencil marks over those by the map's panel
// (Source/DeadIron/Chart), so the sheet itself is printed once per machine.
#pragma once

#include <cstdint>
#include <vector>

#include "Director/Sites.h"

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronChart
{
struct PrintTuning
{
	int Pixels = 2048;
	double Contour = 10;
	double TintTop = 420;   // the height the tint reaches its warmest
	double WetFrom = 0.45;  // softness from which ground is drawn wet

	void Read(const DeadIronSim::Json& J);
};

// A printed sheet: Pixels square over a square of the ground (X0, Z0 its north-west corner, Size m across).
struct Sheet
{
	int Pixels = 0;
	double X0 = 0, Z0 = 0, Size = 0;
	std::vector<uint8_t> Rgba;   // row by row from the north-west corner, 4 bytes a pixel

	// Where a place is on the sheet, 0..1 across (east) and down (south), and back.
	void ToSheet(double X, double Z, double& U, double& V) const
	{
		U = (X - X0) / Size;
		V = (Z - Z0) / Size;
	}
	void ToGround(double U, double V, double& X, double& Z) const
	{
		X = X0 + U * Size;
		Z = Z0 + V * Size;
	}
	const uint8_t* At(int I, int J) const { return &Rgba[(size_t(J) * size_t(Pixels) + size_t(I)) * 4]; }
};

// Prints the sheet. Sea: the sea's level (features.json seaLevel).
void Print(const DeadIronDirector::IGround& G, const DeadIronDirector::Features& F, double X0, double Z0, double Size, const PrintTuning& T, Sheet& Out);
} // namespace DeadIronChart
