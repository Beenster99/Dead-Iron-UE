#include "Kit/DIFluidDraw.h"

#include "DeadIron.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace DIFluidDraw
{
const DeadIronFluid::Vessel* VesselOf(FName Kind, float Litres)
{
	// (Kept for the game's life: every can of a kind shares its shapes.)
	static TMap<FString, TSharedPtr<DeadIronFluid::Vessel>> Built;
	const FString Key = FString::Printf(TEXT("%s@%.2f"), *Kind.ToString(), Litres);
	if (const TSharedPtr<DeadIronFluid::Vessel>* Have = Built.Find(Key)) return Have->Get();
	TSharedPtr<DeadIronFluid::Vessel> V = MakeShared<DeadIronFluid::Vessel>();
	if (!DeadIronFluid::Build(TCHAR_TO_UTF8(*Kind.ToString()), Litres, *V)) V.Reset();
	else
	{
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] fluids: %s drawn as a can of %.0f l (shell %d tris, cap %d, fluid %d; holds %.1f l)"), *Kind.ToString(), Litres,
			V->Shell.Triangles(), V->Cap.Triangles(), V->Liquid.Triangles(), V->InnerLitres);
	}
	Built.Add(Key, V);
	return V.Get();
}

const DeadIronFluid::Geo& CapOf(float Radius)
{
	static TMap<int32, TSharedPtr<DeadIronFluid::Geo>> Built;
	const int32 Key = FMath::RoundToInt(Radius * 10.f);
	if (const TSharedPtr<DeadIronFluid::Geo>* Have = Built.Find(Key)) return **Have;
	TSharedPtr<DeadIronFluid::Geo> G = MakeShared<DeadIronFluid::Geo>();
	DeadIronFluid::CapShape(Radius, *G);
	Built.Add(Key, G);
	return *G;
}

void SetGeo(UProceduralMeshComponent* M, const DeadIronFluid::Geo& G)
{
	if (!M) return;
	M->ClearAllMeshSections();
	if (G.Empty()) return;
	TArray<FVector> Pos, Nrm;
	TArray<FVector2D> Uv;
	TArray<FLinearColor> Col;
	TArray<FProcMeshTangent> Tan;
	TArray<int32> Tri;
	const int32 N = int32(G.P.size());
	Pos.Reserve(N);
	Nrm.Reserve(N);
	Uv.Reserve(N);
	Col.Reserve(N);
	Tan.Reserve(N);
	for (int32 i = 0; i < N; i++)
	{
		const FVector Nv = ToVector(G.N[size_t(i)]).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		Pos.Add(ToVector(G.P[size_t(i)]));
		Nrm.Add(Nv);
		Uv.Add(FVector2D(G.U[size_t(i)], G.V[size_t(i)]));
		Col.Add(FLinearColor(G.Label[size_t(i)], 0.f, 0.f, 1.f));
		const FVector Across = FMath::Abs(Nv.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector;
		Tan.Add(FProcMeshTangent(FVector::CrossProduct(Across, Nv).GetSafeNormal(), false));
	}
	Tri.Reserve(int32(G.T.size()));
	for (const int I : G.T) Tri.Add(I);
	M->CreateMeshSection_LinearColor(0, Pos, Tri, Nrm, Uv, Col, Tan, false);
}

UProceduralMeshComponent* Make(AActor* Owner, USceneComponent* Parent, const DeadIronFluid::Geo& G, UMaterialInterface* Material, FName Name)
{
	if (!Owner || G.Empty()) return nullptr;
	UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(Owner, Name);
	M->SetupAttachment(Parent ? Parent : Owner->GetRootComponent());
	M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M->SetGenerateOverlapEvents(false);
	M->bUseAsyncCooking = false;
	SetGeo(M, G);
	if (Material) M->SetMaterial(0, Material);
	M->RegisterComponent();
	return M;
}

UMaterialInterface* Master(const TCHAR* Name)
{
	static TMap<FString, TWeakObjectPtr<UMaterialInterface>> Found;
	static TSet<FString> Said;
	if (const TWeakObjectPtr<UMaterialInterface>* M = Found.Find(Name))
		if (M->IsValid()) return M->Get();
	UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Fix/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (M) Found.Add(Name, M);
	else if (!Said.Contains(Name))
	{
		Said.Add(Name);
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] fluids: no /Game/Fix/%s yet (Tools/ue_build_fix.py): the cans are drawn opaque"), Name);
	}
	return M;
}

UMaterialInterface* Void(UObject* Outer)
{
	if (UMaterialInterface* M = Master(TEXT("M_Void"))) return M;
	return Solid(Outer, FLinearColor::Black);
}

UMaterialInstanceDynamic* Solid(UObject* Outer, const FLinearColor& Colour)
{
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!Base) return nullptr;
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, Outer);
	M->SetVectorParameterValue(TEXT("Color"), Colour);
	return M;
}

