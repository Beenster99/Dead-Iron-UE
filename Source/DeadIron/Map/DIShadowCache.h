// Keeping the sun's virtual shadow map cached (Docs/Lighting.md "Shadow cache"). The 14 Dec shed profile found
// most of the sun's shadow pages redrawn every frame (6.6 ms of a 20 ms frame at 2560x1440): a primitive whose
// material has a World Position Offset is, to Unreal, one that may move every frame, so every page it touches is
// thrown away and drawn again, even when the offset is nothing. Two kinds did that all the time:
//   - the estate's ground tiles (500 m each, Nanite, tessellated): M_EstateGround's offset is only the rut
//     patch's hole (MF_GroundPatchHole, shut unless the old patch is drawn: PatchBox.w < 0) and the burns'
//     spate (FloodRise). When both are nothing the offset is exactly zero, so the tiles don't evaluate it, and
//     their shadow stays cached; the moment either is wanted the tiles evaluate it again, as before.
//   - the trucks' parts (the rubber's tyre squash; the dented copies of panels): marked Rigid, their shadow is
//     redrawn when the part moves (driving, a wheel turning, a door) or is remade (a dent), not every frame. A
//     truck standing still casts the same shadow. (A parked wheel no longer creeps round: Vehicle/DITruck Draw.)
// di.ShadowCache 0 puts both back the old way, for comparing.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIShadowCache.generated.h"

class UPrimitiveComponent;
class UMaterialParameterCollection;

UCLASS()
class UDIShadowCache : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	static UDIShadowCache* Get(const UObject* WorldContext);
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIShadowCache, STATGROUP_Tickables); }

	/** A terrain tile (ADIEstate hands each one over as it shares the ground's material). */
	void AddGround(UPrimitiveComponent* Tile);

private:
	struct FTile
	{
		TWeakObjectPtr<UPrimitiveComponent> Tile;
		int8 Evaluating = -1;   // what it was last told: -1 not yet, 0 off, 1 on
	};
	TArray<FTile> Tiles;
	TSet<TWeakObjectPtr<UPrimitiveComponent>> RigidParts;
	TWeakObjectPtr<UMaterialParameterCollection> GroundMpc, WeatherMpc;
	bool bTriedMpc = false;
	float Since = 1.f;
	double WantedAt = -1.0;   // (real seconds when the ground last wanted its offset)
	float SinceTrucks = 1.f;
	int32 SaidOn = -1, SaidTiles = -1, SaidParts = -1;

	bool GroundOffsetWanted();
	void ApplyGround(bool bOn);
	void ApplyTrucks(bool bOn);
};
