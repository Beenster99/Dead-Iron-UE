#include "Condition/DIConditionLook.h"
#include "Vehicle/DIPartIds.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

#include "Async/Async.h"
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
#include "Rendering/StaticMeshVertexBuffer.h"
#include "StaticMeshResources.h"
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
	uint64 Wanted = 0;           // the press being built off the game thread (0: none): only its result is drawn
};
uint64 NextPress = 1;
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

// The part's own UV 3 (the unwrap its fine work mask and wear bake are laid on: Workshop/DIWorkPaint, ue_import_vehicles.py),
// read off its mesh's CPU copy, for the twin's corners. The twin is built from the part's .glb, which has no UV 3 (Unreal
// made it on import, or the bake brought it), so without this every dented panel sampled one texel of its mask: blasting,
// primer and paint never showed on a dented bonnet (0.17.0, the person, 15 Dec 2026), and its wear bake was lost too.
struct FUv3Of
{
	TMultiMap<FIntVector, int32> Cells;
	TArray<FVector3f> P, N;
	TArray<FVector2f> U0, U3;
	static constexpr float Cell = 0.5f;   // cm
	static FIntVector CellOf(const FVector3f& At) { return FIntVector(FMath::FloorToInt(At.X / Cell), FMath::FloorToInt(At.Y / Cell), FMath::FloorToInt(At.Z / Cell)); }
	bool Read(const UStaticMesh* M)
	{
		const FStaticMeshRenderData* RD = M ? M->GetRenderData() : nullptr;
		if (!RD || RD->LODResources.Num() == 0) return false;
		const FStaticMeshLODResources& L = RD->LODResources[0];
		const FPositionVertexBuffer& PB = L.VertexBuffers.PositionVertexBuffer;
		const FStaticMeshVertexBuffer& SB = L.VertexBuffers.StaticMeshVertexBuffer;
		const uint32 Num = PB.GetNumVertices();
		if (Num == 0 || !PB.GetVertexData() || !SB.GetTangentData() || !SB.GetTexCoordData() || SB.GetNumTexCoords() <= 3 || SB.GetNumVertices() != Num) return false;
		P.SetNumUninitialized(Num), N.SetNumUninitialized(Num), U0.SetNumUninitialized(Num), U3.SetNumUninitialized(Num);
		for (uint32 K = 0; K < Num; ++K)
		{
			P[K] = PB.VertexPosition(K);
			const FVector4f Z = SB.VertexTangentZ(K);
			N[K] = FVector3f(Z.X, Z.Y, Z.Z);
			U0[K] = SB.GetVertexUV(K, 0);
			U3[K] = SB.GetVertexUV(K, 3);
			Cells.Add(CellOf(P[K]), int32(K));
		}
		return true;
	}
	// The mesh's corner at At (cm, the mesh's frame) facing Nrm, nearest in UV 0 where a seam doubles it.
	FVector2f Find(const FVector& At, const FVector& Nrm, const FVector2f& Uv0) const
	{
		const FVector3f A(At);
		const FVector3f Nf(Nrm);
		const FIntVector C = CellOf(A);
		int32 Best = INDEX_NONE;
		float BestScore = TNumericLimits<float>::Max();
		TArray<int32> Here;
		for (int32 X = -1; X <= 1; ++X)
			for (int32 Y = -1; Y <= 1; ++Y)
				for (int32 Z = -1; Z <= 1; ++Z)
				{
					Here.Reset();
					Cells.MultiFind(C + FIntVector(X, Y, Z), Here);
					for (const int32 K : Here)
					{
						const float Score = FVector3f::DistSquared(P[K], A) * 100.f + (1.f - FVector3f::DotProduct(N[K], Nf)) + FVector2f::Distance(U0[K], Uv0) * 0.1f;
						if (Score < BestScore) BestScore = Score, Best = K;
					}
				}
		return Best == INDEX_NONE ? FVector2f::ZeroVector : U3[Best];
	}
};

