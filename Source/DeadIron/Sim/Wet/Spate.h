// THE SPATE: how far each kind of watercourse stands above its usual level, hour by hour, from the
// weather's rain. Plain C++17 (Docs/Wet.md).
//
// The weather (Sim/Weather/EstateWeather) keeps one Flood for the whole estate, filling the moment the
// rain is hard. Real burns don't all rise together: a hill burn comes up within the hour of a
// downpour and is down again by the next morning; Saddell Water gathers the whole glen, rises two or
// three hours behind the rain, higher, and stays up. So each class is a short cascade of stores (the
// hillside, the side burns, the channel: a Nash cascade, the hydrologists' usual unit hydrograph), fed
// by the rain running off (more the wetter the ground already is). The rise follows the last store,
// levelling off gently near its most.
//
// Stepped on the host (game hours, as the weather is); a byte or two a class travels to every machine. The
// water query (Sim/Water's IWater, from the water thread) adds RiseMetres to each burn's surface,
// so the truck sim's depth and the drawn water agree; FordDanger reads the result.
#pragma once

#include <array>

namespace DeadIronSim
{
enum class EWaterClass : int
{
	Burn = 0,   // features.json streamKind "stream"
	River = 1,  // "river" (Saddell Water)
	Count = 2
};
EWaterClass WaterClassOf(const char* StreamKind);

constexpr int SpateStores = 4;

struct FSpateClass
{
	int Stores = 2;         // stores in the cascade (1..SpateStores): more, later and smoother
	double Lag = 0.35;      // game hours each store holds its water
	double Most = 0.6;      // m it can rise
	double Ease = 0.5;      // the channel's store at which it is two thirds of the way up
	double BaseFlow = 0.5;  // m/s at its usual level
	double SpateFlow = 2.4; // m/s at its most
};

struct FSpateConfig
{
	std::array<FSpateClass, (int)EWaterClass::Count> Classes{{
		{2, 0.35, 0.6, 0.5, 0.5, 2.4},   // a burn: quick up, quick down
		{4, 0.9, 1.2, 0.5, 0.7, 2.2},   // a river: slow, high, long
	}};
	double RunoffDry = 0.25;   // the share of rain running off bone dry ground (all of it waterlogged)
};
const FSpateConfig& SpateConfig();

struct FSpate
{
	// Each class's stores (as runoff-hours: a store's outflow is its value / Lag).
	std::array<std::array<double, SpateStores>, (int)EWaterClass::Count> Store{};
};

// The class's flood 0..1 (its rise over its most), as the water query takes it.
double Flood01(const FSpate& S, EWaterClass K, const FSpateConfig& C = SpateConfig());
// Steps on by Dh game hours with Rain (0..1) falling on ground of wetness WetOpen (0..1).
void StepSpate(FSpate& S, double Rain, double WetOpen, double Dh, const FSpateConfig& C = SpateConfig());

double RiseMetres(const FSpate& S, EWaterClass K, const FSpateConfig& C = SpateConfig());
// The flow's speed (m/s) in the middle of the channel at its present rise.
double FlowSpeed(const FSpate& S, EWaterClass K, const FSpateConfig& C = SpateConfig());
} // namespace DeadIronSim
