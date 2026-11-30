#include "Recovery/DIEstateJobs.h"
#include "Map/DIMaps.h"

#include <vector>

#include "Components/InstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Map/DIEstate.h"
#include "Map/DIFoliage.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sim/Foliage/EstateTrees.h"
#include "Sim/Map/EstateGround.h"
#include "Vehicle/DITruckFrame.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIEstateJobs, Log, All);

ADIEstateJobs::ADIEstateJobs()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;
	bReplicates = false;
	Posts = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Posts"));
	SetRootComponent(Posts);
	Posts->SetCollisionProfileName(TEXT("BlockAll"));
}

void ADIEstateJobs::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Waited += DeltaSeconds;
	const ADIEstate* Estate = ADIEstate::Find(this);
	if (!Estate || !Estate->Ground()) return;
	// The trees load a moment after the ground; a map without them places the posts alone (after 20 s).
	const ADIFoliage* Foliage = ADIFoliage::Find(this);
	const bool bTrees = Foliage && Foliage->Trees() && Foliage->Trees()->IsLoaded();
	if (!bTrees && Waited < 20.f) return;
	if (!bTrees) { UE_LOG(LogDIEstateJobs, Warning, TEXT("The estate's trees did not load: the recovery jobs have their posts only.")); }
	SetActorTickEnabled(false);
	Place(bTrees);
}

void ADIEstateJobs::Place(bool bTrees)
{
	UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	const DeadIronSim::FEstateGround* G = ADIEstate::Find(this)->Ground();
	if (!R || !G) return;
	auto GroundY = [G](double X, double Z) { return G->Height(X, Z); };

	// The posts: drawn, and anchors (first, so every machine numbers them alike).
	FString Text;
	TArray<TSharedPtr<FJsonValue>> List;
	// The map's own (map.json "extra" posts and jobs, Docs/Map.md "Map packs"): a map without them has none.
	const FString PostsPath = FDIMaps::ExtraFile(this, TEXT("posts"));
	if (PostsPath.IsEmpty())
	{
		UE_LOG(LogDIEstateJobs, Log, TEXT("This map has no winch posts or recovery jobs of its own"));
		return;
	}
	if (FFileHelper::LoadFileToString(Text, *PostsPath) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), List))
	{
		if (UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"))) Posts->SetStaticMesh(Cyl);
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
		{
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
			M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.2f, 0.13f, 0.07f));
			Posts->SetMaterial(0, M);
		}
		for (const TSharedPtr<FJsonValue>& V : List)
		{
			const TSharedPtr<FJsonObject> O = V.IsValid() ? V->AsObject() : nullptr;
			if (!O) continue;
			const double X = O->GetNumberField(TEXT("x")), Z = O->GetNumberField(TEXT("z")), Foot = G->Height(X, Z);
			// As the proving ground's: 0.24 m through, 1.2 m out of the ground, set 0.3 m in.
			Posts->AddInstance(FTransform(FQuat::Identity, DITruckFrame::ToUnreal(DeadIronSim::V3(X, Foot - 0.3 + 0.75, Z)), FVector(0.24, 0.24, 1.5)), true);
		}
		R->AddAnchorsFrom(PostsPath, GroundY);
	}
	else { UE_LOG(LogDIEstateJobs, Error, TEXT("The estate's winch posts did not load from %s"), *PostsPath); }

	// The solid trees near each job, in the trees' own order.
	const FString JobsPath = FDIMaps::ExtraFile(this, TEXT("jobs"));
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *JobsPath) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
	{
		UE_LOG(LogDIEstateJobs, Error, TEXT("The estate's recovery jobs did not load from %s"), *JobsPath);
		return;
	}
	if (bTrees)
	{
		const DeadIronSim::FEstateTrees& T = *ADIFoliage::Find(this)->Trees();
		const TArray<TSharedPtr<FJsonValue>>* Near = nullptr;
		int32 N = 0;
		if (Root->TryGetArrayField(TEXT("treesNear"), Near))
			for (const TSharedPtr<FJsonValue>& V : *Near)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				if (!O) continue;
				std::vector<size_t> Found;
				T.AnchorsNear(O->GetNumberField(TEXT("x")), O->GetNumberField(TEXT("z")), O->GetNumberField(TEXT("r")), Found);
				for (const size_t I : Found)
				{
					const DeadIronSim::FTree& Tree = T.Trees[I];
					R->AddAnchor(FName(*FString::Printf(TEXT("tree%llu"), (unsigned long long)I)), true, Tree.X, Tree.Z, G->Height(Tree.X, Tree.Z));
					N++;
				}
			}
		UE_LOG(LogDIEstateJobs, Log, TEXT("%d trees near the recovery jobs are anchors."), N);
	}

	if (HasAuthority() && GetNetMode() != NM_Client)
		{ UE_LOG(LogDIEstateJobs, Log, TEXT("%d recovery jobs stood on the estate."), R->StandJobsFrom(JobsPath, GroundY)); }
}