// Each part mesh's UV 3 look-up, made once a mesh (on the game thread: it reads the mesh's CPU copy) and only read
// after, by the presses off the game thread.
TSharedPtr<const FUv3Of> Uv3For(const UStaticMesh* Mesh)
{
	static TMap<TWeakObjectPtr<const UStaticMesh>, TSharedPtr<const FUv3Of>> Made;
	if (!Mesh) return nullptr;
	if (const TSharedPtr<const FUv3Of>* Found = Made.Find(Mesh)) return *Found;
	TRACE_CPUPROFILER_EVENT_SCOPE(DIConditionLook_ReadUv3);
	TSharedPtr<FUv3Of> U = MakeShared<FUv3Of>();
	TSharedPtr<const FUv3Of> Out = U->Read(Mesh) ? TSharedPtr<const FUv3Of>(U) : nullptr;
	Made.Add(Mesh, Out);
	return Out;
}

// One section of a pressed twin, ready for CreateMeshSection.
struct FPressedSection
{
	TArray<FVector> Pos;
	TArray<int32> Tri;
	TArray<FVector> Nrm;
	TArray<FVector2D> Uv0, Uv1, Uv2, Uv3;
	TArray<FLinearColor> Col;
	FName Slot;
};

// The press itself, on any thread: the dents laid into the part's shape, every surface a section (the work that held
// the game thread 50-750 ms a spawn: Docs/Performance.md, sweep 3). Touches nothing of the game's.
void PressSections(const FDIConditionShape& S, int32 Map, std::vector<DeadIronCondition::Dent> Drawn, int32 Bend, uint32 Seed,
	const FUv3Of* Uv3Of, TArray<FPressedSection>& Out)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(DIConditionLook_PressSections);
	auto ToMesh = [Map](const DeadIronSim::V3& G) { return DIPartShapes::SwapBy(Map, G) * 100.0; };
	auto DirToMesh = [Map](const DeadIronSim::V3& G) { return DIPartShapes::SwapBy(Map, G).GetSafeNormal(); };
	// (A bend: a wide push in at one end of it, Sim/Repair.)
	for (const DeadIronCondition::Dent& D : DeadIronRepair::BendDents(S.Geom, Bend / 50.0, int32(Seed & 0xffff))) Drawn.push_back(D);
	// (The dents in the mesh's frame: metres along its axes.)
	for (DeadIronCondition::Dent& D : Drawn)
	{
		const FVector At = ToMesh(D.At) / 100.0;
		const FVector In = DirToMesh(D.Into);
		D.At = DeadIronSim::V3(At.X, At.Y, At.Z);
		D.Into = DeadIronSim::V3(In.X, In.Y, In.Z);
		if (D.Wide <= 0) continue;
		// (A crease's run: its ends too.)
		const FVector A = ToMesh(D.CrA) / 100.0, B = ToMesh(D.CrB) / 100.0;
		D.CrA = DeadIronSim::V3(A.X, A.Y, A.Z);
		D.CrB = DeadIronSim::V3(B.X, B.Y, B.Z);
	}
	// Each corner: position (3), normal (3), UV0 (2), rust box (4), colour (3), the part's UV 3 (2).
	constexpr int32 Stride = 17;
	for (const DeadIronWorkshop::GlbPrimitive& P : S.Prims)
	{
		DeadIronCondition::Mesh Mesh;
		Mesh.Stride = Stride, Mesh.Pos = 0, Mesh.Nrm = 3;
		Mesh.V.reserve(P.Idx.size() * Stride);
		for (uint32_t I : P.Idx)
		{
			const FVector V = ToMesh(P.Pos[I]);
			const FVector N = I < P.Nrm.size() ? DirToMesh(P.Nrm[I]) : FVector::UpVector;
			const float* Uv = P.Uv.size() >= (I + 1) * 2 ? &P.Uv[I * 2] : nullptr;
			const float* B = P.Box.size() >= (I + 1) * 4 ? &P.Box[I * 4] : nullptr;
			const float* Co = P.Col.size() >= (I + 1) * 3 ? &P.Col[I * 3] : nullptr;
			const FVector2f U3 = Uv3Of ? Uv3Of->Find(V, N, FVector2f(Uv ? Uv[0] : 0.f, Uv ? Uv[1] : 0.f)) : FVector2f::ZeroVector;
			const float Corner[Stride] = {float(V.X), float(V.Y), float(V.Z), float(N.X), float(N.Y), float(N.Z), Uv ? Uv[0] : 0.f, Uv ? Uv[1] : 0.f,
				B ? B[0] : 0.f, B ? B[1] : 0.f, B ? B[2] : 0.f, B ? B[3] : 0.f, Co ? Co[0] : 1.f, Co ? Co[1] : 1.f, Co ? Co[2] : 1.f, U3.X, U3.Y};
			Mesh.V.insert(Mesh.V.end(), Corner, Corner + Stride);
		}
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(DIConditionLook_PressMesh);
			DeadIronCondition::Press(Mesh, Drawn, 100.0, 120000);
		}
		const int32 N = int32(Mesh.Corners());
		FPressedSection& O = Out.AddDefaulted_GetRef();
		O.Slot = FName(UTF8_TO_TCHAR(P.Material.c_str()));
		O.Pos.SetNumUninitialized(N), O.Tri.SetNumUninitialized(N), O.Nrm.SetNumUninitialized(N);
		O.Uv0.SetNumUninitialized(N), O.Uv1.SetNumUninitialized(N), O.Uv2.SetNumUninitialized(N), O.Col.SetNumUninitialized(N);
		if (Uv3Of) O.Uv3.SetNumUninitialized(N);
		for (int32 I = 0; I < N; ++I)
		{
			const float* V = &Mesh.V[size_t(I) * Stride];
			O.Pos[I] = FVector(V[0], V[1], V[2]);
			O.Nrm[I] = FVector(V[3], V[4], V[5]);
			O.Uv0[I] = FVector2D(V[6], V[7]);
			O.Uv1[I] = FVector2D(V[8], V[9]);
			O.Uv2[I] = FVector2D(V[10], V[11]);
			O.Col[I] = FLinearColor(V[12], V[13], V[14], 1.f);
			if (Uv3Of) O.Uv3[I] = FVector2D(V[15], V[16]);
			O.Tri[I] = I;
		}
		// (The importer turns a glTF triangle's winding with its axes: keep the faces out.)
		for (int32 I = 0; I + 2 < N; I += 3)
		{
			const FVector F = FVector::CrossProduct(O.Pos[I + 2] - O.Pos[I], O.Pos[I + 1] - O.Pos[I]);
			if (FVector::DotProduct(F, O.Nrm[I] + O.Nrm[I + 1] + O.Nrm[I + 2]) < 0) Swap(O.Tri[I + 1], O.Tri[I + 2]);
		}
	}
}

