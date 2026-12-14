#include "Map/DIShadowCache.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Vehicle/DITruck.h"

namespace DIShadowCacheDetail
{
TAutoConsoleVariable<int32> CVarShadowCache(TEXT("di.ShadowCache"), 1,
	TEXT("1: the ground's offset is evaluated only while it does something and trucks' parts are Rigid in the shadow cache, so "
		 "still things keep their cached sun shadow. 0: the old way (every page they touch drawn again every frame), for comparing."));
}

UDIShadowCache* UDIShadowCache::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIShadowCache>() : nullptr;
}

bool UDIShadowCache::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* W = Cast<UWorld>(Outer);
	return W && (W->WorldType == EWorldType::Game || W->WorldType == EWorldType::PIE);
}

void UDIShadowCache::AddGround(UPrimitiveComponent* Tile)
{
	if (!Tile) return;
	for (const FTile& T : Tiles)
		if (T.Tile.Get() == Tile) return;
	Tiles.Add({Tile, -1});
	Since = 1.f;   // (told at the next tick)
}

bool UDIShadowCache::GroundOffsetWanted()
{
	UWorld* W = GetWorld();
	if (!bTriedMpc)
	{
		bTriedMpc = true;
		GroundMpc = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Ground/MPC_Ground.MPC_Ground"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		WeatherMpc = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Weather/MPC_Weather.MPC_Weather"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	// (Without the collections we can't tell: evaluate it, as before.)
	if (!GroundMpc.IsValid() || !WeatherMpc.IsValid()) return true;
	// The rut patch's hole: PatchBox.w is the hole's half width (cm), -1 while it is shut (RutPatch.cpp).
	const FLinearColor Box = UKismetMaterialLibrary::GetVectorParameterValue(W, GroundMpc.Get(), TEXT("PatchBox"));
	// The burns' spate (m).
	const float Flood = UKismetMaterialLibrary::GetScalarParameterValue(W, WeatherMpc.Get(), TEXT("FloodRise"));
	return Box.A >= 0.f || FMath::Abs(Flood) > 1e-4f;
}

void UDIShadowCache::ApplyGround(bool bOn)
{
	int32 Count = 0;
	for (int32 I = Tiles.Num() - 1; I >= 0; --I)
	{
		UStaticMeshComponent* C = Cast<UStaticMeshComponent>(Tiles[I].Tile.Get());
		if (!C)
		{
			Tiles.RemoveAtSwap(I);
			continue;
		}
		Count++;
		const int8 Want = bOn ? 1 : 0;
		if (Tiles[I].Evaluating == Want) continue;
		Tiles[I].Evaluating = Want;
		C->SetEvaluateWorldPositionOffset(bOn);
	}
	if (int32(bOn) != SaidOn || Count != SaidTiles)
	{
		SaidOn = bOn;
		SaidTiles = Count;
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shadow cache: %d ground tiles, offset %s"), Count,
			bOn ? TEXT("evaluated (the hole or the spate wants it, or di.ShadowCache 0)") : TEXT("off (it is zero: the sun's shadow stays cached)"));
	}
}

void UDIShadowCache::ApplyTrucks(bool bOn)
{
	UWorld* W = GetWorld();
	const EShadowCacheInvalidationBehavior Want = bOn ? EShadowCacheInvalidationBehavior::Rigid : EShadowCacheInvalidationBehavior::Auto;
	int32 Parts = 0;
	for (TActorIterator<ADITruck> It(W); It; ++It)
	{
		// (Every drawn part: her meshes, and the dented copies the condition look hangs under them (procedural
		// meshes, Condition/DIConditionLook). Not skinned ones, the canvas cloth: those move by their bones.)
		TArray<UPrimitiveComponent*> Meshes;
		It->GetComponents<UPrimitiveComponent>(Meshes);
		for (UPrimitiveComponent* C : Meshes)
		{
			if (!C || C->IsA<USkinnedMeshComponent>() || !C->CastShadow) continue;
			Parts++;
			if (C->ShadowCacheInvalidationBehavior == Want) continue;
			// (Only the ones this set itself, or ones still at the engine's default.)
			if (bOn ? C->ShadowCacheInvalidationBehavior != EShadowCacheInvalidationBehavior::Auto : !RigidParts.Contains(C)) continue;
			C->ShadowCacheInvalidationBehavior = Want;
			if (bOn) RigidParts.Add(C);
			else RigidParts.Remove(C);
			C->MarkRenderStateDirty();
		}
	}
	if (Parts != SaidParts)
	{
		SaidParts = Parts;
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shadow cache: %d truck parts %s"), Parts, bOn ? TEXT("Rigid") : TEXT("as the engine decides"));
	}
}

void UDIShadowCache::Tick(float DeltaTime)
{
	UWorld* W = GetWorld();
	if (!W || !W->HasBegunPlay()) return;
	const bool bOn = DIShadowCacheDetail::CVarShadowCache.GetValueOnGameThread() != 0;
	// (A quarter of a second: a spate rising or the hole opening is seen within it; the ground draws as before
	// either way, only its shadow is kept or not.)
	Since += DeltaTime;
	if (Since >= 0.25f)
	{
		Since = 0.f;
		// (On the moment it's wanted; off only once it has been unwanted for half a minute, so a spate hovering
		// about nothing in the rain doesn't flip the 500 m tiles' render state over and over.)
		const bool bWanted = !bOn || GroundOffsetWanted();
		const double Now = W->GetRealTimeSeconds();
		if (bWanted) WantedAt = Now;
		ApplyGround(bWanted || (WantedAt >= 0.0 && Now - WantedAt < 30.0));
	}
	// (Trucks come and go: bought, called in, a job's wreck. Every two seconds is soon enough.)
	SinceTrucks += DeltaTime;
	if (SinceTrucks >= 2.f)
	{
		SinceTrucks = 0.f;
		ApplyTrucks(bOn);
	}
}
