#include "Condition/DIConditionLook.h"
#include "Vehicle/DIPartIds.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Condition/DIConditionShapes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Sim/Condition/Damage.h"
#include "Sim/Condition/Filler.h"
#include "Sim/Condition/RustField.h"
#include "Sim/Repair/Repair.h"
#include "Sim/Weld/Plate.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Weld/DIWeldSubsystem.h"
#include "Workshop/DIPartShapes.h"

namespace DIConditionLookDetail
{
struct FTwin
{
	TWeakObjectPtr<UStaticMeshComponent> Part;
	TWeakObjectPtr<UProceduralMeshComponent> Mesh;
	TArray<FDIPartDent> Dents;   // as last pressed
	int32 Bend = 0;              // its bend as last pressed, in fiftieths (Sim/Repair)
	TArray<FName> Slots;         // each section's material slot on the part
};
TArray<FTwin>& Twins()
{
	static TArray<FTwin> T;
	return T;
}
FTwin* Find(const UStaticMeshComponent* C)
{
	for (FTwin& T : Twins())
		if (T.Part.Get() == C) return &T;
	return nullptr;
}
bool SameShape(const TArray<FDIPartDent>& A, const TArray<FDIPartDent>& B)
{
	if (A.Num() != B.Num()) return false;
	for (int32 I = 0; I < A.Num(); ++I)
		if (A[I].At != B[I].At || A[I].Into != B[I].Into || A[I].R != B[I].R || A[I].Depth != B[I].Depth || A[I].Seed != B[I].Seed) return false;
	return true;
}

void Drop(UStaticMeshComponent* C)
{
	TArray<FTwin>& L = Twins();
	for (int32 I = L.Num() - 1; I >= 0; --I)
		if (L[I].Part.Get() == C)
		{
			if (UProceduralMeshComponent* M = L[I].Mesh.Get()) M->DestroyComponent();
			L.RemoveAt(I);
		}
	C->SetHiddenInGame(false);
}

// The part drawn dented: its .glb's corners in its mesh's frame (cm), every surface a section,
// cut finer and pressed where its dents are (Sim/Condition Press), on a procedural mesh hung under it.
// Its dents still in it (one tapped out stays on, flat, for the paint knocked off round it) and its bend.
TArray<FDIPartDent> Standing(const TArray<FDIPartDent>& Dents)
{
	TArray<FDIPartDent> Out;
	for (const FDIPartDent& D : Dents)
		if (D.Depth > 0) Out.Add(D);
	return Out;
}
int32 BendStep(float Bend) { return FMath::Clamp(FMath::RoundToInt(Bend * 50.f), 0, 50); }

void Press(UStaticMeshComponent* C, FName Kind, FName Part, const TArray<FDIPartDent>& Dents, int32 Bend)
{
	const FDIConditionShape* S = DIConditionShapes::ShapeOf(Kind, Part, C->GetStaticMesh());   // (the rebuilt look's shape when it is drawn)
	if (!S) return;
	// (The workshop's axis check against the imported mesh, once a kind.)
	DIPartShapes::ShapeOf(Kind, Part, C->GetStaticMesh());
	std::vector<DeadIronCondition::PartDent> Sim;
	for (const FDIPartDent& D : Dents) Sim.push_back(D.ToSim());
	std::vector<DeadIronCondition::Dent> Drawn = DeadIronCondition::DrawnDents(Sim);
	// (A bend: a wide push in at one end of it, Sim/Repair.)
	for (const DeadIronCondition::Dent& D : DeadIronRepair::BendDents(S->Geom, Bend / 50.0, int32(FCrc::StrCrc32(*Part.ToString()) & 0xffff))) Drawn.push_back(D);
	// (The dents in the mesh's frame: metres along its axes.)
	for (DeadIronCondition::Dent& D : Drawn)
	{
		const FVector At = DIPartShapes::ToMesh(Kind, D.At) / 100.0;
		const FVector In = DIPartShapes::DirToMesh(Kind, D.Into);
		D.At = DeadIronSim::V3(At.X, At.Y, At.Z);
		D.Into = DeadIronSim::V3(In.X, In.Y, In.Z);
		if (D.Wide <= 0) continue;
		// (A crease's run: its ends too.)
		const FVector A = DIPartShapes::ToMesh(Kind, D.CrA) / 100.0, B = DIPartShapes::ToMesh(Kind, D.CrB) / 100.0;
		D.CrA = DeadIronSim::V3(A.X, A.Y, A.Z);
		D.CrB = DeadIronSim::V3(B.X, B.Y, B.Z);
	}
	FTwin* T = Find(C);
	if (!T)
	{
		FTwin New;
		New.Part = C;
		UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(C->GetOwner(), MakeUniqueObjectName(C->GetOwner(), UProceduralMeshComponent::StaticClass(), FName(*(TEXT("Dented_") + Part.ToString()))));
		M->SetupAttachment(C);
		M->SetRelativeTransform(FTransform::Identity);
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->SetCastShadow(C->CastShadow);
		M->bUseAsyncCooking = true;
		M->RegisterComponent();
		New.Mesh = M;
		Twins().Add(New);
		T = &Twins().Last();
	}
	UProceduralMeshComponent* M = T->Mesh.Get();
	if (!M) return;
	M->ClearAllMeshSections();
	T->Slots.Reset();
	// Each corner: position (3), normal (3), UV0 (2), rust box (4), colour (3).
	constexpr int32 Stride = 15;
	int32 Section = 0;
	for (const DeadIronWorkshop::GlbPrimitive& P : S->Prims)
	{
		DeadIronCondition::Mesh Mesh;
		Mesh.Stride = Stride, Mesh.Pos = 0, Mesh.Nrm = 3;
		Mesh.V.reserve(P.Idx.size() * Stride);
		for (uint32_t I : P.Idx)
		{
			const FVector V = DIPartShapes::ToMesh(Kind, P.Pos[I]);
			const FVector N = I < P.Nrm.size() ? DIPartShapes::DirToMesh(Kind, P.Nrm[I]) : FVector::UpVector;
			const float* Uv = P.Uv.size() >= (I + 1) * 2 ? &P.Uv[I * 2] : nullptr;
			const float* B = P.Box.size() >= (I + 1) * 4 ? &P.Box[I * 4] : nullptr;
			const float* Co = P.Col.size() >= (I + 1) * 3 ? &P.Col[I * 3] : nullptr;
			const float Corner[Stride] = {float(V.X), float(V.Y), float(V.Z), float(N.X), float(N.Y), float(N.Z), Uv ? Uv[0] : 0.f, Uv ? Uv[1] : 0.f,
				B ? B[0] : 0.f, B ? B[1] : 0.f, B ? B[2] : 0.f, B ? B[3] : 0.f, Co ? Co[0] : 1.f, Co ? Co[1] : 1.f, Co ? Co[2] : 1.f};
			Mesh.V.insert(Mesh.V.end(), Corner, Corner + Stride);
		}
		DeadIronCondition::Press(Mesh, Drawn, 100.0, 120000);
		const int32 N = int32(Mesh.Corners());
		TArray<FVector> Pos;
		TArray<int32> Tri;
		TArray<FVector> Nrm;
		TArray<FVector2D> Uv0, Uv1, Uv2, Uv3;
		TArray<FLinearColor> Col;
		TArray<FProcMeshTangent> Tan;
		Pos.SetNumUninitialized(N), Tri.SetNumUninitialized(N), Nrm.SetNumUninitialized(N);
		Uv0.SetNumUninitialized(N), Uv1.SetNumUninitialized(N), Uv2.SetNumUninitialized(N), Col.SetNumUninitialized(N);
		for (int32 I = 0; I < N; ++I)
		{
			const float* V = &Mesh.V[size_t(I) * Stride];
			Pos[I] = FVector(V[0], V[1], V[2]);
			Nrm[I] = FVector(V[3], V[4], V[5]);
			Uv0[I] = FVector2D(V[6], V[7]);
			Uv1[I] = FVector2D(V[8], V[9]);
			Uv2[I] = FVector2D(V[10], V[11]);
			Col[I] = FLinearColor(V[12], V[13], V[14], 1.f);
			Tri[I] = I;
		}
		// (The importer turns a glTF triangle's winding with its axes: keep the faces out.)
		for (int32 I = 0; I + 2 < N; I += 3)
		{
			const FVector F = FVector::CrossProduct(Pos[I + 2] - Pos[I], Pos[I + 1] - Pos[I]);
			if (FVector::DotProduct(F, Nrm[I] + Nrm[I + 1] + Nrm[I + 2]) < 0) Swap(Tri[I + 1], Tri[I + 2]);
		}
		M->CreateMeshSection_LinearColor(Section, Pos, Tri, Nrm, Uv0, Uv1, Uv2, Uv3, Col, Tan, false);
		const FName Slot(UTF8_TO_TCHAR(P.Material.c_str()));
		T->Slots.Add(Slot);
		const int32 Mi = C->GetMaterialIndex(Slot);
		M->SetMaterial(Section, C->GetMaterial(Mi == INDEX_NONE ? 0 : Mi));
		Section++;
	}
	T->Dents = Dents;
	T->Bend = Bend;
	// (The part's own flag: IsVisible() turns false in a game world once the part is hidden in game below.)
	M->SetVisibility(C->GetVisibleFlag());
	C->SetHiddenInGame(true);
}

// Steel plates welded over its holes (Sim/Weld/Plate.h, Docs/Weld.md): each a thin box on its face, and its welded
// runs a bead along its edges; bare steel, or in the panel's paint once it has been painted over. Three instanced
// cubes hung under the part (bare steel, painted, beads), filled again whenever its finish changes.
struct FPlates
{
	TWeakObjectPtr<UStaticMeshComponent> Part;
	TWeakObjectPtr<UInstancedStaticMeshComponent> Bare, Painted, Bead;
	TWeakObjectPtr<UMaterialInstanceDynamic> PaintLook;
};
TArray<FPlates>& PlateSets()
{
	static TArray<FPlates> P;
	return P;
}
UInstancedStaticMeshComponent* PlateIsm(UStaticMeshComponent* C, const TCHAR* Name, const FLinearColor& Colour, UMaterialInstanceDynamic** OutLook = nullptr)
{
	UInstancedStaticMeshComponent* M = NewObject<UInstancedStaticMeshComponent>(C->GetOwner(), MakeUniqueObjectName(C->GetOwner(), UInstancedStaticMeshComponent::StaticClass(), FName(Name)));
	M->SetupAttachment(C);
	M->SetRelativeTransform(FTransform::Identity);
	M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M->SetCastShadow(true);
	if (UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"))) M->SetStaticMesh(Cube);
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		UMaterialInstanceDynamic* Look = UMaterialInstanceDynamic::Create(Base, M);
		Look->SetVectorParameterValue(TEXT("Color"), Colour);
		M->SetMaterial(0, Look);
		if (OutLook) *OutLook = Look;
	}
	M->RegisterComponent();
	return M;
}
void DropPlates(const UStaticMeshComponent* C)
{
	TArray<FPlates>& L = PlateSets();
	for (int32 I = L.Num() - 1; I >= 0; --I)
		if (L[I].Part.Get() == C)
		{
			for (UInstancedStaticMeshComponent* M : {L[I].Bare.Get(), L[I].Painted.Get(), L[I].Bead.Get()})
				if (M) M->DestroyComponent();
			L.RemoveAt(I);
		}
}
// One box in the part's mesh frame (cm): its middle, its X along X, its Z along Z, its size (cm).
FTransform Box(const FVector& Mid, const FVector& X, const FVector& Z, const FVector& SizeCm)
{
	return FTransform(FRotationMatrix::MakeFromXZ(X, Z).ToQuat(), Mid, SizeCm / 100.0);
}
void DrawPlates(UStaticMeshComponent* C, FName Kind, const FDIPartFinish& F)
{
	if (F.Plates.Num() == 0)
	{
		DropPlates(C);
		return;
	}
	FPlates* Set = nullptr;
	for (FPlates& P : PlateSets())
		if (P.Part.Get() == C) Set = &P;
	if (!Set || !Set->Bare.IsValid() || !Set->Painted.IsValid() || !Set->Bead.IsValid())
	{
		DropPlates(C);
		FPlates New;
		New.Part = C;
		New.Bare = PlateIsm(C, TEXT("WeldPlates"), FLinearColor(0.33f, 0.34f, 0.35f));
		UMaterialInstanceDynamic* Look = nullptr;
		New.Painted = PlateIsm(C, TEXT("WeldPlatesPainted"), FLinearColor(0.5f, 0.5f, 0.5f), &Look);
		New.PaintLook = Look;
		New.Bead = PlateIsm(C, TEXT("WeldBeads"), FLinearColor(0.09f, 0.085f, 0.08f));
		PlateSets().Add(New);
		Set = &PlateSets().Last();
	}
	UInstancedStaticMeshComponent* Bare = Set->Bare.Get();
	UInstancedStaticMeshComponent* Painted = Set->Painted.Get();
	UInstancedStaticMeshComponent* Bead = Set->Bead.Get();
	Bare->ClearInstances();
	Painted->ClearInstances();
	Bead->ClearInstances();
	// (Painted over: the panel's own colour, primer grey under it.)
	const DeadIronWorkshop::PartFinish Sim = F.ToSim();
	DeadIronWorkshop::Factory Own;
	const DeadIronWorkshop::Look L = DeadIronWorkshop::LookOf(Sim, Own);
	if (UMaterialInstanceDynamic* Look = Set->PaintLook.Get()) Look->SetVectorParameterValue(TEXT("Color"), FLinearColor(float(L.Colour.R), float(L.Colour.G), float(L.Colour.B)));
	const double ThickCm = UDIWeldSubsystem::Tune().ThickMm / 10.0;
	for (const FDIPartPlate& FP : F.Plates)
	{
		const DeadIronWeld::PartPlate P = FP.ToSim();
		const bool bPainted = DeadIronWeld::PaintedOver(P, Sim);
		const FVector N = DIPartShapes::DirToMesh(Kind, P.N), U = DIPartShapes::DirToMesh(Kind, P.U);
		(bPainted ? Painted : Bare)->AddInstance(Box(DIPartShapes::ToMesh(Kind, P.C), U, N, FVector(P.HalfU * 200.0, P.HalfV * 200.0, ThickCm)));
		// Its welded runs: a bead along each, on the plate's edge.
		for (int32 Seg = 0; Seg < 4 * DeadIronWeld::EdgeSegs; ++Seg)
		{
			if (!((P.Welded >> Seg) & 1u)) continue;
			const int32 Edge = Seg / DeadIronWeld::EdgeSegs;
			const FVector A = DIPartShapes::ToMesh(Kind, DeadIronWeld::Corner(P, Edge)), B = DIPartShapes::ToMesh(Kind, DeadIronWeld::Corner(P, (Edge + 1) % 4));
			const FVector Along = (B - A).GetSafeNormal();
			const double Run = FVector::Dist(A, B) / DeadIronWeld::EdgeSegs;
			const FVector Mid = DIPartShapes::ToMesh(Kind, DeadIronWeld::SegmentMid(P, Seg)) - N * (ThickCm * 0.3);
			(bPainted ? Painted : Bead)->AddInstance(Box(Mid, Along, N, FVector(Run * 1.04, 0.9, ThickCm + 0.5)));
		}
	}
	const bool bShow = C->GetVisibleFlag();
	for (UInstancedStaticMeshComponent* M : {Bare, Painted, Bead})
		if (M->GetVisibleFlag() != bShow) M->SetVisibility(bShow);
}
} // namespace DIConditionLookDetail