// Back on the game thread: the pressed twin drawn in place of the part, if it is still the press wanted.
void Pressed(TWeakObjectPtr<UStaticMeshComponent> WeakPart, uint64 Id, TArray<FPressedSection>& Secs)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(DIConditionLook_Pressed);
	UStaticMeshComponent* C = WeakPart.Get();
	FTwin* T = C ? Find(C) : nullptr;
	if (!T || T->Wanted != Id) return;   // (dropped, or pressed again since)
	T->Wanted = 0;
	UProceduralMeshComponent* M = T->Mesh.Get();
	if (!M) return;
	M->ClearAllMeshSections();
	T->Slots.Reset();
	const TArray<FProcMeshTangent> Tan;
	for (int32 Section = 0; Section < Secs.Num(); ++Section)
	{
		FPressedSection& O = Secs[Section];
		M->CreateMeshSection_LinearColor(Section, O.Pos, O.Tri, O.Nrm, O.Uv0, O.Uv1, O.Uv2, O.Uv3, O.Col, Tan, false);
		T->Slots.Add(O.Slot);
		const int32 Mi = C->GetMaterialIndex(O.Slot);
		M->SetMaterial(Section, C->GetMaterial(Mi == INDEX_NONE ? 0 : Mi));
	}
	// (The part's own flag: IsVisible() turns false in a game world once the part is hidden in game below.)
	M->SetVisibility(C->GetVisibleFlag());
	C->SetHiddenInGame(true);
}

