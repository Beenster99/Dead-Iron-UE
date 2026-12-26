#include "Map/DIEstate.h"
#include "Map/DIShadowCache.h"
#include "Map/DIMaps.h"
#include "Map/DIGroundViewTest.h"
#include "Map/DITreadShots.h"

#include "Components/PrimitiveComponent.h"
#include "EngineUtils.h"
#include "Ground/GroundMemorySubsystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Misc/Paths.h"
#include "Sim/Map/EstateGround.h"
#include "Vehicle/DITruckSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIEstate, Log, All);

ADIEstate::ADIEstate()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false; // every machine loads the same ground from its own files
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

ADIEstate* ADIEstate::Find(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return nullptr;
	for (TActorIterator<ADIEstate> It(World); It; ++It) return *It;
	return nullptr;
}

double ADIEstate::GroundZ(const FVector& At) const
{
	if (!GroundPtr) return DeadIronSim::FEstateGround::NoGround * 100.0;
	return GroundPtr->Height(DIGround::SimX(At), DIGround::SimZ(At)) * 100.0;
}

FString ADIEstate::DataDir() const
{
	return GroundDir.IsEmpty() ? FDIMaps::DataDir(this) : FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / GroundDir);
}

void ADIEstate::BeginPlay()
{
	Super::BeginPlay();
	const double T0 = FPlatformTime::Seconds();
	TSharedPtr<DeadIronSim::FEstateGround> G = MakeShared<DeadIronSim::FEstateGround>();
	std::string Err;
	const FString Dir = DataDir();
	if (!G->Load(TCHAR_TO_UTF8(*Dir), &Err))
	{
		UE_LOG(LogDIEstate, Error, TEXT("The estate's ground didn't load from %s: %s"), *Dir, UTF8_TO_TCHAR(Err.c_str()));
		return;
	}
	GroundPtr = G;
	UE_LOG(LogDIEstate, Log, TEXT("The estate's ground: %d x %d points, %d bridges, loaded in %.0f ms"), G->Nx, G->Nz,
		int32(G->Decks.size()), (FPlatformTime::Seconds() - T0) * 1000.0);

	// The shed's inspection pit: no ground drawn there (the rut patch would fill it). Its blocks are where
	// the level put them, or where a baked map's yard rig carried them (ADIBakedGround, before BeginPlay).
	{
		static const FName PitTag(TEXT("DIShedPit"));
		FBox Pit(ForceInit);
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
			if (It->ActorHasTag(PitTag)) Pit += It->GetComponentsBoundingBox(true);
		if (Pit.IsValid)
		{
			std::vector<std::array<double, 4>> Holes;
			Holes.push_back({Pit.Min.X / 100.0 - 0.1, Pit.Min.Y / 100.0 - 0.1, Pit.Max.X / 100.0 + 0.1, Pit.Max.Y / 100.0 + 0.1});
			G->SetHoles(Holes);
			UE_LOG(LogDIEstate, Log, TEXT("[DeadIron] estate: no ground drawn in the shed's pit (%.1f, %.1f)..(%.1f, %.1f) m"), Pit.Min.X / 100.0, Pit.Min.Y / 100.0, Pit.Max.X / 100.0, Pit.Max.Y / 100.0);
		}
	}
	// The rut patch's survey, on every machine that draws (the view keeps the ground alive with it).
	if (UGroundMemorySubsystem* Mem = UGroundMemorySubsystem::Get(this))
	{
		struct FHeldSurvey final : DeadIronSim::IGroundSurvey
		{
			TSharedPtr<DeadIronSim::FEstateGround> Owner;
			DeadIronSim::FEstateSurvey View;
			explicit FHeldSurvey(TSharedPtr<DeadIronSim::FEstateGround> In) : Owner(In), View(*In) {}
			double Height(double X, double Z) const override { return View.Height(X, Z); }
			double Cell() const override { return View.Cell(); }
			bool Drawn(double X, double Z) const override { return View.Drawn(X, Z); }
			double Softness(double X, double Z) const override { return View.Softness(X, Z); }
			double DrySoftness(double X, double Z) const override { return View.DrySoftness(X, Z); }
		};
		Mem->SetSurvey(MakeShared<FHeldSurvey>(G));
		// The ways as years of traffic wore them (Sim/Map/WornWays.h): the ruts start there, on every machine.
		if (!G->Worn.Empty())
		{
			Mem->SetWorn(TSharedPtr<const DeadIronSim::IWornGround>(G, static_cast<const DeadIronSim::IWornGround*>(&G->Worn)));
			UE_LOG(LogDIEstate, Log, TEXT("[DeadIron] estate: %d ways worn in"), G->Worn.WayCount());
		}
	}
	// The trucks' ground, on the host (the sim runs nowhere else).
	if (HasAuthority())
		if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
		{
			Trucks->SetTerrain(GroundPtr.Get());
			bTerrainSet = true;
		}
	ShareGroundMaterial();
	// The ground view check (Docs/Map.md "The ground view check"): holes and the ground's colours, as drawn.
	if (ADIGroundViewTest::IsAsked() && GetNetMode() != NM_Client)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		GetWorld()->SpawnActor<ADIGroundViewTest>(ADIGroundViewTest::StaticClass(), FTransform::Identity, P);
	}
	// Tread pictures (Docs/Ground.md "Worn ways"): the ways' worn tracks, for judging by eye.
	if (ADITreadShots::IsAsked() && GetNetMode() != NM_Client)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		GetWorld()->SpawnActor<ADITreadShots>(ADITreadShots::StaticClass(), FTransform::Identity, P);
	}
}

