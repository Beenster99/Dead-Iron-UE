#pragma once
// The cloud's weather map painted fast (lighting plan L4, 18 Dec hitch fix).
//
// TorqueSky::PaintWeatherMap (the verbatim torque-shed-ue copy) asks TorqueWeather::GridAt for every
// texel, and GridAt works out the grid's mean wind afresh each call by walking every grid point. With the
// weather field's 129 x 129 near grid and a 128 x 128 map that was ~5e8 sin/cos a repaint: a 1.9 s frame
// every few seconds. This paints the same map, texel for texel, with each grid's wind and forecast step
// worked out once per paint. (The copy stays as it is; this is Dead Iron's.)
#include "Torque/SkyModel.h"
#include "Torque/WeatherModel.h"
#include "Torque/StormSky.h"

#include <vector>

namespace DIWeatherMap
{
// The weather at a place from the grids, as TorqueSky::MapWeatherAt gives it, with each grid's wind and
// forecast step worked out once (MapWeatherAt walks the whole grid at every call: ~2 x 16,641 sin/cos).
// Every figure the weather state carries, eased between the four points around the place.
class FFastGrids
{
public:
	explicit FFastGrids(const TorqueSky::MapGrids& G);
	~FFastGrids();
	FFastGrids(const FFastGrids&) = delete;
	FFastGrids& operator=(const FFastGrids&) = delete;
	bool Any() const;
	TorqueWeather::State At(double Lat, double Lon) const;
private:
	struct FImpl;
	FImpl* Impl = nullptr;
};
// As TorqueStorm::StormCells (the lightning's lattice of storm cells), on FFastGrids: it ran ~140
// MapWeatherAt every 5 s on the game thread (tens of ms, every weather, 19 Dec).
std::vector<TorqueStorm::Cell> StormCells(const TorqueSky::MapGrids& G, const TorqueWeather::State& Here, double Lat, double Lon, const TorqueSky::Looks& L);

// [L4+ one picture, 19 Dec] The DRAWN cloud between a point and the sun: the painted weather map (what
// M_DICloud draws) read where the sun's ray crosses the low and middle layers, so the beam follows the cloud on
// screen, not the camera's weather (0.21.0: a hard full sun across the shed under a grey drawn sky; the noon
// before it, a fair sky shading everything). Map axes as the material's: UE metres (x east, y south) from the
// map's centre, uv = p / SizeM + 0.5, B G R A bytes (R low cover, G middle). Each layer is read at its bottom,
// middle and top (the ray leans through it) over a footprint the width of a shadow's blur (FootM), bilinear.
struct FSunPath
{
	double LowCover = 0.0, MidCover = 0.0;   // 0 .. 1, the map's cover on the sun's ray
	bool bInMap = false;                     // false: the ray leaves the map (a low sun): use the camera's
};
FSunPath CoverTowardSun(const std::vector<unsigned char>& Bgra, int Px, double SizeM, double FromX, double FromY,
	double SunE, double SunN, double SunU, double LowBottomM, double LowTopM, double MidBottomM, double MidTopM, double FootM = 400.0);

// The same map as TorqueSky::PaintWeatherMap(G, Lat, Lon, L).
TorqueSky::WeatherMap Paint(const TorqueSky::MapGrids& G, double Lat, double Lon, const TorqueSky::Looks& L);
// [L4, 18 Dec] Only showers heap up into towers: the map's CAPE (alpha) is kept where it rains (or within a
// texel of it) and eased out where it doesn't. The CAPE is the day's (the regime's) everywhere, so without
// this every closed patch of a showery day's cloud heaped up to the showers' tops: a dark, smeared deck
// across the whole sky in 0.20.1 (dry at the cab, showers about). RainMm: the rain that makes a full tower;
// MapRainMm: the map's full blue byte (Looks.MapRainMm).
void TowersOnlyWhereItRains(std::vector<unsigned char>& Bgra, int Px, double RainMm, double MapRainMm);
}
