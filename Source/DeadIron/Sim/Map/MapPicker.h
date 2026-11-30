// PICKING A PLACE ON A MAP (map baker, Docs/MapBaker.md "Picking the place"): the Make a Map menu shows
// OpenStreetMap's map of Britain to pan and zoom; a click picks the middle of the map, and the square the
// bake will cover is drawn on it for each size. This is the arithmetic, plain C++17 (SimTest map_picker_test):
//   - WGS84 latitude, longitude to and from the British National Grid (Tools/map/geo.py, the same sums),
//   - OpenStreetMap's tiles (Web Mercator, 256 px a tile, 2^zoom tiles across the world),
//   - the bake's square: its middle on whole kilometres (bake.py Plan), the real ground it covers (the size
//     over the shortening), its corners back in latitude and longitude, and the grid reference the bake is
//     given ("NO 15000 91000": to the metre, so bake.py lands on the same kilometre).
#pragma once

#include <string>

namespace DeadIronSim
{
namespace MapPicker
{
// WGS84 degrees to OSGB36 National Grid metres (good to about 5 m), and back (to a millimetre of that).
void WgsToOsgb(double Lat, double Lon, double& E, double& N);
void OsgbToWgs(double E, double N, double& Lat, double& Lon);

// Britain's National Grid covers it: 0 to 700 km east, 0 to 1300 km north.
bool InGrid(double E, double N);

// Web Mercator: the world pixel (256-px tiles) of a place at a zoom (fractional zooms scale), and back.
void LatLonToPixel(double Lat, double Lon, double Zoom, double& X, double& Y);
void PixelToLatLon(double X, double Y, double Zoom, double& Lat, double& Lon);
constexpr int TileSize = 256;
constexpr int MinZoom = 5, MaxZoom = 15;	// Britain whole on a screen, to fields and farm tracks

// The middle of the bake on whole kilometres, as bake.py's Plan puts it (rounding halves to even, as Python).
double SnapKm(double V);

// The National Grid reference of a point to the metre ("NO 15000 91000"); "" off the grid.
std::string GridRef(double E, double N);
// And back, as bake.py's grid_ref reads one ("NO 150 910", "nr7633", "NO 15000 91000"): the middle of the
// square it names. False if it isn't one.
bool ParseGridRef(const std::string& Text, double& E, double& N);

// The real ground a bake covers, its middle (ec, nc) on whole kilometres: corners south-west, south-east,
// north-east, north-west, in latitude and longitude. SizeM is the map's size (4000 to 10000), Shorten its
// distances (1, 0.75, 0.5): the real square is SizeM / Shorten across.
struct FSquare
{
	double Lat[4], Lon[4];
};
FSquare RealSquare(double Ec, double Nc, double SizeM, double Shorten);
}	// namespace MapPicker
}	// namespace DeadIronSim