// The part drawn dented: its twin pressed off the game thread (the part itself, or its last twin, stays drawn
// meanwhile), then drawn in its place.
void Press(UStaticMeshComponent* C, FName Kind, FName Part, const TArray<FDIPartDent>& Dents, int32 Bend)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(DIConditionLook_Press);
	UStaticMesh* PartMesh = C->GetStaticMesh();
	// The shape (the rebuilt look's when it is drawn): read already, or read with the press.
	bool bKnown = false;
	TSharedPtr<FDIConditionShape> Shape = DIConditionShapes::Cached(Kind, Part, PartMesh, bKnown);
	if (bKnown && !Shape) return;   // (no .glb)
	const FString GlbPath = DIPartShapes::GlbPath(Kind, Part, PartMesh);
	const std::string Id = DIPartIds::Std(Part);
	DeadIronSim::V3 Pivot;
	if (const DeadIronWorkshop::Place* P = DIPartShapes::PlaceOf(Kind, Part)) Pivot = P->Pivot;
	// (The workshop's axis check against the imported mesh, once a kind.)
	DIPartShapes::EnsureMap(Kind, Part, PartMesh);
	const int32 Map = DIPartShapes::MapOf(Kind);
	std::vector<DeadIronCondition::PartDent> Sim;
	for (const FDIPartDent& D : Dents) Sim.push_back(D.ToSim());
	std::vector<DeadIronCondition::Dent> Drawn = DeadIronCondition::DrawnDents(Sim);
	const uint32 Seed = FCrc::StrCrc32(*Part.ToString());
	TSharedPtr<const FUv3Of> Uv3 = Uv3For(PartMesh);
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
	if (!T->Mesh.IsValid()) return;
	T->Dents = Dents;
	T->Bend = Bend;
	const uint64 PressId = NextPress++;
	T->Wanted = PressId;
	TWeakObjectPtr<UStaticMeshComponent> WeakPart(C);
	Async(EAsyncExecution::ThreadPool, [Shape, GlbPath, Id, Pivot, Kind, Part, WeakMesh = TWeakObjectPtr<UStaticMesh>(PartMesh), Map,
		Drawn = MoveTemp(Drawn), Bend, Seed, Uv3, WeakPart, PressId]() mutable
	{
		TSharedPtr<FDIConditionShape> S = Shape ? Shape : DIConditionShapes::Build(GlbPath, Id, Pivot);
		TSharedPtr<TArray<FPressedSection>> Secs = MakeShared<TArray<FPressedSection>>();
		if (S->bValid) PressSections(*S, Map, MoveTemp(Drawn), Bend, Seed, Uv3.Get(), *Secs);
		AsyncTask(ENamedThreads::GameThread, [S, bRead = !Shape, Kind, Part, WeakMesh, WeakPart, PressId, Secs]()
		{
			if (bRead) DIConditionShapes::Store(Kind, Part, WeakMesh.Get(), S);
			if (S->bValid) Pressed(WeakPart, PressId, *Secs);
			else if (UStaticMeshComponent* Pc = WeakPart.Get())
				if (const FTwin* Tw = Find(Pc); Tw && Tw->Wanted == PressId) Drop(Pc);
		});
	});
}

