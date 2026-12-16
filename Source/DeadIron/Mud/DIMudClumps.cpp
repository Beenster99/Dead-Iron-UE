// Mud that gathers as lumps, drawn: in the arches and packed in the treads (DIMudClumps.h).
#include "Mud/DIMudClumps.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Vehicle/DITruck.h"

namespace
{
// Tools/ue_build_mud.py: packed, torn lumps, about 100 cm across (the flight globs, rounded, read as river stones;
// they stand in if the clumps aren't built).
const TCHAR* LumpPaths[3] = {TEXT("/Game/Mud/SM_MudClump0.SM_MudClump0"), TEXT("/Game/Mud/SM_MudClump1.SM_MudClump1"), TEXT("/Game/Mud/SM_MudClump2.SM_MudClump2")};
const TCHAR* GlobPaths[3] = {TEXT("/Game/Mud/SM_MudGlob0.SM_MudGlob0"), TEXT("/Game/Mud/SM_MudGlob1.SM_MudGlob1"), TEXT("/Game/Mud/SM_MudGlob2.SM_MudGlob2")};

DeadIronSim::V3 ToV3(const FVector& V) { return DeadIronSim::V3(V.X, V.Y, V.Z); }
FVector ToVec(const DeadIronSim::V3& V) { return FVector(V.x, V.y, V.z); }

FTransform RootFrame(const ADITruck* Truck)
{
	// (Her root's frame without its scale: a lump's sums are in cm.)
	FTransform T = Truck && Truck->GetRootComponent() ? Truck->GetRootComponent()->GetComponentTransform() : FTransform::Identity;
	T.SetScale3D(FVector::OneVector);
	return T;
}

UInstancedStaticMeshComponent* NewLumps(ADITruck* Truck, UStaticMesh* Mesh, UMaterialInterface* Look, const TCHAR* Name)
{
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Truck, MakeUniqueObjectName(Truck, UInstancedStaticMeshComponent::StaticClass(), Name));
	C->SetStaticMesh(Mesh);
	if (Look)
	{
		C->SetMaterial(0, Look);
	}
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCanEverAffectNavigation(false);
	C->bReceivesDecals = false; // (her streaks' decals reach a few cm in: not onto these)
	C->SetCastShadow(true);
	C->SetMobility(EComponentMobility::Movable);
	// (Not in the ray traced scene nor the distance fields: the flung mud's own traces would strike these lumps and
	// build arch lumps on them, out in the air once the wheel turned on: Si-Beast round 21's disc beside a tyre.)
	C->bVisibleInRayTracing = false;
	C->bAffectDistanceFieldLighting = false;
	return C;
}
} // namespace

void FDIMudClumps::Start()
{
	for (int32 I = 0; I < 3; ++I)
	{
		UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, LumpPaths[I], nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!M) M = LoadObject<UStaticMesh>(nullptr, GlobPaths[I], nullptr, LOAD_NoWarn | LOAD_Quiet);
		Meshes[I].Reset(M);
	}
	LumpLook.Reset(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Mud/M_MudLump.M_MudLump"), nullptr, LOAD_NoWarn | LOAD_Quiet));
}

FDIMudClumps::FTruckLumps& FDIMudClumps::LumpsOf(ADITruck* Truck)
{
	FTruckLumps& L = Trucks.FindOrAdd(uint64(Truck->GetUniqueID()));
	L.Truck = Truck;
	return L;
}

