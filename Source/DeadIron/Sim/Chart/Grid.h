// The paper map's grid and ruler, plain C++ (Docs/Director.md "Grid references and the ruler").
//
// Grid: the map is drawn on the Ordnance Survey's National Grid, as a real sheet of the place would be.
// Every map pack's estate_ground.json has "origin": {"e", "n"}, the National Grid metres of the field's
// middle (sim 0, 0). A place's grid reference is then easting e + x and northing n - z (sim z is south),
// in the game's own metres: on a shortened baked map the squares are the game's kilometres, so the
// grid and the ruler agree with what you drive. References read as on an OS sheet: the 100 km square's
// letters, then eastings, then northings ("NR 741 320" to 100 m, "NR 7412 3205" to 10 m).
//
// Ruler: a line of points pencilled on the map; each leg's length and bearing and the whole length.
#pragma once

#include <string>
#include <vector>

namespace DeadIronChart
{
struct Grid
{
	double E0 = 0, N0 = 0;   // National Grid metres at sim 0, 0
	bool bReal = false;	   // the pack named its origin (else a plain grid from 0, 0)

	void ToGrid(double X, double Z, double& E, double& N) const
	{
		E = E0 + X;
		N = N0 - Z;
	}
	void ToSim(double E, double N, double& X, double& Z) const
	{
		X = E - E0;
		Z = N0 - N;
	}

	// The reference of a place, Digits figures in all (4, 6, 8 or 10): "NR 741 320". On a map with no
	// origin, or off the National Grid, just the figures ("741 320").
	std::string Ref(double X, double Z, int Digits = 6) const;
	// The 100 km square's letters at a place ("NR"), or "".
	std::string Square(double X, double Z) const;
	// The two figures a kilometre line is numbered with on a sheet (the km within the 100 km square):
	// 174000 -> 74.
	static int KmLabel(double Metres);
};

// The spacing of grid lines for a view: the smallest of 100 m, 1 km (and 10 km) that keeps lines at
// least MinPx apart when Metres of ground show across Pixels.
double LineStep(double Metres, double Pixels, double MinPx = 40.0);

// A bearing (degrees from grid north, clockwise, 0..360) from one place to another (sim x east, z south).
double BearingTo(double X0, double Z0, double X1, double Z1);
// Words for a distance: "85 m", "640 m", "1.24 km". Miles in brackets past 400 m: "1.24 km (0.77 mi)".
std::string DistanceWords(double Metres);

struct RulerPoint
{
	double X = 0, Z = 0;
};

struct Ruler
{
	std::vector<RulerPoint> Points;

	void Add(double X, double Z) { Points.push_back({X, Z}); }
	void Undo()
	{
		if (!Points.empty()) Points.pop_back();
	}
	void Clear() { Points.clear(); }
	// The length of leg I (from point I to I + 1), and of the whole line.
	double Leg(size_t I) const;
	double Length() const;
	// The whole line, and on to a place not yet pencilled (where the pointer is).
	double LengthTo(double X, double Z) const;
};
} // namespace DeadIronChart
