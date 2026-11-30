// Flung mud, drawn (DIFlungMud.h).
#include "Mud/DIFlungMud.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Sim/Mud/MudFling.h"
#include "Vehicle/DITruckFrame.h"

namespace
{
// Tools/ue_build_mud.py; the engine's sphere and the ground's clod material if it hasn't been run.
const TCHAR* GlobMeshPath = TEXT("/Game/Mud/SM_MudGlob.SM_MudGlob");
const TCHAR* FleckMeshPath = TEXT("/Game/Mud/SM_MudFleck.SM_MudFleck");
const TCHAR* FallbackMeshPath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
const TCHAR* MaterialPath = TEXT("/Game/Mud/M_MudFlung.M_MudFlung");
const TCHAR* FallbackMaterialPath = TEXT("/Game/Ground/M_MudClod.M_MudClod");

UInstancedStaticMeshComponent* MakeIsm(AActor* Owner, const TCHAR* Name)
{
	UInstancedStaticMeshComponent* C = Owner->CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->bDisableCollision = true;
	// Bits of mud: their shadows would cost more than they show (and moving instances spoil cached shadow pages).
	C->SetCastShadow(false);
	C->ComponentTags.Add(TEXT("DINotGround"));
	return C;
}

void Dress(UInstancedStaticMeshComponent* C, const TCHAR* MeshPath, bool& bWarned)
{
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, MeshPath);
	if (!Mesh)
	{
		if (!bWarned) { UE_LOG(LogTemp, Warning, TEXT("[DeadIron] %s missing: run Tools/ue_build_mud.py. Flung mud is drawn as spheres."), MeshPath); }
		bWarned = true;
		Mesh = LoadObject<UStaticMesh>(nullptr, FallbackMeshPath);
	}
	if (Mesh) C->SetStaticMesh(Mesh);
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, MaterialPath);
	if (!Mat) Mat = LoadObject<UMaterialInterface>(nullptr, FallbackMaterialPath);
	if (Mat) C->SetMaterial(0, Mat);
}
} // namespace

ADIFlungMud::ADIFlungMud()
{
	PrimaryActorTick.bCanEverTick = false; // UDIMudSubsystem moves it on, after the trucks are drawn
	bReplicates = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Globs = MakeIsm(this, TEXT("Globs"));
	Globs->SetupAttachment(Root);
	Flecks = MakeIsm(this, TEXT("Flecks"));
	Flecks->SetupAttachment(Root);
	Tags.Add(TEXT("DINotGround"));
}

void ADIFlungMud::BeginPlay()
{
	Super::BeginPlay();
	bool bWarned = false;
	Dress(Globs, GlobMeshPath, bWarned);
	Dress(Flecks, FleckMeshPath, bWarned);
	Globs->SetVisibility(false);
	Flecks->SetVisibility(false);
}

namespace
{
// One instance per bit of the pool, for good; those not flying are shrunk to nothing. (A plain instanced
// mesh, not a hierarchical one: these move every frame, and a tree would be rebuilt.)
void Fit(UInstancedStaticMeshComponent* C, TArray<FTransform>& Shown, int32 N)
{
	if (Shown.Num() == N) return;
	C->ClearInstances();
	Shown.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), N);
	C->AddInstances(Shown, false, true);
}
} // namespace

void ADIFlungMud::Show(const DeadIronSim::FMudFling& Fling, double Now)
{
	using DeadIronSim::FMudBit;
	const std::vector<FMudBit>& G = Fling.Globs();
	const std::vector<FMudBit>& F = Fling.Specks();
	Fit(Globs, GlobShown, int32(G.size()));
	Fit(Flecks, FleckShown, int32(F.size()));
	if (Tumble.Num() != GlobShown.Num())
	{
		FRandomStream R(11);
		Tumble.SetNum(GlobShown.Num());
		for (FVector& T : Tumble) T = FVector(R.FRandRange(0, UE_TWO_PI), R.FRandRange(-14.0, 14.0), R.FRandRange(0.7, 1.0));
	}
	const FTransform None(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);

	const bool bGlobs = Fling.GlobsFlying() > 0;
	if (bGlobs || bGlobsWere)
	{
		for (int32 K = 0; K < GlobShown.Num(); ++K)
		{
			const FMudBit& B = G[size_t(K)];
			if (B.Life <= 0)
			{
				GlobShown[K] = None;
				continue;
			}
			const FVector V = DITruckFrame::DirToUnreal(B.Vel);
			const double Speed = V.Size();
			// Along its way, rolling about it; drawn out a little by its speed (a wet glob stretches as it flies).
			const FQuat Way = Speed > 0.1 ? FRotationMatrix::MakeFromX(V).ToQuat() : FQuat::Identity;
			const FQuat Roll(FVector::XAxisVector, Tumble[K].X + Tumble[K].Y * (Now + K * 0.37));
			const double S = B.Size; // the mesh is 1 m across
			GlobShown[K] = FTransform(Way * Roll, DITruckFrame::ToUnreal(B.Pos), FVector(S * (1.0 + FMath::Min(0.8, Speed * 0.04)), S * 0.85, S * 0.75 * Tumble[K].Z));
		}
		Globs->BatchUpdateInstancesTransforms(0, GlobShown, true, true, true);
		Globs->SetVisibility(bGlobs);
		bGlobsWere = bGlobs;
	}

	const bool bFlecks = Fling.SpecksFlying() > 0;
	if (bFlecks || bFlecksWere)
	{
		for (int32 K = 0; K < FleckShown.Num(); ++K)
		{
			const FMudBit& B = F[size_t(K)];
			if (B.Life <= 0)
			{
				FleckShown[K] = None;
				continue;
			}
			const FVector V = DITruckFrame::DirToUnreal(B.Vel);
			const double Speed = V.Size();
			const FQuat Way = Speed > 0.1 ? FRotationMatrix::MakeFromX(V).ToQuat() : FQuat::Identity;
			// A short streak: how far it goes in about a 90th of a second.
			const double S = B.Size;
			FleckShown[K] = FTransform(Way, DITruckFrame::ToUnreal(B.Pos), FVector(S + Speed / 90.0, S, S));
		}
		Flecks->BatchUpdateInstancesTransforms(0, FleckShown, true, true, true);
		Flecks->SetVisibility(bFlecks);
		bFlecksWere = bFlecks;
	}
}