namespace DIConditionLook
{
using namespace DIConditionLookDetail;

UProceduralMeshComponent* TwinOf(const UStaticMeshComponent* C)
{
	FTwin* T = Find(C);
	return T ? T->Mesh.Get() : nullptr;
}

void Apply(UStaticMeshComponent* C, FName Kind, FName Part, const FDIPartFinish& F)
{
	if (!C) return;
	const std::string Id = DIPartIds::Std(Part);
	DeadIronSim::V3 Pivot;
	if (const DeadIronWorkshop::Place* P = DIPartShapes::PlaceOf(Kind, Part)) Pivot = P->Pivot;
	// The look's rust (its rust as drawn: Sim/Workshop LookOf) and rust-through as the field's cuts.
	const DeadIronWorkshop::PartFinish Sim = F.ToSim();
	DeadIronWorkshop::Factory Own;
	const DeadIronWorkshop::Look L = DeadIronWorkshop::LookOf(Sim, Own);
	const DeadIronCondition::Cuts Cut = DeadIronCondition::CutsOf(L.Rust, F.Holes);
	// Its worst four dents' chips (centre and radius in the mesh frame, cm).
	TArray<FDIPartDent> Chips = F.Dents;
	Chips.Sort([](const FDIPartDent& A, const FDIPartDent& B) { return A.Chip * A.R > B.Chip * B.R; });
	FLinearColor ChipA(0, 0, 0, 0), ChipRustA(0, 0, 0, 0);
	FLinearColor Dent[4] = {FLinearColor(0, 0, 0, 0), FLinearColor(0, 0, 0, 0), FLinearColor(0, 0, 0, 0), FLinearColor(0, 0, 0, 0)};
	FLinearColor CrA[4], CrK[4], CrB[4];
	for (int32 I = 0; I < 4; ++I) CrA[I] = CrK[I] = CrB[I] = FLinearColor(0, 0, 0, 0);
	for (int32 I = 0; I < FMath::Min(4, Chips.Num()); ++I)
	{
		const FDIPartDent& D = Chips[I];
		const FVector At = DIPartShapes::ToMesh(Kind, DeadIronSim::V3(D.At.X, D.At.Y, D.At.Z));
		Dent[I] = FLinearColor(float(At.X), float(At.Y), float(At.Z), D.R * 100.f);
		// Its crease, where the paint cracked open along the fold (still open once it is tapped out).
		const DeadIronCondition::PartDent Ds = D.ToSim();
		const DeadIronCondition::Crease Cr = DeadIronCondition::CreaseOf(Ds.At, Ds.Into, Ds.R, 1.0, Ds.Seed);
		const FVector Ca = DIPartShapes::ToMesh(Kind, Cr.A), Ck = DIPartShapes::ToMesh(Kind, Cr.K), Cb = DIPartShapes::ToMesh(Kind, Cr.B);
		CrA[I] = FLinearColor(float(Ca.X), float(Ca.Y), float(Ca.Z), float(Cr.Wide * 100.0));
		CrK[I] = FLinearColor(float(Ck.X), float(Ck.Y), float(Ck.Z), 0.f);
		CrB[I] = FLinearColor(float(Cb.X), float(Cb.Y), float(Cb.Z), 0.f);
		ChipA.Component(I) = D.Chip;
		ChipRustA.Component(I) = float(DeadIronCondition::ChipRust(D.ToSim()));
	}
	const float Map = float(DIConditionShapes::AxisSwap(Kind));
	const TArray<FName> Slots = C->GetMaterialSlotNames();
	// (Build 26: no rust holes seen on the rebuilt trucks. Said once a part, so the log shows what the paint is given.)
	if (F.Holes > 0.f && DIPartShapes::IsRebuilt(C->GetStaticMesh()))
	{
		static TSet<FString> Said;
		const FString Key = Kind.ToString() / Part.ToString();
		if (!Said.Contains(Key))
		{
			Said.Add(Key);
			FString Tags;
			for (const FName& Slot : Slots)
			{
				const UMaterialInterface* Mi = C->GetMaterial(C->GetMaterialIndex(Slot));
				Tags += FString::Printf(TEXT(" %s=%s"), *Slot.ToString(), Mi ? *Mi->GetName() : TEXT("none"));
			}
			UE_LOG(LogTemp, Log, TEXT("[DeadIron] condition: rebuilt %s rusted through %.2f (hole cut %.3f, open cut %.3f):%s"),
				*Key, F.Holes, Cut.Hole, DeadIronCondition::OpenCut(Cut.Hole, F.Filled), *Tags);
		}
	}
	for (const FName& Slot : Slots)
	{
		if (!DIPartShapes::IsPaintTag(Slot)) continue;
		UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(C->GetMaterial(C->GetMaterialIndex(Slot)));
		if (!M) continue;
		M->SetVectorParameterValue(TEXT("Pivot"), FLinearColor(float(Pivot.x), float(Pivot.y), float(Pivot.z), 0.f));
		M->SetScalarParameterValue(TEXT("GltfMap"), Map);
		M->SetScalarParameterValue(TEXT("BloomCut"), float(Cut.Bloom));
		M->SetScalarParameterValue(TEXT("ThickCut"), float(Cut.Thick));
		M->SetScalarParameterValue(TEXT("HoleCut"), float(Cut.Hole));
		// (Body filler: its holes closing as it's filled, smooth once sanded.)
		M->SetScalarParameterValue(TEXT("OpenCut"), float(DeadIronCondition::OpenCut(Cut.Hole, F.Filled)));
		M->SetScalarParameterValue(TEXT("Sanded"), F.Sanded);
		// (The slot's tag as the data spells it, lower case: a packaged game keeps one spelling for each FName, the
		// first one made, and 0.15.2 named every "paint" slot "Paint", so Holey said no and no wreck showed a hole,
		// the filler's putty with them. Ordered wrecks, 11 Dec 2026. Docs/Condition.md.)
		M->SetScalarParameterValue(TEXT("Holey"), DeadIronCondition::Holey(Id, TCHAR_TO_UTF8(*Slot.ToString().ToLower())) ? 1.f : 0.f);
		for (int32 I = 0; I < 4; ++I)
		{
			M->SetVectorParameterValue(*FString::Printf(TEXT("Dent%d"), I), Dent[I]);
			M->SetVectorParameterValue(*FString::Printf(TEXT("CreaseA%d"), I), CrA[I]);
			M->SetVectorParameterValue(*FString::Printf(TEXT("CreaseK%d"), I), CrK[I]);
			M->SetVectorParameterValue(*FString::Printf(TEXT("CreaseB%d"), I), CrB[I]);
		}
		M->SetVectorParameterValue(TEXT("ChipA"), ChipA);
		M->SetVectorParameterValue(TEXT("ChipRustA"), ChipRustA);
	}
	// Steel plates welded over its holes.
	DrawPlates(C, Kind, F);
	// Its dents: pressed into a twin, made again only when they change shape.
	FTwin* T = Find(C);
	const TArray<FDIPartDent> In = Standing(F.Dents);
	const int32 Bend = BendStep(F.Bend);
	if (In.Num() == 0 && Bend == 0)
	{
		if (T) Drop(C);
		return;
	}
	if (T && T->Bend == Bend && SameShape(T->Dents, In))
	{
		// (The same dents: the materials, in case the look made new ones.)
		if (UProceduralMeshComponent* M = T->Mesh.Get())
			for (int32 S = 0; S < T->Slots.Num(); ++S)
			{
				const int32 Mi = C->GetMaterialIndex(T->Slots[S]);
				M->SetMaterial(S, C->GetMaterial(Mi == INDEX_NONE ? 0 : Mi));
			}
		return;
	}
	Press(C, Kind, Part, In, Bend);
}

void SyncTwins()
{
	// (The plates welded on a part are shown when it is.)
	TArray<FPlates>& Pl = PlateSets();
	for (int32 I = Pl.Num() - 1; I >= 0; --I)
	{
		const UStaticMeshComponent* C = Pl[I].Part.Get();
		if (!C)
		{
			for (UInstancedStaticMeshComponent* M : {Pl[I].Bare.Get(), Pl[I].Painted.Get(), Pl[I].Bead.Get()})
				if (M) M->DestroyComponent();
			Pl.RemoveAt(I);
			continue;
		}
		for (UInstancedStaticMeshComponent* M : {Pl[I].Bare.Get(), Pl[I].Painted.Get(), Pl[I].Bead.Get()})
			if (M && M->GetVisibleFlag() != C->GetVisibleFlag()) M->SetVisibility(C->GetVisibleFlag());
	}
	TArray<FTwin>& L = Twins();
	for (int32 I = L.Num() - 1; I >= 0; --I)
	{
		UStaticMeshComponent* C = L[I].Part.Get();
		UProceduralMeshComponent* M = L[I].Mesh.Get();
		if (!C || !M)
		{
			if (M) M->DestroyComponent();
			L.RemoveAt(I);
			continue;
		}
		// (Shown when the part is: ShowPart sets the visibility of both.)
		// (Its own flag, not IsVisible(): that is false for every dented part, hidden in game for its twin,
		// and the twin followed it out of sight: 0.3/0.4's dented panels vanished.)
		if (M->GetVisibleFlag() != C->GetVisibleFlag()) M->SetVisibility(C->GetVisibleFlag());
		for (int32 S = 0; S < L[I].Slots.Num(); ++S)
		{
			const int32 Mi = C->GetMaterialIndex(L[I].Slots[S]);
			UMaterialInterface* Want = C->GetMaterial(Mi == INDEX_NONE ? 0 : Mi);
			if (M->GetMaterial(S) != Want) M->SetMaterial(S, Want);
		}
		// (The spray job's mist over the part it is coating.)
		if (M->GetOverlayMaterial() != C->GetOverlayMaterial()) M->SetOverlayMaterial(C->GetOverlayMaterial());
		const TArray<float>& Want = C->GetCustomPrimitiveData().Data;
		if (M->GetCustomPrimitiveData().Data != Want)
			for (int32 K = 0; K < Want.Num(); ++K) M->SetCustomPrimitiveDataFloat(K, Want[K]);
	}
}
}
