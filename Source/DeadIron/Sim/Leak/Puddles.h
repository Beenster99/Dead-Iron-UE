// Leaks you can see (Docs/Leaks.md), plain C++17, no Unreal types: the fluids, how each one looks and
// lies on the ground, and the puddles they make.
//
// A truck with a weeping sump plug or a leaking radiator drips (Sim/Leak/Drips.h), and what drips lands
// on the ground or the shed floor as a puddle that grows while she stands: dark oil under her engine,
// green coolant under her nose, fuel or water under her fuel filter with its drain tap open. A drip
// trail where she has driven. Puddles soak in and dry away (oil slowest, earth faster than a floor), so a
// fresh puddle, or its size, is a clue to what is wrong with her and how long she has stood.
//
// Anything else that spills (a drained sump with no tub under it, a tub poured out) lands through the
// same field: UDILeakSubsystem::HostSpill.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronLeak
{
// What leaks. Coolant is her radiator's water with antifreeze in it (green); Water is plain water (the
// water run out of her fuel filter's bowl).
enum class EFluid : uint8_t
{
	Oil,
	Coolant,
	Fuel,
	Water,
};
constexpr int FluidCount = 4;
const char* FluidName(EFluid F);
// "oil", "coolant", "fuel", "water" (case as written); false for anything else.
bool FluidFromName(const std::string& Name, EFluid& Out);

struct Rgb
{
	double R = 0, G = 0, B = 0;
};

// How one fluid looks and lies (Data/Leaks/leaks.json "fluids").
struct FluidLook
{
	Rgb Colour{0.02, 0.018, 0.015};
	double Opacity = 1;      // 0..1; under 1 it is drawn see-through
	double Roughness = 0.08; // wet and glossy
	double DropMl = 2.5;     // one drop's volume (ml)
	double Depth = 0.003;    // m: how thick it lies spread on a hard floor
	double Soak = 0.0005;    // litres a square metre a second gone, on a hard floor (dried or soaked in)
	double Lift = 0.3;       // cm above the ground it lies on: each fluid its own, so puddles that overlap never z-fight
	double Sheen = 0;        // 0..1 the rainbow film on top of it (diesel's; old oil a little)
	bool Clear() const { return Opacity < 0.999; }
};

// The numbers (Data/Leaks/leaks.json).
struct LeakSpec
{
	FluidLook Fluids[FluidCount];
	// Drops a second from one place at most: past it the drops come bigger (a run, not a drip).
	double MaxDrops = 10;
	// The biggest a drop gets in a run (times a drop's own size across).
	double MaxDropScale = 1.8;
	// A drop's fall: lands where she is, picks up her speed as it leaves her.
	double Gravity = 9.81;
	// A spill joins a puddle of the same fluid when it lands within the puddle's radius times Join, or
	// MergeMin (m), whichever is more, and within MergeRise (m) up or down of it.
	double Join = 0.8, MergeMin = 0.1, MergeRise = 0.15;
	// The widest a puddle spreads (m), and the least of it there is to see (litres): less is gone.
	double MaxRadius = 1.3, MinLitres = 0.001;
	// The most puddles in the world (the smallest goes to make room).
	int MaxPuddles = 128;
	// Soft ground (earth, grass, mud) drinks a puddle this many times as fast as a hard floor.
	double SoftSoak = 4;
	// Her fuel filter's glass bowl, full of water (litres): its drain tap runs the water out first.
	double BowlLitres = 0.25;

	LeakSpec();
	bool FromJson(const DeadIronSim::Json& J);
	static bool LoadFile(const std::string& Path, LeakSpec& Out, std::string* Error = nullptr);
	const FluidLook& Of(EFluid F) const { return Fluids[int(F) % FluidCount]; }
};

// One puddle (metres, Z up; whatever frame the caller keeps: the game's world / 100).
struct Puddle
{
	double X = 0, Y = 0, Z = 0;
	// The ground's normal where it lies.
	double Nx = 0, Ny = 0, Nz = 1;
	EFluid Fluid = EFluid::Oil;
	double Litres = 0;
	bool Soft = false;
	// For its shape (how out of round, which way): set when it is made, kept.
	uint32_t Seed = 1;
};

// How wide a puddle of this much spreads (m): flat on a floor, Depth thick, no wider than MaxRadius.
double RadiusOf(const LeakSpec& S, EFluid F, double Litres);

class PuddleField
{
public:
	explicit PuddleField(const LeakSpec& Spec) : S(&Spec) {}

	// Litres of a fluid landed at a point on ground facing N (Soft: earth rather than a floor). It joins
	// the nearest puddle of the same fluid close enough, else makes a new one (the smallest goes if the
	// field is full). The puddle's index.
	int Spill(EFluid F, double X, double Y, double Z, double Nx, double Ny, double Nz, double Litres, bool Soft);
	// Time passes: each puddle soaks in and dries (DryScale: 1 as the numbers say; more in sun and wind,
	// less in rain). Gone ones are taken away.
	void Step(double Dt, double DryScale = 1);
	const std::vector<Puddle>& All() const { return P; }
	// Litres of a fluid lying in all (the tests, the log).
	double Total(EFluid F) const;
	// A save's puddles back.
	void Restore(const std::vector<Puddle>& From);
	void Clear() { P.clear(); }
	// Counts each change (spill, step that changed something, restore): the drawing redraws when it moves.
	uint32_t Version() const { return V; }
	void SetSpec(const LeakSpec& Spec) { S = &Spec; }

private:
	const LeakSpec* S;
	std::vector<Puddle> P;
	uint32_t V = 0;
	uint32_t NextSeed = 0x9e3779b9u;
};
} // namespace DeadIronLeak