void FDIMudClumps::StrikeArch(ADITruck* Truck, int32 WheelNo, const FVector& At, const FVector& Normal, double SizeCm)
{
	if (!Truck || !Ready()) return;
	// (Never in her cab: a wheel's mud gets in through her cab's open bottom and door gaps, and rounds 35-36 grew
	// lumps on the Gunner's and the Ranger's cab floors and dash ends. Her cab's fixtures are tagged DIMudCab, as her
	// streaks keep out by (FDIMudStuck).)
	{
		TInlineComponentArray<UStaticMeshComponent*> CabMeshes;
		Truck->GetComponents<UStaticMeshComponent>(CabMeshes);
		for (const UStaticMeshComponent* C : CabMeshes)
		{
			if (C && C->IsVisible() && C->ComponentHasTag(FName(TEXT("DIMudCab"))) && C->Bounds.GetBox().ExpandBy(5.0).IsInside(At)) return;
		}
	}
	const FTransform R = RootFrame(Truck);
	const double HeightM = Truck->DesignFrame().InverseTransformPosition(At).Z / 100.0;
	const FVector N = Normal.GetSafeNormal(1e-3, -FVector::UpVector);
	Model.Add(uint64(Truck->GetUniqueID()), WheelNo, ToV3(R.InverseTransformPosition(At)), ToV3(R.InverseTransformVectorNoScale(N)), SizeCm, HeightM);
	// (A strike stands for a spray of clods, not one: they land round it on the same face too, so the arch lines with
	// mud rather than holding a few lumps you can count (the person, 16 Dec 2026: "VERY muddy in the wheel arches";
	// round 32: 50-100 lumps a truck). Only between it and a lump already on the same face close by, where the face is
	// known to be (her parts have no collision to find it): set off from the strike in the face's plane, round 33
	// left lumps hanging in the air past the faces' edges.)
	const FVector AtR = R.InverseTransformPosition(At), NR = R.InverseTransformVectorNoScale(N);
	TArray<FVector, TInlineAllocator<4>> Near;
	for (const DeadIronSim::FMudClump& C : Model.Clumps())
	{
		if (C.Truck != uint64(Truck->GetUniqueID()) || C.Wheel != WheelNo) continue;
		const FVector P = ToVec(C.At);
		const double D = FVector::Dist(P, AtR);
		if (D > 8.0 && D < 35.0 && FVector::DotProduct(ToVec(C.Normal), NR) > 0.85 && FMath::Abs(FVector::DotProduct(P - AtR, NR)) < 4.0)
		{
			Near.Add(P);
			if (Near.Num() >= 3) break;
		}
	}
	for (const FVector& To : Near)
	{
		const FVector PR = FMath::Lerp(AtR, To, FMath::FRandRange(0.35, 0.65));
		const FVector P = R.TransformPosition(PR);
		Model.Add(uint64(Truck->GetUniqueID()), WheelNo, ToV3(PR), ToV3(NR), SizeCm * 0.8, Truck->DesignFrame().InverseTransformPosition(P).Z / 100.0);
	}
	LumpsOf(Truck).bDirty = true;
	++Strikes;
}

void FDIMudClumps::WashTruck(const ADITruck* Truck, double LoM, double HiM, double Keep)
{
	if (!Truck) return;
	Model.WashTruck(uint64(Truck->GetUniqueID()), LoM, HiM, Keep);
	if (FTruckLumps* L = Trucks.Find(uint64(Truck->GetUniqueID()))) L->bDirty = true;
}

void FDIMudClumps::WashNear(const FVector& At, double RadiusCm, double Keep)
{
	for (auto& It : Trucks)
	{
		ADITruck* T = It.Value.Truck.Get();
		if (!T) continue;
		Model.WashNear(It.Key, ToV3(RootFrame(T).InverseTransformPosition(At)), RadiusCm, Keep);
		It.Value.bDirty = true;
	}
}

