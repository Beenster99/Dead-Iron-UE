// Flung mud, drawn (DIFlungMud.h).
#include "Mud/DIFlungMud.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "NiagaraSystem.h"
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
	// The Niagara GPU system that draws them (the instanced meshes above stay hidden: its stand-in).
	UNiagaraSystem* Ns = FPackageName::DoesPackageExist(TEXT("/Game/Mud/NS_DIMudFling"))
		? LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Mud/NS_DIMudFling.NS_DIMudFling"), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
	if (Ns && GetNetMode() != NM_DedicatedServer)
	{
		Fx = NewObject<UNiagaraComponent>(this, TEXT("MudFx"));
		Fx->SetAsset(Ns);
		Fx->SetAutoActivate(true);
		Fx->SetCastShadow(false);
		Fx->SetUsingAbsoluteLocation(true);
		Fx->SetUsingAbsoluteRotation(true);
		Fx->SetUsingAbsoluteScale(true);
		Fx->SetupAttachment(GetRootComponent());
		Fx->RegisterComponent();
		Fx->SetVariableInt(TEXT("User.GlobCount"), 0);
		Fx->SetVariableInt(TEXT("User.FleckCount"), 0);
		Fx->SetVariableInt(TEXT("User.DripCount"), 0);
		Fx->Activate(true);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[DeadIron] mud: no /Game/Mud/NS_DIMudFling (run Tools/ue_build_mud.py): flung mud drawn by the instanced stand-in"));
	}
}

FString ADIFlungMud::Describe() const
{
	FString Out = Fx ? TEXT("Niagara NS_DIMudFling: ") : TEXT("instanced stand-in: ");
	const int32 Head = Out.Len();
	auto One = [&Out, Head](const UInstancedStaticMeshComponent* C) {
		const UStaticMesh* M = C ? C->GetStaticMesh() : nullptr;
		const UMaterialInterface* Mat = C ? C->GetMaterial(0) : nullptr;
		Out += FString::Printf(TEXT("%s%s %d tris in %s"), Out.Len() == Head ? TEXT("") : TEXT(", "), M ? *M->GetName() : TEXT("no mesh"),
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
	if (Fx)
	{
		ShowNiagara(Fling, Now);
		return;
	}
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

void ADIFlungMud::ShowNiagara(const DeadIronSim::FMudFling& Fling, double Now)
{
	using DeadIronSim::FMudBit;
	// The bits in the air this frame, measured from the middle of them all (small floats on the GPU).
	FBox Box(ForceInit);
	auto Gather = [&Box](const std::vector<FMudBit>& Bits) {
		for (const FMudBit& B : Bits)
			if (B.Life > 0) Box += DITruckFrame::ToUnreal(B.Pos);
	};
	Gather(Fling.Globs());
	Gather(Fling.Specks());
	const FVector Mid = Box.IsValid ? Box.GetCenter() : Fx->GetComponentLocation();
	auto Fill = [&Mid](const std::vector<FMudBit>& Bits, TArray<FVector4f>& At, TArray<FVector4f>& Vel) {
		At.Reset();
		Vel.Reset();
		for (int32 K = 0; K < int32(Bits.size()); ++K)
		{
			const FMudBit& B = Bits[size_t(K)];
			if (B.Life <= 0) continue;
			const FVector P = DITruckFrame::ToUnreal(B.Pos) - Mid;
			const FVector V = DITruckFrame::DirToUnreal(B.Vel) * 100.0; // m/s to cm/s
			At.Add(FVector4f(float(P.X), float(P.Y), float(P.Z), float(B.Size)));
			Vel.Add(FVector4f(float(V.X), float(V.Y), float(V.Z), float(K)));
		}
	};
	Fill(Fling.Globs(), FxGlobAt, FxGlobVel);
	Fill(Fling.Specks(), FxFleckAt, FxFleckVel);
	if (Box.IsValid)
	{
		Fx->SetWorldLocation(Mid);
		// Its bounds round what flies (and the drips falling off it), not a fixed box somewhere else.
		const FVector Half = Box.GetExtent() + FVector(400.0);
		Fx->SetSystemFixedBounds(FBox(-Half, Half));
	}
	Fx->SetVariablePosition(TEXT("User.Origin"), Mid);
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector4(Fx, TEXT("User.GlobAt"), TConstArrayView<FVector4f>(FxGlobAt));
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector4(Fx, TEXT("User.GlobVel"), TConstArrayView<FVector4f>(FxGlobVel));
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector4(Fx, TEXT("User.FleckAt"), TConstArrayView<FVector4f>(FxFleckAt));
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector4(Fx, TEXT("User.FleckVel"), TConstArrayView<FVector4f>(FxFleckVel));
	Fx->SetVariableInt(TEXT("User.GlobCount"), FxGlobAt.Num());
	Fx->SetVariableInt(TEXT("User.FleckCount"), FxFleckAt.Num());
	// Drips: two and a half a second off every flying glob (at most 80 a frame).
	const double Dt = FxLast >= 0.0 ? FMath::Clamp(Now - FxLast, 0.0, 0.1) : 0.0;
	FxLast = Now;
	DripsDue = FxGlobAt.Num() ? DripsDue + 2.5 * FxGlobAt.Num() * Dt : 0.0;
	const int32 Drips = FMath::Min(80, int32(DripsDue));
	DripsDue -= Drips;
	Fx->SetVariableInt(TEXT("User.DripCount"), Drips);
}
