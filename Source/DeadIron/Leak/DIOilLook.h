// OIL ON HER ENGINE (Docs/OilLeaks.md), drawn. Every machine (not a dedicated server) draws each truck's oil
// from what the host sent (ADILeakState::Trucks: 6 leaks x fresh, grime, and the leak dripping hardest):
// her runs are traced over her engine's pieces in her own frame with the world's down (again as she tilts),
// and each piece's share of them (Sim/Leak/OilRuns.h LookOn) is set on its materials' Oil parameters
// (Tools/oil/oil.hlsl: fresh oil dark and mirror-glossy, old oil caked matt black). One surface: nothing is
// laid over the piece, so no z-fighting and no extra draws; a clean truck's materials are never touched.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Leak/OilRuns.h"

#include <array>
#include <map>
#include <string>

class ADITruck;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

namespace DIOilLook
{
// Every kind's oil sources (Data/Leaks/oil_sources.json), loaded once; null for a kind without (the Thane).
const DeadIronLeak::KindOil* SourcesOf(const ADITruck* T);
// Her down in her own (design) frame: {0, -1, 0} standing level.
DeadIronSim::V3 DownOf(const ADITruck* T);
// A point of her design frame (m) in the world (cm).
FVector WorldOf(const ADITruck* T, const DeadIronSim::V3& Design);
// Her runs with her down now.
std::array<DeadIronLeak::OilRun, DeadIronLeak::OilLeakCount> RunsOf(const ADITruck* T);
// The engine piece (a part id of hers with an oil box) her look meets within MaxDist, or None.
FName PieceAt(const ADITruck* T, FName Part);
// One piece's look on its materials (OilOn 0 and nothing else when it is clean: a clean piece's
// materials are left as they are). True if any material took it.
bool SetOn(UStaticMeshComponent* C, const ADITruck* T, const DeadIronLeak::PartOilLook& L);
} // namespace DIOilLook

// One truck's oil as drawn on this machine.
struct FDIOilDrawn
{
	std::array<uint8, DeadIronLeak::OilLeakCount * 2> Bytes{};
	bool bDrawn = false;      // her pieces have a look set (to clear when she comes clean)
	DeadIronSim::V3 Down{0, -1, 0};
	bool bTraced = false;
	std::array<DeadIronLeak::OilRun, DeadIronLeak::OilLeakCount> Runs;
	double Clock = 1e9;       // since her look was last set (s)
};
