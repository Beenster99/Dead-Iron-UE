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
const TCHAR* GlobMeshPaths[ADIFlungMud::GlobShapes] = {
	TEXT("/Game/Mud/SM_MudGlob0.SM_MudGlob0"), TEXT("/Game/Mud/SM_MudGlob1.SM_MudGlob1"), TEXT("/Game/Mud/SM_MudGlob2.SM_MudGlob2")};
const TCHAR* FleckMeshPath = TEXT("/Game/Mud/SM_MudFleck.SM_MudFleck");
const TCHAR* FallbackMeshPath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
const TCHAR* MaterialPath = TEXT("/Game/Mud/M_MudFlung.M_MudFlung");
const TCHAR* FallbackMaterialPath = TEXT("/Game/Ground/M_MudClod.M_MudClod");

UInstancedStaticMeshComponent* MakeIsm(AActor* Owner, const FName Name)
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

// Returns false if it had to fall back to a stand-in.
bool Dress(UInstancedStaticMeshComponent* C, const TCHAR* MeshPath)
{
	bool bReal = true;
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, MeshPath);
	if (!Mesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("[DeadIron] %s missing: run Tools/ue_build_mud.py. Flung mud is drawn as spheres."), MeshPath);
		bReal = false;
		Mesh = LoadObject<UStaticMesh>(nullptr, FallbackMeshPath);
	}
	if (Mesh) C->SetStaticMesh(Mesh);
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, MaterialPath);
	if (!Mat)
	{
		bReal = false;
		Mat = LoadObject<UMaterialInterface>(nullptr, FallbackMaterialPath);
	}
	if (Mat) C->SetMaterial(0, Mat);
	return bReal;
}
} // namespace

ADIFlungMud::ADIFlungMud()
{
	PrimaryActorTick.bCanEverTick = false; // UDIMudSubsystem moves it on, after the trucks are drawn
	bReplicates = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	for (int32 I = 0; I < GlobShapes; ++I)
	{
		UInstancedStaticMeshComponent* G = MakeIsm(this, FName(*FString::Printf(TEXT("Globs%d"), I)));
		G->SetupAttachment(Root);
		Globs.Add(G);
	}
	Flecks = MakeIsm(this, TEXT("Flecks"));
	Flecks->SetupAttachment(Root);
	Tags.Add(TEXT("DINotGround"));
}

void ADIFlungMud::BeginPlay()
{
	Super::BeginPlay();
	bool bReal = true;
	for (int32 I = 0; I < Globs.Num(); ++I) bReal &= Dress(Globs[I], GlobMeshPaths[I]);
	bReal &= Dress(Flecks, FleckMeshPath);
	bStandIn = !bReal;
	for (UInstancedStaticMeshComponent* G : Globs) G->SetVisibility(false);
	Flecks->SetVisibility(false);
}

FString ADIFlungMud::Describe() const
{
	FString Out;
	auto One = [&Out](const UInstancedStaticMeshComponent* C) {
		const UStaticMesh* M = C ? C->GetStaticMesh() : nullptr;
		const UMaterialInterface* Mat = C ? C->GetMaterial(0) : nullptr;
		Out += FString::Printf(TEXT("%s%s %d tris in %s"), Out.IsEmpty() ? TEXT("") : TEXT(", "), M ? *M->GetName() : TEXT("no mesh"),
			M ? M->GetNumTriangles(0) : 0, Mat ? *Mat->GetName() : TEXT("no material"));
	};
	for (const TObjectPtr<UInstancedStaticMeshComponent>& G : Globs) One(G);
	One(Flecks);
	return Out;
}

int32 ADIFlungMud::Triangles(int32 Which) const
{
	const UInstancedStaticMeshComponent* C = Which < Globs.Num() ? Globs[Which].Get() : Flecks.Get();
	const UStaticMesh* M = C ? C->GetStaticMesh() : nullptr;
	return M ? M->GetNumTriangles(0) : 0;
}

namespace
{
// One instance per bit, for good; those not flying are shrunk to nothing. (A plain instanced mesh, not a
// hierarchical one: these move every frame, and a tree would be rebuilt.)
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
	const int32 NG = int32(G.size());
	// Glob K is drawn as shape K % 3, its slot there K / 3.
	for (int32 S = 0; S < GlobShapes; ++S) Fit(Globs[S], GlobShown[S], (NG + GlobShapes - 1 - S) / GlobShapes);
	Fit(Flecks, FleckShown, int32(F.size()));
	if (Tumble.Num() != NG)
	{
		FRandomStream R(11);
		Tumble.SetNum(NG);
		for (FVector& T : Tumble) T = FVector(R.FRandRange(0, UE_TWO_PI), R.FRandRange(-14.0, 14.0), R.FRandRange(0.75, 1.0));
	}
	const FTransform None(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);

	const bool bGlobs = Fling.GlobsFlying() > 0;
	if (bGlobs || bGlobsWere)
	{
		for (int32 K = 0; K < NG; ++K)
		{
			const FMudBit& B = G[size_t(K)];
			FTransform& Out = GlobShown[K % GlobShapes][K / GlobShapes];
			if (B.Life <= 0)
			{
				Out = None;
				continue;
			}
			const FVector V = DITruckFrame::DirToUnreal(B.Vel);
			const double Speed = V.Size();
			// Along its way, rolling about it; drawn out a little by its speed (a wet glob stretches as it flies).
			const FQuat Way = Speed > 0.1 ? FRotationMatrix::MakeFromX(V).ToQuat() : FQuat::Identity;
			const FQuat Roll(FVector::XAxisVector, Tumble[K].X + Tumble[K].Y * (Now + K * 0.37));
			const double S = B.Size; // the mesh is 1 m across
			Out = FTransform(Way * Roll, DITruckFrame::ToUnreal(B.Pos), FVector(S * (1.0 + FMath::Min(0.6, Speed * 0.03)), S * 0.9, S * 0.85 * Tumble[K].Z));
		}
		for (int32 S = 0; S < GlobShapes; ++S)
		{
			Globs[S]->BatchUpdateInstancesTransforms(0, GlobShown[S], true, true, true);
			Globs[S]->SetVisibility(bGlobs);
		}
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
			// A short streak: how far it goes in about a 120th of a second, never more than 6 times its width.
			const double S = B.Size;
			FleckShown[K] = FTransform(Way, DITruckFrame::ToUnreal(B.Pos), FVector(FMath::Min(S * 6.0, S + Speed / 120.0), S, S));
		}
		Flecks->BatchUpdateInstancesTransforms(0, FleckShown, true, true, true);
		Flecks->SetVisibility(bFlecks);
		bFlecksWere = bFlecks;
	}
}