void FDIMudClumps::DrawArches(FTruckLumps& L)
{
	ADITruck* T = L.Truck.Get();
	USceneComponent* Root = T ? T->GetRootComponent() : nullptr;
	if (!Root) return;
	TArray<FTransform> Each[3];
	const uint64 Id = uint64(T->GetUniqueID());
	const FTransform RF = RootFrame(T);
	const TArray<FDIDrawnWheel>& Wh = T->Wheels();
	for (const DeadIronSim::FMudClump& K : Model.Clumps())
	{
		if (K.Truck != Id) continue;
		// A layer of mud on the face it struck, growing thicker the more is thrown at it, not a lump (the person,
		// 16 Dec 2026: "these globs of mud are fine when they are flung from the tyre but when they make impact with a
		// surface they become a thick layer which grows in thickness the more mud is thrown at it"). Its volume (the
		// lump's, by its size across) spread over a pad as wide as it reaches, overlapping its neighbours': a pad's
		// width grows slowly, its thickness with the mud on it. Its back on the face, never through it (round 35's
		// came through her thin cab floors), and never into the tyre's own sweep (the tread scrapes it there).
		const FVector N = ToVec(K.Normal).GetSafeNormal(1e-3, -FVector::UpVector);
		const double Vol = FMath::Cube(K.SizeCm);
		const double Wide = FMath::Clamp(K.SizeCm * 1.8, 10.0, 40.0);
		double ThickCm = FMath::Clamp(0.9 * Vol / (Wide * Wide), 0.6, 0.6 * Wide);
		FVector At = ToVec(K.At) + N * (0.5 * ThickCm + 0.3);
		if (Wh.IsValidIndex(K.Wheel - 1) && Wh[K.Wheel - 1].Radius > 0.f)
		{
			const FDIDrawnWheel& W = Wh[K.Wheel - 1];
			const FVector Hub = RF.InverseTransformPosition(W.Hub);
			const FVector Fwd = RF.InverseTransformVectorNoScale(W.Forward).GetSafeNormal(1e-3, FVector::ForwardVector);
			const FVector Up = RF.InverseTransformVectorNoScale(FVector::UpVector);
			const FVector Axle = FVector::CrossProduct(Up, Fwd).GetSafeNormal(1e-3, FVector::RightVector);
			const FVector D = ToVec(K.At) - Hub;
			const double Round = (D - Axle * FVector::DotProduct(D, Axle)).Size();
			const double Room = Round - W.Radius * 100.0 - 3.0;
			if (ThickCm + 0.3 > Room)
			{
				ThickCm = FMath::Max(0.4, Room - 0.3);
				At = ToVec(K.At) + N * (0.5 * ThickCm + 0.3);
			}
		}
		const double Spin = K.Seed * 360.0;
		const FQuat Q = FRotationMatrix::MakeFromZ(N).ToQuat() * FQuat(FVector::UpVector, FMath::DegreesToRadians(Spin));
		const FVector Scale(Wide / 100.0 * FMath::Lerp(0.9, 1.2, FMath::Frac(K.Seed * 7.31)), Wide / 100.0 * FMath::Lerp(0.85, 1.1, FMath::Frac(K.Seed * 3.17)), ThickCm / 100.0);
		Each[int32(K.Seed * 2.999)].Add(FTransform(Q, At, Scale));
	}
	for (int32 I = 0; I < 3; ++I)
	{
		UInstancedStaticMeshComponent* C = L.Arch[I].Get();
		if (!C && Each[I].Num() > 0)
		{
			C = NewLumps(T, Meshes[I].Get(), LumpLook.Get(), TEXT("MudArchLumps"));
			C->SetupAttachment(Root);
			C->SetUsingAbsoluteScale(true);
			C->RegisterComponent();
			L.Arch[I] = C;
		}
		if (!C) continue;
		C->ClearInstances();
		if (Each[I].Num() > 0) C->AddInstances(Each[I], false);
	}
}

