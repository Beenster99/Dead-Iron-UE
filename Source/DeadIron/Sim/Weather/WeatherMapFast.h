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

namespace DIWeatherMap
{
// The same map as TorqueSky::PaintWeatherMap(G, Lat, Lon, L).
TorqueSky::WeatherMap Paint(const TorqueSky::MapGrids& G, double Lat, double Lon, const TorqueSky::Looks& L);
// [L4, 18 Dec] Only showers heap up into towers: the map's CAPE (alpha) is kept where it rains (or within a
// texel of it) and eased out where it doesn't. The CAPE is the day's (the regime's) everywhere, so without
// this every closed patch of a showery day's cloud heaped up to the showers' tops: a dark, smeared deck
// across the whole sky in 0.20.1 (dry at the cab, showers about). RainMm: the rain that makes a full tower;
// MapRainMm: the map's full blue byte (Looks.MapRainMm).
void TowersOnlyWhereItRains(std::vector<unsigned char>& Bgra, int Px, double RainMm, double MapRainMm);
}