void ADIEstate::EndPlay(const EEndPlayReason::Type Reason)
{
	if (bTerrainSet)
		if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this)) Trucks->SetTerrain(nullptr);
	bTerrainSet = false;
	if (LevelAddedHandle.IsValid()) FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedHandle);
	LevelAddedHandle.Reset();
	// (The rut patch's survey keeps its own hold on the ground; the next level sets its own.)
	Super::EndPlay(Reason);
}

void ADIEstate::ShareGroundMaterial()
{
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		TArray<UPrimitiveComponent*> Prims;
		It->GetComponents<UPrimitiveComponent>(Prims);
		for (UPrimitiveComponent* P : Prims)
			if (P && P->ComponentHasTag(TerrainTag) && !GroundBase) GroundBase = P->GetMaterial(0);
	}
	if (GroundBase)
	{
		GroundMid = UMaterialInstanceDynamic::Create(GroundBase, this, TEXT("MID_EstateGround"));
		if (UGroundMemorySubsystem* Mem = UGroundMemorySubsystem::Get(this)) Mem->AddGroundMaterial(GroundMid);
		for (TActorIterator<AActor> It(GetWorld()); It; ++It) ShareWith(*It);
	}
	if (!LevelAddedHandle.IsValid())
		LevelAddedHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &ADIEstate::OnLevelAdded);
	UE_LOG(LogDIEstate, Log, TEXT("The ground's material: %s"), GroundMid ? TEXT("shared by the terrain's tiles") : TEXT("no tiles loaded yet"));
}

void ADIEstate::OnLevelAdded(ULevel* Level, UWorld* World)
{
	if (!Level || World != GetWorld()) return;
	for (AActor* A : Level->Actors)
	{
		if (!A) continue;
		if (!GroundMid)
		{
			// The first tiles to arrive bring the base material.
			TArray<UPrimitiveComponent*> Prims;
			A->GetComponents<UPrimitiveComponent>(Prims);
			for (UPrimitiveComponent* P : Prims)
				if (P && P->ComponentHasTag(TerrainTag))
				{
					GroundBase = P->GetMaterial(0);
					GroundMid = UMaterialInstanceDynamic::Create(GroundBase, this, TEXT("MID_EstateGround"));
					if (UGroundMemorySubsystem* Mem = UGroundMemorySubsystem::Get(this)) Mem->AddGroundMaterial(GroundMid);
					break;
				}
		}
		ShareWith(A);
	}
}

void ADIEstate::AdoptTerrain(UPrimitiveComponent* Terrain)
{
	if (!Terrain) return;
	if (!GroundMid)
	{
		GroundBase = Terrain->GetMaterial(0);
		if (!GroundBase) return;
		GroundMid = UMaterialInstanceDynamic::Create(GroundBase, this, TEXT("MID_EstateGround"));
		if (UGroundMemorySubsystem* Mem = UGroundMemorySubsystem::Get(this)) Mem->AddGroundMaterial(GroundMid);
		UE_LOG(LogDIEstate, Log, TEXT("The ground's material: shared by the chunks built at run time"));
	}
	if (Terrain->GetMaterial(0) != GroundMid) Terrain->SetMaterial(0, GroundMid);
	if (UDIShadowCache* Cache = UDIShadowCache::Get(this)) Cache->AddGround(Terrain);
}

void ADIEstate::ShareWith(AActor* Actor)
{
	if (!Actor || !GroundMid) return;
	TArray<UPrimitiveComponent*> Prims;
	Actor->GetComponents<UPrimitiveComponent>(Prims);
	UDIShadowCache* Cache = UDIShadowCache::Get(this);
	for (UPrimitiveComponent* P : Prims)
		if (P && P->ComponentHasTag(TerrainTag))
		{
			if (P->GetMaterial(0) != GroundMid) P->SetMaterial(0, GroundMid);
			// (Its offset evaluated only while it does something: Map/DIShadowCache.)
			if (Cache) Cache->AddGround(P);
		}
}