void FDIMudClumps::Tread(ADITruck* Truck, int32 I, const FDIDrawnWheel& Wheel, double Packed)
{
	if (!Truck || !Ready() || Wheel.Radius <= 0.f) return;
	FTruckLumps& L = LumpsOf(Truck);
	if (L.Treads.Num() <= I)
	{
		L.Treads.SetNum(I + 1);
		L.TreadPacked.SetNum(I + 1);
		L.TreadShown.SetNum(I + 1);
		L.TreadSize.SetNum(I + 1);
		for (int32 J = 0; J <= I; ++J)
			if (L.TreadPacked[J] == 0.0 && !L.Treads[J].IsValid()) L.TreadPacked[J] = -1.0;
	}
	Packed = FMath::Clamp(Packed, 0.0, 2.0); // (0..1 its grooves, 1..2 wet mud caked over its lugs)
	UInstancedStaticMeshComponent* C = L.Treads[I].Get();
	UStaticMeshComponent* Mesh = Truck->WheelMesh(I);
	// (Her wheel's mesh made again (her model rebuilt): its lumps go with the old one and are laid afresh on the new.)
	if (C && C->GetAttachParent() != Mesh)
	{
		C->DestroyComponent();
		C = nullptr;
		L.Treads[I] = nullptr;
		L.TreadPacked[I] = -1.0;
	}
	// (Drawn again only as its packing changes: a few times as a bog fills it, not every frame.)
	if (L.TreadPacked[I] >= 0.0 && FMath::Abs(Packed - L.TreadPacked[I]) < 0.03) return;
	if (!C)
	{
		// (None till its grooves first hold some.)
		if (Packed < 0.12 || !Mesh) return;
		C = NewLumps(Truck, Meshes[1].Get(), LumpLook.Get(), TEXT("MudTreadLumps"));
		// Its frame: at the middle of the tyre as modelled, X along the axle, Z up; then carried by the wheel's own
		// mesh, turning and steering with it (whichever way round it stands now: its lumps go all round). The tyre's
		// size is the mesh's own, not her spec's: Si-Beast round 21, at the spec's radius the middle lanes sat inside
		// the rubber and only the shoulder lane showed, a necklace of beads round the tyre's edge.
		const FVector Fwd = Wheel.Forward.GetSafeNormal(1e-3, FVector::ForwardVector);
		const FVector Axle = FVector::CrossProduct(FVector::UpVector, Fwd).GetSafeNormal(1e-3, FVector::RightVector);
		FVector Centre = Wheel.Hub;
		FVector2D Size(Wheel.Radius * 100.0, FMath::Max(10.0, Wheel.Width * 100.0));
		const FBoxSphereBounds Local = Mesh->CalcBounds(FTransform::Identity);
		if (Local.BoxExtent.GetMin() > 0.0)
		{
			const FTransform MT = Mesh->GetComponentTransform();
			const FVector AxleLocal = MT.InverseTransformVectorNoScale(Axle);
			const FVector Sc = MT.GetScale3D().GetAbs();
			const FVector Half = Local.BoxExtent * Sc;
			const int32 Ax = FMath::Abs(AxleLocal.X) >= FMath::Max(FMath::Abs(AxleLocal.Y), FMath::Abs(AxleLocal.Z)) ? 0 : (FMath::Abs(AxleLocal.Y) >= FMath::Abs(AxleLocal.Z) ? 1 : 2);
			double Rad = 0.0;
			for (int32 K = 0; K < 3; ++K)
			{
				if (K != Ax) Rad = FMath::Max(Rad, Half[K]);
			}
			// (Only a tyre's own: a mesh much off her spec's size is something else, keep the spec.)
			if (Rad > 0.7 * Size.X && Rad < 1.4 * Size.X)
			{
				// (Round across from the mesh's middle, but along the axle at her hub and as wide as her spec's tyre:
				// a wheel mesh's bounds take in its drum and hub inboard of the tyre, and rounds 31-32 laid a string of
				// beads past the tyre's inner shoulder.)
				const FVector Mid = MT.TransformPosition(Local.Origin);
				Size = FVector2D(Rad, Size.Y);
				Centre = Mid + Axle * FVector::DotProduct(Wheel.Hub - Mid, Axle);
			}
		}
		L.TreadSize[I] = Size;
		// (Its own scale, not the wheel's: her parts are scaled meshes, and a ring of lumps under a non-uniformly scaled
		// wheel turning round sheared into a flat band across the wheel's face (0.18.0, the person's picture).)
		C->SetUsingAbsoluteScale(true);
		C->SetWorldTransform(FTransform(FRotationMatrix::MakeFromXZ(Axle, FVector::UpVector).ToQuat(), Centre));
		C->RegisterComponent();
		C->AttachToComponent(Mesh, FAttachmentTransformRules::KeepWorldTransform);
		L.Treads[I] = C;
	}
	L.TreadPacked[I] = Packed;
	// Its slots: round it every 6 cm or so, across it every 7 cm; each lump down in the grooves between the lugs, from
	// their floor up as far as they are full, as long as its slot round and as wide as its slot across (MudTreadPack).
	const FVector2D TS = L.TreadSize.IsValidIndex(I) && L.TreadSize[I].X > 0.0 ? L.TreadSize[I] : FVector2D(Wheel.Radius * 100.0, FMath::Max(10.0, Wheel.Width * 100.0));
	// (Its face, not its rounded shoulders: rounds 31-33's lumps past the shoulders stood out as a string of beads.)
	const double Rcm = TS.X, Wcm = TS.Y * 0.8;
	const int32 Round = FMath::Clamp(FMath::RoundToInt(2.0 * PI * Rcm / 6.0), 24, 120);
	const int32 Across = FMath::Clamp(FMath::RoundToInt(Wcm / 7.0), 2, 5);
	const double Along = 2.0 * PI * Rcm / Round, Wide = Wcm / Across;
	const double Depth = FMath::Clamp(0.1 * Rcm, 2.0, 7.0); // (its lugs' depth)
	// One layer of mud all round it, not lumps: the person, 16 Dec 2026, "the tyre tread gaps would fill with mud not
	// globs ... slowly filling with layers of mud to the point where the tyre starts to resemble a slick tyre with no
	// discernable grip" (and their picture: a caked tractor tyre, the mud standing proud of the lugs, only their tops'
	// lines showing). Overlapping tiles of packed mud round it and across it, their faces at one level, from the
	// grooves' floor up as far as they are full: under the lugs' tops the rubber hides them and only the gaps show mud;
	// full, level with the lugs' tops (their second picture: the grooves packed flush, the lugs' tops showing as
	// lines through it), a slick band of mud.
	TArray<FTransform> Each;
	Each.Reserve(Round * Across);
	int32 Shown = 0;
	// (Wet, past full, more over the lugs: their picture "it can get real bad when wet", a tyre wrapped in mud a lug's
	// depth and more thick, smooth, no tread left to see.)
	const double Level = Depth * 1.06 * FMath::Clamp((Packed - 0.08) / 0.85, 0.0, 1.0) + Depth * 1.2 * FMath::Clamp(Packed - 1.0, 0.0, 1.0); // (its face over the grooves' floor)
	for (int32 A = 0; A < Round && Level > 0.3; ++A)
		for (int32 B = 0; B < Across; ++B)
		{
			const int32 Slot = A * Across + B;
			const uint32 H = uint32(Slot + I * 1000) * 2654435761u;
			const double H1 = double((H >> 8) & 1023u) / 1023.0, H2 = double((H >> 18) & 1023u) / 1023.0;
			const double Ang = 2.0 * PI * (A + 0.5 * (B % 2) + 0.2 * (H1 - 0.5)) / Round;
			const FVector Out(0.0, FMath::Sin(Ang), FMath::Cos(Ang));
			const FVector Tan(0.0, FMath::Cos(Ang), -FMath::Sin(Ang));
			const double X = (B + 0.5) * Wide - 0.5 * Wcm;
			// (A little thinner toward the shoulders, ragged.)
			const double Edge = FMath::Square(FMath::Clamp(FMath::Abs(X) / (0.5 * Wcm), 0.0, 1.0));
			const double Thick = FMath::Max(0.3, Level * (1.0 - 0.35 * Edge) * FMath::Lerp(0.9, 1.1, H2));
			const FQuat Q = FRotationMatrix::MakeFromZX(Out, Tan).ToQuat() * FQuat(FVector::UpVector, (H2 - 0.5) * 0.3);
			const FVector Scale(Along * 1.6 / 100.0, Wide * 1.5 / 100.0, Thick / 100.0);
			Each.Add(FTransform(Q, FVector(X, 0.0, 0.0) + Out * (Rcm - Depth + 0.5 * Thick), Scale));
			++Shown;
		}
	C->ClearInstances();
	if (Each.Num() > 0) C->AddInstances(Each, false);
	C->SetVisibility(Each.Num() > 0);
	L.TreadShown[I] = Shown;
}