// Steel plates welded over its holes (Sim/Weld/Plate.h, Docs/Weld.md). Each plate is laid over the panel's own shape
// (Sim/Weld/Drape.h: flush on its curves, 0.16.0's flat boxes stood off them) and each welded run is a real bead with
// ripples along it. Both are one procedural mesh hung under the part, two sections a plate (the plate, its beads),
// built again only for a plate that changed.
//
// The beads glow (the person, 14 Dec 2026: "continue to glow red with heat and then cool through to a natural
// colour"): each bead corner carries, in UV1.x, when its run was laid on this machine (seconds from when that plate's
// beads were last built: small numbers, which UVs keep exactly), each plate's beads have their own look with Now on
// the same clock, and M_DIWeldBead (Tools/weld/ue_build_weld.py) turns Now minus that into heat: white-orange, dull red by GlowSeconds, natural steel
// with its straw-to-blue tint by CoolSeconds. A run seen for the first time with its part (loaded, joined late) is cold.
// Painted over, a plate and its beads take the panel's coat: vertex colour rgb the coat, a 1.
struct FPlateRec
{
	DeadIronWeld::PartPlate Where;   // (Welded and Sig cleared: where it lies)
	uint32 Welded = 0;
	bool bPainted = false;
	FLinearColor Coat = FLinearColor::Black;
	double Laid[4 * DeadIronWeld::EdgeSegs];
	double Epoch = 0.0;   // world time its beads were last built: their UV1 times are from it
	TWeakObjectPtr<UMaterialInstanceDynamic> BeadLook;
};
struct FPlates
{
	TWeakObjectPtr<UStaticMeshComponent> Part;
	TWeakObjectPtr<UProceduralMeshComponent> Mesh;
	TWeakObjectPtr<UMaterialInstanceDynamic> PlateLook;
	TArray<FPlateRec> Recs;
	double HotUntil = -1.0;   // world time: past it every bead is cold (Now no longer wants setting)
};
TArray<FPlates>& PlateSets()
{
	static TArray<FPlates> P;
	return P;
}
void DropPlates(const UStaticMeshComponent* C)
{
	TArray<FPlates>& L = PlateSets();
	for (int32 I = L.Num() - 1; I >= 0; --I)
		if (L[I].Part.Get() == C)
		{
			if (UProceduralMeshComponent* M = L[I].Mesh.Get()) M->DestroyComponent();
			L.RemoveAt(I);
		}
}
// The plate's or the bead's look: the authored material, or a plain one while it isn't built yet.
UMaterialInstanceDynamic* WeldLook(UObject* Outer, const TCHAR* Path, const FLinearColor& Fallback)
{
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Base)
	{
		static bool bSaid = false;
		if (!bSaid)
		{
			UE_LOG(LogTemp, Warning, TEXT("[DeadIron] weld: %s not built (Tools/weld/ue_build_weld.py): plain plates and beads"), Path);
		}
		bSaid = true;
		Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	if (!Base) return nullptr;
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, Outer);
	M->SetVectorParameterValue(TEXT("Color"), Fallback);
	const DeadIronWeld::WeldTuning& T = UDIWeldSubsystem::Tune();
	M->SetScalarParameterValue(TEXT("GlowSeconds"), float(T.GlowSeconds));
	M->SetScalarParameterValue(TEXT("CoolSeconds"), float(T.CoolSeconds));
	M->SetScalarParameterValue(TEXT("RipplePitch"), float(T.RipplePitchMm / 1000.0));
	return M;
}
void Section(UProceduralMeshComponent* M, int32 Index, FName Kind, const DeadIronWeld::WeldMesh& W, const FLinearColor& Col, const double* Laid, double Epoch = 0.0)
{
	if (W.Pos.empty())
	{
		M->ClearMeshSection(Index);
		return;
	}
	TArray<FVector> Pos, Nrm;
	TArray<int32> Tri;
	TArray<FVector2D> Uv0, Uv1;
	TArray<FLinearColor> Colour;
	const int32 N = int32(W.Pos.size());
	Pos.Reserve(N);
	Nrm.Reserve(N);
	Uv0.Reserve(N);
	Uv1.Reserve(N);
	Colour.Init(Col, N);
	for (int32 I = 0; I < N; ++I)
	{
		Pos.Add(DIPartShapes::ToMesh(Kind, W.Pos[size_t(I)]));
		Nrm.Add(DIPartShapes::DirToMesh(Kind, W.Nrm[size_t(I)]));
		Uv0.Add(FVector2D(W.Uv[size_t(I) * 2], W.Uv[size_t(I) * 2 + 1]));
		const int R = W.Run[size_t(I)];
		// (Long cold: as good as never, and still a number a half-float UV holds.)
		Uv1.Add(FVector2D(Laid && R >= 0 ? FMath::Max(Laid[R] - Epoch, -30000.0) : -30000.0, 0.0));
	}
	Tri.Reserve(int32(W.Idx.size()));
	for (size_t I = 0; I + 2 < W.Idx.size(); I += 3)
	{
		int32 A = int32(W.Idx[I]), B = int32(W.Idx[I + 1]), E = int32(W.Idx[I + 2]);
		const FVector F = FVector::CrossProduct(Pos[E] - Pos[A], Pos[B] - Pos[A]);
		if (FVector::DotProduct(F, Nrm[A] + Nrm[B] + Nrm[E]) < 0) Swap(B, E);
		Tri.Append({A, B, E});
	}
	M->CreateMeshSection_LinearColor(Index, Pos, Tri, Nrm, Uv0, Uv1, TArray<FVector2D>(), TArray<FVector2D>(), Colour, TArray<FProcMeshTangent>(), false);
}
void DrawPlates(UStaticMeshComponent* C, FName Kind, FName Part, const FDIPartFinish& F)
{
	if (F.Plates.Num() == 0)
	{
		DropPlates(C);
		return;
	}
	UWorld* World = C->GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	FPlates* Set = nullptr;
	bool bNew = false;
	for (FPlates& P : PlateSets())
		if (P.Part.Get() == C) Set = &P;
	if (!Set || !Set->Mesh.IsValid())
	{
		DropPlates(C);
		FPlates New;
		New.Part = C;
		UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(C->GetOwner(), MakeUniqueObjectName(C->GetOwner(), UProceduralMeshComponent::StaticClass(), FName(TEXT("WeldPlates"))));
		M->SetupAttachment(C);
		M->SetRelativeTransform(FTransform::Identity);
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->SetCastShadow(true);
		M->bUseAsyncCooking = true;
		M->RegisterComponent();
		New.Mesh = M;
		New.PlateLook = WeldLook(M, TEXT("/Game/Weld/M_DIWeldPlate.M_DIWeldPlate"), FLinearColor(0.33f, 0.34f, 0.35f));
		PlateSets().Add(New);
		Set = &PlateSets().Last();
		bNew = true;
	}
	UProceduralMeshComponent* M = Set->Mesh.Get();
	// (Painted over: the panel's own coat, primer grey under it.)
	const DeadIronWorkshop::PartFinish Sim = F.ToSim();
	DeadIronWorkshop::Factory Own;
	const DeadIronWorkshop::Look L = DeadIronWorkshop::LookOf(Sim, Own);
	const FLinearColor Coat(float(L.Colour.R), float(L.Colour.G), float(L.Colour.B), 1.f);
	const double ThickM = UDIWeldSubsystem::ThickM();
	const DeadIronWeld::WeldTuning& Tn = UDIWeldSubsystem::Tune();
	TArray<FPlateRec> Was = MoveTemp(Set->Recs);
	Set->Recs.Reset();
	for (int32 I = 0; I < F.Plates.Num(); ++I)
	{
		const DeadIronWeld::PartPlate P = F.Plates[I].ToSim();
		FPlateRec R;
		R.Where = P;
		R.Where.Welded = 0;
		R.Where.Sig = 0;
		R.Welded = P.Welded;
		R.bPainted = DeadIronWeld::PaintedOver(P, Sim);
		R.Coat = R.bPainted ? Coat : FLinearColor(0.f, 0.f, 0.f, 0.f);
		// Its runs' times: kept from before; a run new since then was laid just now (unless this part has just come
		// into view: then every run is old and cold).
		const FPlateRec* Old = Was.IsValidIndex(I) && Was[I].Where == R.Where ? &Was[I] : nullptr;
		if (Old)
		{
			R.Epoch = Old->Epoch;
			R.BeadLook = Old->BeadLook;
		}
		for (int32 Seg = 0; Seg < 4 * DeadIronWeld::EdgeSegs; ++Seg)
		{
			const bool bOn = (P.Welded >> Seg) & 1u;
			R.Laid[Seg] = Old ? Old->Laid[Seg] : -1e6;
			if (bOn && !bNew && (!Old || !((Old->Welded >> Seg) & 1u))) R.Laid[Seg] = Now;
			if (bOn && R.Laid[Seg] > -1e5) Set->HotUntil = FMath::Max(Set->HotUntil, R.Laid[Seg] + Tn.CoolSeconds + 1.0);
		}
		const bool bSame = Old && Old->Welded == R.Welded && Old->bPainted == R.bPainted && Old->Coat.Equals(R.Coat);
		if (!bSame)
		{
			const DeadIronWeld::Drape& D = UDIWeldSubsystem::DrapeOf(Kind, Part, P, C->GetStaticMesh());
			DeadIronWeld::WeldMesh W;
			if (!Old || Old->bPainted != R.bPainted || !Old->Coat.Equals(R.Coat))
			{
				DeadIronWeld::PlateOf(D, P, ThickM, W);
				Section(M, I * 2, Kind, W, R.Coat, nullptr);
				if (UMaterialInstanceDynamic* Look = Set->PlateLook.Get()) M->SetMaterial(I * 2, Look);
			}
			DeadIronWeld::BeadOf(D, P, P.Welded, ThickM, Tn, W);
			R.Epoch = Now;
			Section(M, I * 2 + 1, Kind, W, R.Coat, R.Laid, R.Epoch);
			if (!R.BeadLook.IsValid()) R.BeadLook = WeldLook(M, TEXT("/Game/Weld/M_DIWeldBead.M_DIWeldBead"), FLinearColor(0.09f, 0.085f, 0.08f));
			if (UMaterialInstanceDynamic* Look = R.BeadLook.Get()) M->SetMaterial(I * 2 + 1, Look);
		}
		if (UMaterialInstanceDynamic* Look = R.BeadLook.Get()) Look->SetScalarParameterValue(TEXT("Now"), float(Now - R.Epoch));
		Set->Recs.Add(R);
	}
	// (Plates gone: their sections cleared.)
	for (int32 I = F.Plates.Num() * 2; I < M->GetNumSections(); ++I) M->ClearMeshSection(I);
	const bool bShow = C->GetVisibleFlag();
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
	TRACE_CPUPROFILER_EVENT_SCOPE(DIConditionLook_Apply);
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
	DrawPlates(C, Kind, Part, F);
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
	// (The plates welded on a part are shown when it is; their beads' heat follows the clock while any is hot.)
	TArray<FPlates>& Pl = PlateSets();
	for (int32 I = Pl.Num() - 1; I >= 0; --I)
	{
		const UStaticMeshComponent* C = Pl[I].Part.Get();
		UProceduralMeshComponent* M = Pl[I].Mesh.Get();
		if (!C || !M)
		{
			if (M) M->DestroyComponent();
			Pl.RemoveAt(I);
			continue;
		}
		if (M->GetVisibleFlag() != C->GetVisibleFlag()) M->SetVisibility(C->GetVisibleFlag());
		if (const UWorld* W = C->GetWorld(); W && Pl[I].HotUntil >= 0.0)
		{
			const double Now = W->GetTimeSeconds();
			for (const FPlateRec& R : Pl[I].Recs)
				if (UMaterialInstanceDynamic* Look = R.BeadLook.Get()) Look->SetScalarParameterValue(TEXT("Now"), float(Now - R.Epoch));
			if (Now > Pl[I].HotUntil) Pl[I].HotUntil = -1.0;
		}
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