UMaterialInterface* Plastic(UObject* Outer, const FLinearColor& Tint, const FLinearColor& LabelColour, float Opacity, float Roughness, bool& bSeeThrough)
{
	bSeeThrough = false;
	UMaterialInterface* Base = Master(TEXT("M_FluidShell"));
	if (!Base) return Solid(Outer, Tint);
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, Outer);
	M->SetVectorParameterValue(TEXT("Color"), Tint);
	M->SetVectorParameterValue(TEXT("LabelColor"), LabelColour);
	M->SetScalarParameterValue(TEXT("Opacity"), Opacity);
	M->SetScalarParameterValue(TEXT("Roughness"), Roughness);
	bSeeThrough = true;
	return M;
}

FLinearColor FluidColour(FName Kind)
{
	if (Kind == TEXT("water")) return FLinearColor(0.55f, 0.72f, 0.78f);
	if (Kind == TEXT("engineOil")) return FLinearColor(0.55f, 0.36f, 0.06f);
	if (Kind == TEXT("gearOil")) return FLinearColor(0.42f, 0.24f, 0.05f);
	if (Kind == TEXT("brakeFluid")) return FLinearColor(0.85f, 0.78f, 0.45f);
	if (Kind == TEXT("jerry")) return FLinearColor(0.62f, 0.5f, 0.2f);
	if (Kind == TEXT("petrol")) return FLinearColor(0.78f, 0.7f, 0.42f);
	// (Used oil, as it comes out of a sump: Kit/DIDrainTub draws a tub's catch between this and coolant's.)
	if (Kind == TEXT("drainTub") || Kind == TEXT("wasteDrum") || Kind == TEXT("usedOil")) return FLinearColor(0.1f, 0.065f, 0.03f);
	if (Kind == TEXT("coolant")) return FLinearColor(0.25f, 0.62f, 0.3f);
	return FLinearColor(0.5f, 0.5f, 0.5f);
}

namespace
{
FLinearColor Lighter(const FLinearColor& C, float K) { return FLinearColor(FMath::Lerp(C.R, 1.f, K), FMath::Lerp(C.G, 1.f, K), FMath::Lerp(C.B, 1.f, K), 1.f); }
} // namespace

bool MakeLiquid(AActor* Owner, USceneComponent* Parent, const DeadIronFluid::Vessel& V, FName Kind, FLiquid& Out)
{
	Out = FLiquid();
	UMaterialInterface* Base = Master(TEXT("M_FluidLiquid"));
	if (!Base) return false;
	UMaterialInstanceDynamic* LM = UMaterialInstanceDynamic::Create(Base, Owner);
	UProceduralMeshComponent* L = Make(Owner, Parent, V.Liquid, LM, *FString::Printf(TEXT("%s_Fluid"), *Kind.ToString()));
	if (!L) return false;
	L->SetCastShadow(false);
	L->ComponentTags.Add(TEXT("FluidLiquid"));
	Out.Mesh = L;
	Out.Material = LM;
	Out.Vessel = &V;
	return true;
}

void Update(FLiquid& L, float Fill, const FLinearColor& Colour, float Dt)
{
	UProceduralMeshComponent* Mesh = L.Mesh.Get();
	UMaterialInstanceDynamic* M = L.Material.Get();
	if (!Mesh || !M || !L.Vessel) return;
	const float Want = FMath::Clamp(Fill, 0.f, 1.f);
	// The level follows what's in it, quickly (a pour is told in steps).
	L.Shown = L.Shown < 0.f ? Want : FMath::FInterpTo(L.Shown, Want, Dt, 3.f);
	if (L.Shown < 0.004f)
	{
		Mesh->SetVisibility(false);
		return;
	}
	Mesh->SetVisibility(true);
	const FTransform Xf = Mesh->GetComponentTransform();
	L.Normal = ToVector(DeadIronFluid::StepSlosh(L.Slosh, ToVec(Xf.GetLocation()), Dt, L.Vessel->Freq));
	const double H = DeadIronFluid::SurfaceHeight(*L.Vessel, L.Shown);
	const FVector Point = Xf.TransformPosition(FVector(L.Vessel->AxisX, L.Vessel->AxisY, H));
	M->SetVectorParameterValue(TEXT("PlaneP"), FLinearColor(float(Point.X), float(Point.Y), float(Point.Z), 0.f));
	M->SetVectorParameterValue(TEXT("PlaneN"), FLinearColor(float(L.Normal.X), float(L.Normal.Y), float(L.Normal.Z), 0.f));
	M->SetVectorParameterValue(TEXT("Color"), Colour);
	M->SetVectorParameterValue(TEXT("SurfaceColor"), Lighter(Colour, 0.12f));
}
} // namespace DIFluidDraw