void FDIMudClumps::Tick(double Dt)
{
	for (const int32 Id : Model.TakeRemoved()) (void)Id; // (drawn again with her arch below)
	(void)Model.TakeDirty();
	DrawClock += Dt;
	if (DrawClock < 0.25) return;
	DrawClock = 0.0;
	for (auto It = Trucks.CreateIterator(); It; ++It)
	{
		if (!It.Value().Truck.IsValid())
		{
			// (Her gone: her lumps with her; her components went with her.)
			Model.Forget(It.Key());
			It.RemoveCurrent();
			continue;
		}
		if (It.Value().bDirty)
		{
			It.Value().bDirty = false;
			DrawArches(It.Value());
		}
	}
}

void FDIMudClumps::Clear()
{
	for (auto& It : Trucks)
	{
		for (int32 I = 0; I < 3; ++I)
			if (UInstancedStaticMeshComponent* C = It.Value.Arch[I].Get()) C->DestroyComponent();
		for (const TWeakObjectPtr<UInstancedStaticMeshComponent>& W : It.Value.Treads)
			if (UInstancedStaticMeshComponent* C = W.Get()) C->DestroyComponent();
		Model.Forget(It.Key);
	}
	Trucks.Reset();
}

void FDIMudClumps::TreadFit(const ADITruck* Truck, int32& Lumps, int32& Off) const
{
	Lumps = 0;
	Off = 0;
	const FTruckLumps* L = Truck ? Trucks.Find(uint64(Truck->GetUniqueID())) : nullptr;
	if (!L) return;
	const TArray<FDIDrawnWheel>& Wh = Truck->Wheels();
	for (int32 I = 0; I < L->Treads.Num() && I < Wh.Num(); ++I)
	{
		const UInstancedStaticMeshComponent* C = L->Treads[I].Get();
		if (!C || !C->IsVisible()) continue;
		const FDIDrawnWheel& W = Wh[I];
		// Measure in the ring's own frame (origin = mesh centre, X = axle), in
		// world units, so a wheel mesh set off its hub doesn't count as "off"
		// but a ring squashed by the wheel's scale still does.
		const FTransform CT = C->GetComponentTransform();
		const FVector Origin = CT.GetLocation();
		const FVector Axle = CT.GetUnitAxis(EAxis::X);
		const double R = L->TreadSize.IsValidIndex(I) && L->TreadSize[I].X > 0.0 ? L->TreadSize[I].X : W.Radius * 100.0;
		const double Half = 0.5 * (L->TreadSize.IsValidIndex(I) && L->TreadSize[I].Y > 0.0 ? L->TreadSize[I].Y : W.Width * 100.0);
		for (int32 K = 0; K < C->GetInstanceCount(); ++K)
		{
			FTransform T;
			if (!C->GetInstanceTransform(K, T, true)) continue;
			const FVector D = T.GetLocation() - Origin;
			const double Along = FVector::DotProduct(D, Axle);
			const double Round = (D - Axle * Along).Size();
			++Lumps;
			if (FMath::Abs(Round - R) > 8.0 || FMath::Abs(Along) > Half + 8.0) ++Off;
		}
	}
}

