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

bool UDIShadowCache::ReadGround(FLinearColor& Box, float& Flood)
{
	UWorld* W = GetWorld();
	if (!bTriedMpc)
	{
		bTriedMpc = true;
		GroundMpc = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Ground/MPC_Ground.MPC_Ground"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		WeatherMpc = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Weather/MPC_Weather.MPC_Weather"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	if (!GroundMpc.IsValid() || !WeatherMpc.IsValid()) return false;
	// The rut patch's hole: PatchBox.w is the hole's half width (cm), -1 while it is shut (RutPatch.cpp).
	Box = UKismetMaterialLibrary::GetVectorParameterValue(W, GroundMpc.Get(), TEXT("PatchBox"));
	// The burns' spate (m).
	Flood = UKismetMaterialLibrary::GetScalarParameterValue(W, WeatherMpc.Get(), TEXT("FloodRise"));
	return true;
}

void UDIShadowCache::ApplyGround(bool bCacheOn)
{
	FLinearColor Box(0, 0, 0, -1);
	float Flood = 0.f;
	const bool bKnown = ReadGround(Box, Flood);
	const bool bSpate = !bKnown || FMath::Abs(Flood) > 1e-4f;
	const bool bHoleOpen = !bKnown || Box.A >= 0.f;
	// (The hole's square, 2 m wider all round.)
	const float HoleHalf = FMath::Max(0.f, Box.A) + 200.f;
	const FBox2D Hole(FVector2D(Box.R - HoleHalf, Box.G - HoleHalf), FVector2D(Box.R + HoleHalf, Box.G + HoleHalf));
	// The Rigid tiles' pages drawn again when what the offset does has changed enough to see.
	const bool bFloodMoved = FMath::Abs(Flood - RedrawnFlood) > 0.02f;
	const bool bHoleMoved = FVector2D::Distance(FVector2D(Box.R, Box.G), FVector2D(RedrawnBox.R, RedrawnBox.G)) > 50.f
		|| FMath::Abs(Box.A - RedrawnBox.A) > 25.f;
	int32 Count = 0, Evaluating = 0, UnderHole = 0;
	for (int32 I = Tiles.Num() - 1; I >= 0; --I)
	{
		UStaticMeshComponent* C = Cast<UStaticMeshComponent>(Tiles[I].Tile.Get());
		if (!C)
		{
			Tiles.RemoveAtSwap(I);
			continue;
		}
		Count++;
		FTile& T = Tiles[I];
		const FBox B = C->Bounds.GetBox();
		const bool bHere = bHoleOpen && (!bKnown || FBox2D(FVector2D(B.Min.X, B.Min.Y), FVector2D(B.Max.X, B.Max.Y)).Intersect(Hole));
		const bool bEval = !bCacheOn || bSpate || bHere;
		const bool bRigid = bCacheOn && bEval;
		Evaluating += bEval;
		UnderHole += bHere;
		const int8 WantEval = bEval ? 1 : 0, WantRigid = bRigid ? 1 : 0;
		const bool bRigidChanges = T.Rigid != WantRigid;
		if (bRigidChanges)
		{
			T.Rigid = WantRigid;
			C->ShadowCacheInvalidationBehavior = bRigid ? EShadowCacheInvalidationBehavior::Rigid : EShadowCacheInvalidationBehavior::Auto;
		}
		if (T.Evaluating != WantEval)
		{
			T.Evaluating = WantEval;
			C->SetEvaluateWorldPositionOffset(bEval);
			C->MarkRenderStateDirty();
		}
		else if (bRigidChanges) C->MarkRenderStateDirty();
		// (Rigid and evaluating: its shadow is kept until the spate or the hole has changed, then drawn again once.)
		else if (bRigid && (bFloodMoved || (bHere && (bHoleMoved || !T.bHole)))) C->MarkRenderTransformDirty();
		T.bHole = bHere;
	}
	if (bFloodMoved) RedrawnFlood = Flood;
	if (bHoleMoved) RedrawnBox = Box;
	if (Count != SaidTiles || Evaluating != SaidEvaluating || UnderHole != SaidHole)
	{
		SaidTiles = Count;
		SaidEvaluating = Evaluating;
		SaidHole = UnderHole;
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shadow cache: %d ground tiles, %d evaluate the offset (spate %.3f m, hole %s, %d tiles under it)%s"),
			Count, Evaluating, Flood, bHoleOpen ? *FString::Printf(TEXT("open at %.0f, %.0f, %.0f cm across"), Box.R, Box.G, 2.f * FMath::Max(0.f, Box.A)) : TEXT("shut"),
			UnderHole, !bCacheOn ? TEXT(", every frame (di.ShadowCache 0)") : Evaluating ? TEXT(", their shadow cached until it changes (Rigid)") : TEXT(": the sun's shadow stays cached"));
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
		ApplyGround(bOn);
	}
	// (Trucks come and go: bought, called in, a job's wreck. Every two seconds is soon enough.)
	SinceTrucks += DeltaTime;
	if (SinceTrucks >= 2.f)
	{
		SinceTrucks = 0.f;
		ApplyTrucks(bOn);
	}
}