int32 FDIMudClumps::TreadLumps() const
{
	int32 N = 0;
	for (const auto& It : Trucks)
		for (const int32 S : It.Value.TreadShown) N += S;
	return N;
}

FString FDIMudClumps::Describe() const
{
	FString ByWheel;
	TMap<int32, int32> Count;
	TMap<int32, double> Biggest;
	for (const DeadIronSim::FMudClump& K : Model.Clumps())
	{
		Count.FindOrAdd(K.Wheel)++;
		double& B = Biggest.FindOrAdd(K.Wheel);
		B = FMath::Max(B, K.SizeCm);
	}
	for (const auto& It : Count) ByWheel += FString::Printf(TEXT(" w%d %d (biggest %.0f cm)"), It.Key, It.Value, Biggest.FindRef(It.Key));
	return FString::Printf(TEXT("lumps: %d in her arches from %d strikes (%d grown on),%s; %d packed in her treads%s"), ArchLumps(), Strikes, Model.Grown(),
		ByWheel.IsEmpty() ? TEXT(" none by wheel") : *ByWheel, TreadLumps(), Ready() ? TEXT("") : TEXT(", NO SM_MudGlob meshes"));
}

FString FDIMudClumps::ArchWhere(const ADITruck* Truck) const
{
	if (!Truck) return TEXT(" none");
	const TArray<FDIDrawnWheel>& Wh = Truck->Wheels();
	const FTransform R = RootFrame(Truck);
	const uint64 Id = uint64(Truck->GetUniqueID());
	FString Out;
	for (int32 I = 0; I < Wh.Num(); ++I)
	{
		const FDIDrawnWheel& W = Wh[I];
		const FVector Fwd = W.Forward.GetSafeNormal(1e-3, FVector::ForwardVector);
		const FVector Axle = FVector::CrossProduct(FVector::UpVector, Fwd).GetSafeNormal(1e-3, FVector::RightVector);
		const double Rcm = W.Radius * 100.0;
		const double Half = 0.5 * FMath::Max(10.0, W.Width * 100.0);
		TArray<double> Up, Gap, Along;
		int32 Over = 0, Down = 0;
		for (const DeadIronSim::FMudClump& K : Model.Clumps())
		{
			if (K.Truck != Id || K.Wheel != I + 1) continue;
			const FVector D = R.TransformPosition(ToVec(K.At)) - W.Hub;
			const double A = FVector::DotProduct(D, Axle);
			Up.Add(D.Z);
			Gap.Add((D - Axle * A).Size() - Rcm);
			Along.Add(A);
			if (FMath::Abs(A) < Half + 5.0 && D.Z > 0.0) ++Over;
			if (R.TransformVectorNoScale(ToVec(K.Normal)).Z < -0.35) ++Down;
		}
		if (Up.IsEmpty()) continue;
		auto Mid = [](TArray<double>& V) { V.Sort(); return V[V.Num() / 2]; };
		const int32 N = Up.Num();
		Out += FString::Printf(TEXT(" w%d %d: above hub %.0f cm, %.0f cm clear of the tyre, %.0f cm along the axle (half width %.0f), %d over the tread, %d facing down;"),
			I + 1, N, Mid(Up), Mid(Gap), Mid(Along), Half, Over, Down);
	}
	return Out.IsEmpty() ? FString(TEXT(" none")) : Out;
}
