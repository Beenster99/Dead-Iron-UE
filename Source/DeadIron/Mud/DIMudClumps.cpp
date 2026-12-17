// Mud that gathers as lumps, drawn: in the arches and packed in the treads (DIMudClumps.h).
#include "Mud/DIMudClumps.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Vehicle/DITruck.h"

namespace
{
// Tools/ue_build_mud.py: packed, torn lumps, about 100 cm across (the flight globs, rounded, read as river stones;
// they stand in if the clumps aren't built).
const TCHAR* LumpPaths[3] = {TEXT("/Game/Mud/SM_MudClump0.SM_MudClump0"), TEXT("/Game/Mud/SM_MudClump1.SM_MudClump1"), TEXT("/Game/Mud/SM_MudClump2.SM_MudClump2")};
const TCHAR* PatPaths[3] = {TEXT("/Game/Mud/SM_MudPat0.SM_MudPat0"), TEXT("/Game/Mud/SM_MudPat1.SM_MudPat1"), TEXT("/Game/Mud/SM_MudPat2.SM_MudPat2")};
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
		Pats[I].Reset(LoadObject<UStaticMesh>(nullptr, PatPaths[I], nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
	Band.Reset(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Mud/SM_MudBand.SM_MudBand"), nullptr, LOAD_NoWarn | LOAD_Quiet));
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
			// (Inside the fixture's own box, not its bounds in the world: a cab's fixtures' world box, turned with
			// her, took in her front arches, and round 40's arches built no mud under them.)
			// (Only mud lying on a face that looks up in there, on her cab's floor or dash: one looking down at the
			// wheel is the underside of her cab's floor, her arch's roof, and its mud hangs below it. Round 41 kept
			// 833 strikes out of the Gunner's cab and let 94 build, and nothing built up under her front arches.)
			// (One looking down is let be: round 43, kept out 3 cm inside her fixtures' boxes, 472 strikes went and her
			// rear arches' roofs built nothing. Pats under her cab are kept small instead (DrawArches): round 42's
			// poked into the Ranger's cab, +0.7%.)
			if (Normal.Z < 0.3) break;
			const double M = 2.0;
			if (!C || !C->IsVisible() || !C->GetStaticMesh() || !C->ComponentHasTag(FName(TEXT("DIMudCab")))) continue;
			const FTransform CT = C->GetComponentTransform();
			const FVector Sc = CT.GetScale3D().GetAbs().ComponentMax(FVector(1e-3));
			const FBox LB = C->GetStaticMesh()->GetBoundingBox();
			const FVector Off = (CT.InverseTransformPosition(At) - LB.GetCenter()) * Sc, Half = LB.GetExtent() * Sc;
			if (FMath::Abs(Off.X) < Half.X + M && FMath::Abs(Off.Y) < Half.Y + M && FMath::Abs(Off.Z) < Half.Z + M)
			{
				++CabSkipped;
				return;
			}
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
	if (Truck->Wheels().IsValidIndex(WheelNo - 1) && FVector::DotProduct(At - Truck->Wheels()[WheelNo - 1].Hub, FVector::UpVector) > 10.0) ++RoofStrikes;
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

namespace
{
	// The tyre's own middle and axle, in the world: the wheel mesh's pivot and its own axle axis, as the tread band
	// sits (her hub is off the tyre's middle on some trucks, 4-35 cm: Si-Beast rounds 43 and 48). Her hub and her
	// axle if she has no wheel mesh.
	void TyreFrame(const ADITruck* T, int32 I, const FDIDrawnWheel& W, FVector& Centre, FVector& Axle)
	{
		const FVector Fwd = W.Forward.GetSafeNormal(1e-3, FVector::ForwardVector);
		Axle = FVector::CrossProduct(FVector::UpVector, Fwd).GetSafeNormal(1e-3, FVector::RightVector);
		Centre = W.Hub;
		const UStaticMeshComponent* Mesh = T ? T->WheelMesh(I) : nullptr;
		if (!Mesh) return;
		const FTransform MT = Mesh->GetComponentTransform();
		const FVector AL = MT.InverseTransformVectorNoScale(Axle);
		const int32 Ax = FMath::Abs(AL.X) >= FMath::Max(FMath::Abs(AL.Y), FMath::Abs(AL.Z)) ? 0 : (FMath::Abs(AL.Y) >= FMath::Abs(AL.Z) ? 1 : 2);
		const FVector AxisW = MT.TransformVectorNoScale(FVector(Ax == 0 ? 1.0 : 0.0, Ax == 1 ? 1.0 : 0.0, Ax == 2 ? 1.0 : 0.0));
		Axle = FVector::DotProduct(AxisW, Axle) >= 0.0 ? AxisW : -AxisW;
		Centre = MT.GetLocation();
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
	OffParts = 0; OffSweep = 0; // (as last drawn)
	// (Her parts a pat can lie on: drawn, not a wheel, not her cab's, not our own mud.)
	TInlineComponentArray<UStaticMeshComponent*> Parts;
	{
		TInlineComponentArray<UStaticMeshComponent*> All;
		T->GetComponents<UStaticMeshComponent>(All);
		for (UStaticMeshComponent* C : All)
		{
			if (!C || !C->IsVisible() || !C->GetStaticMesh() || C->IsA<UInstancedStaticMeshComponent>() || T->IsWheelMesh(C)) continue;
			if (!C->ComponentHasTag(FName(TEXT("DIMudCab")))) Parts.Add(C);
		}
	}
	// (Each wheel's arch: its tyre's frame, and where the mud struck in it, the hub's plane, cm.)
	struct FArchPt { double X, Z, Vol; };
	struct FArchOf { FVector Hub, Axle, F, U; double Rcm = 0.0, Gap = 0.0, HalfW = 0.0; TArray<FArchPt> Pts; };
	TMap<int32, FArchOf> Arches;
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
		double Wide = FMath::Clamp(K.SizeCm * 2.6, 14.0, 48.0); // (round 44: at 1.8 x, under her arches they read as separate pebbles, not one caked layer)
		double WideA = Wide, WideB = Wide;
		FVector Along = FVector::ZeroVector;
		FTransform BestCT = FTransform::Identity; // (the part it struck: its box, unscaled frame, and the strike in it)
		FVector BestHalf(1e9), BestOff = FVector::ZeroVector;
		// (Room from the strike to that box's faces along a way, the nearer of both senses.)
		auto RoomAlong = [&](const FVector& DirRoot)
		{
			const FVector DL = BestCT.InverseTransformVectorNoScale(RF.TransformVectorNoScale(DirRoot));
			double Best = 1e9;
			for (int32 Ax = 0; Ax < 3; ++Ax)
			{
				if (FMath::Abs(DL[Ax]) < 1e-3) continue;
				Best = FMath::Min(Best, FMath::Max(0.0, BestHalf[Ax] - FMath::Abs(BestOff[Ax])) / FMath::Abs(DL[Ax]));
			}
			return Best;
		};
		// (On the part it struck, inside that face's edges: round 39's pats stood half off her mudflaps' bottom and
		// side edges, and one or two, on no part at all, hung in the air behind them. The smallest part whose own box
		// holds it is the one; across the face, the pat reaches no further than that box's edges.)
		{
			const FVector AtW = RF.TransformPosition(ToVec(K.At));
			const FVector NW = RF.TransformVectorNoScale(N);
			double BestVol = 1e30;
			FVector EdgeA = FVector::ZeroVector;
			double RoomA = 1e9, RoomB = 1e9;
			BestCT = FTransform::Identity; BestHalf = FVector(1e9); BestOff = FVector::ZeroVector;
			for (const UStaticMeshComponent* C : Parts)
			{
				const FBox LB = C->GetStaticMesh()->GetBoundingBox();
				const FTransform CT = C->GetComponentTransform();
				const FVector Sc = CT.GetScale3D().GetAbs().ComponentMax(FVector(1e-3));
				const FVector P = CT.InverseTransformPosition(AtW);
				const FVector Half = LB.GetExtent() * Sc, Mid = LB.GetCenter();
				const FVector Off = (P - Mid) * Sc;
				if (FMath::Abs(Off.X) > Half.X + 3.0 || FMath::Abs(Off.Y) > Half.Y + 3.0 || FMath::Abs(Off.Z) > Half.Z + 3.0) continue;
				const double V = (Half.X + 1.0) * (Half.Y + 1.0) * (Half.Z + 1.0);
				if (V >= BestVol) continue;
				BestVol = V;
				BestCT = FTransform(CT.GetRotation(), CT.GetLocation());
				BestHalf = Half;
				BestOff = Off;
				// (Its face's two edges' ways, the box's two axes most across the face, and the room to each edge: a
				// pat on a beam runs along it, as narrow as the beam, not a round pebble on it (round 45).)
				const FVector NL = CT.InverseTransformVectorNoScale(NW);
				int32 Ax0 = 0, Ax1 = 1;
				{
					const int32 Most = FMath::Abs(NL.X) >= FMath::Max(FMath::Abs(NL.Y), FMath::Abs(NL.Z)) ? 0 : (FMath::Abs(NL.Y) >= FMath::Abs(NL.Z) ? 1 : 2);
					Ax0 = (Most + 1) % 3;
					Ax1 = (Most + 2) % 3;
				}
				const FQuat CR = CT.GetRotation();
				EdgeA = CR.RotateVector(FVector(Ax0 == 0 ? 1.0 : 0.0, Ax0 == 1 ? 1.0 : 0.0, Ax0 == 2 ? 1.0 : 0.0));
				RoomA = Half[Ax0] - FMath::Abs(Off[Ax0]);
				RoomB = Half[Ax1] - FMath::Abs(Off[Ax1]);
			}
			if (BestVol > 1e29) // (on no part: drawn nowhere)
			{
				++OffParts;
				continue;
			}
			WideA = FMath::Min(Wide, 2.0 * FMath::Max(1.5, RoomA) + 3.0);
			WideB = FMath::Min(Wide, 2.0 * FMath::Max(1.5, RoomB) + 3.0);
			Along = RF.InverseTransformVectorNoScale(EdgeA);
		}
		// (Thin for its spread: a layer, not a dome.)
		double ThickCm = FMath::Clamp(0.9 * Vol / (WideA * WideB), 0.6, 0.25 * FMath::Min(WideA, WideB) + 0.6);
		FVector At = ToVec(K.At) + N * (0.5 * ThickCm + 0.3);
		FQuat Q = FQuat::Identity;
		bool bSwept = false;
		if (Wh.IsValidIndex(K.Wheel - 1) && Wh[K.Wheel - 1].Radius > 0.f)
		{
			const FDIDrawnWheel& W = Wh[K.Wheel - 1];
			FVector HubW, AxleW;
			TyreFrame(T, K.Wheel - 1, W, HubW, AxleW);
			const FVector Hub = RF.InverseTransformPosition(HubW);
			const FVector Axle = RF.InverseTransformVectorNoScale(AxleW).GetSafeNormal(1e-3, FVector::RightVector);
			const FVector Up = RF.InverseTransformVectorNoScale(FVector::UpVector);
			const FVector D = ToVec(K.At) - Hub;
			const double HalfW = 0.5 * FMath::Max(10.0, W.Width * 100.0) + 3.0;
			// (Over the tyre and its walls only, across: round 48's still reached 20-30 cm past them, out over the
			// arch's side. Mud struck on the arch's roof beside the tyre is drawn over the tyre's own width, under that
			// same roof.)
			const double AlongAxle = FMath::Clamp(FVector::DotProduct(D, Axle), -HalfW + 3.0, HalfW - 3.0);
			const FVector InPlane = D - Axle * FVector::DotProduct(D, Axle);
			const double Round = InPlane.Size();
			const double Rcm = W.Radius * 100.0;
			// (The tyre's sweep keeps this much clear of it: the inner edge of the person's drawn band, round 48's
			// picture, 16 Dec 2026, stands a hand's width off the tread.)
			const double Gap = FMath::Clamp(0.22 * Rcm, 8.0, 16.0); // (round 52's at 0.15 R sat close on the tread)
			const double Room = Round - Rcm - Gap;
			// (Down the arch's sides as far as its own lips, a little above the hub: the person's band runs down both
			// sides to there. Below it is the mudflap, and nothing on it.)
			const double Top = Round > 1.0 ? FVector::DotProduct(InPlane / Round, Up) : 0.0;
			// (And only on faces that look in at the wheel: none behind the arch or on the back of its flap, the
			// person, 16 Dec 2026: "no mud behind the wheel arch or flap. This sort of shape is the same for all of the
			// wheel arches".)
			const bool bFacesWheel = Round > 1.0 && FVector::DotProduct(N, -InPlane / Round) > 0.2;
			if (Room > 0.8 && Round > 1.0 && (Top < 0.12 || !bFacesWheel))
			{
				++OffSweep;
				continue;
			}
			if (Room > 0.8 && Round > 1.0)
			{
				// The band the person drew (16 Dec 2026, on round 48's picture: "The mud should accumulate within the
				// blue section marked"): from the arch's square outer edge in to a curve a hand's width off the tyre,
				// all round the arch, so thick in its corners and thin over the tyre's top, one solid mass.
				// Packed into the arch round the tyre, its inner face on a circle about the hub, not flat on the arch's
				// flat panels: the person, 0.19.0 (16 Dec 2026), "there are straight lines on the mud collection, they
				// line up on the straight lines of the wheel arches, that should more naturally follow the path of the
				// wheel arch". Mud packs from the arch's face in toward the tyre, the more of it the nearer the tyre's
				// sweep, which scrapes it to its own curve: deep in an arch's square corners, thin over the tyre's top.
				// Each pat runs round the wheel (its long way the tyre's turning way), from the face in to that curve.
				const FVector Out = InPlane / Round;                          // from the hub out to it
				const FVector Round1 = FVector::CrossProduct(Axle, Out).GetSafeNormal(); // round the wheel
				// (Nearly all of it reaches the curve, so its inner edge is that one smooth curve: round 50's, each to
				// its own depth by its size, hung as a fringe of separate slabs.)
				const double Fill = FMath::Clamp(K.SizeCm / 12.0, 0.7, 1.0) * FMath::Lerp(0.94, 1.0, FMath::Frac(K.Seed * 5.77));
				// (Round the wheel no longer than half its radius, so its flat ends stay clear of the tyre: they fall
				// short of the curve by their sagitta, a couple of cm; wide enough that neighbours overlap into one mass.)
				const double Arc = FMath::Clamp(Wide, 0.3 * Rcm, 0.5 * Rcm);
				const double Sag = FMath::Square(0.5 * Arc) / (2.0 * (Rcm + Gap));
				const double Inner = FMath::Min(Round - 0.6, Rcm + Gap + Sag + (1.0 - Fill) * FMath::Max(0.0, Room - Sag)); // its face toward the tyre
				ThickCm = FMath::Max(0.6, Round - Inner);
				WideB = FMath::Clamp(FMath::Min(Wide, 2.0 * (HalfW - FMath::Abs(AlongAxle))), 6.0, 2.0 * HalfW);
				// (Its ends no further than the part it struck reaches, round the wheel and across: round 49's stood
				// out past the arch's top back corner, a slab over the flap.)
				WideB = FMath::Max(4.0, FMath::Min(WideB, 2.0 * RoomAlong(Axle) + 3.0));
				WideA = FMath::Max(8.0, FMath::Min(Arc, 2.0 * RoomAlong(Round1) + 6.0));
				At = Hub + Axle * AlongAxle + Out * (0.5 * (Inner + Round));
				Q = FRotationMatrix::MakeFromZX(-Out, Round1).ToQuat() * FQuat(FVector::UpVector, (K.Seed - 0.5) * 0.2);
				bSwept = true;
				// (Not drawn as a pat of its own: it tells its arch's band where the arch's faces are and how much mud
				// is in it. Round 51's pats, however laid, read as separate slabs, not one mass.)
				FArchOf& A = Arches.FindOrAdd(K.Wheel);
				if (A.Pts.IsEmpty())
				{
					A.Hub = Hub;
					A.Axle = Axle;
					A.U = (Up - Axle * FVector::DotProduct(Up, Axle)).GetSafeNormal(1e-3, FVector::UpVector);
					A.F = FVector::CrossProduct(Axle, A.U);
					A.Rcm = Rcm;
					A.Gap = Gap;
					A.HalfW = HalfW;
				}
				A.Pts.Add({FVector::DotProduct(InPlane, A.F), FVector::DotProduct(InPlane, A.U), 0.52 * Vol});
				continue;
			}
		}
		// (Only mud packed round a wheel is drawn: round 49's few left lying flat (against the tyre, or of no wheel)
		// were the boxy blocks square to the panel above the flap and the pats come up in the Ranger's cab.)
		if (!bSwept)
		{
			++OffSweep;
			continue;
		}
		const FVector Scale(WideA / 100.0 * FMath::Lerp(0.85, 1.05, FMath::Frac(K.Seed * 7.31)), WideB / 100.0 * FMath::Lerp(0.85, 1.05, FMath::Frac(K.Seed * 3.17)), ThickCm / 100.0);
		Each[int32(K.Seed * 2.999)].Add(FTransform(Q, At, Scale));
	}
	// Each arch's mud as one mass: the band the person drew on round 48's picture (16 Dec 2026, "The mud should
	// accumulate within the blue section marked"; "no mud behind the wheel arch or flap. This sort of shape is the same
	// for all of the wheel arches"). Seen from the side it is the arch's own square outline, its roof and both its
	// legs down to their lips, less a curve a hand's width off the tyre: thick in the corners, thin over the top. The
	// arch's faces are where its mud struck (the roof the middle of the strikes over the tyre, the legs the furthest
	// fore and aft, the lips the lowest); the mud thrown in fills it from those faces in toward the curve, so a
	// little mud lines the arch thinly and a bog's worth packs it to the curve. Across, over the tyre's own width.
	TSet<int32> Drawn;
	if (!Arches.IsEmpty()) LastBandFill.Reset(); // (the muddy truck's, not a clean parked one's)
	for (TPair<int32, FArchOf>& P : Arches)
	{
		FArchOf& A = P.Value;
		if (A.Pts.Num() < 6) continue;
		auto Pct = [](TArray<double> V, double F) { V.Sort(); return V.IsEmpty() ? 0.0 : V[FMath::Clamp(int32(F * (V.Num() - 1) + 0.5), 0, V.Num() - 1)]; };
		const double C = A.Rcm + A.Gap; // the curve the tyre keeps clear
		TArray<double> TopZ, AllZ, Fore, Aft;
		double Vol = 0.0;
		for (const FArchPt& Q : A.Pts)
		{
			AllZ.Add(Q.Z);
			if (FMath::Abs(Q.X) < 0.5 * A.Rcm) TopZ.Add(Q.Z);
			if (Q.X > 0.0) Fore.Add(Q.X); else Aft.Add(Q.X);
			Vol += Q.Vol;
		}
		const double Roof = FMath::Max(C + 2.0, TopZ.Num() >= 3 ? Pct(TopZ, 0.5) : Pct(AllZ, 0.8));
		const double XF = FMath::Max(C + 2.0, Fore.Num() >= 3 ? Pct(Fore, 0.85) : C + 2.0);
		const double XR = FMath::Min(-(C + 2.0), Aft.Num() >= 3 ? Pct(Aft, 0.15) : -(C + 2.0));
		const double Lip = FMath::Clamp(Pct(AllZ, 0.12), 0.2 * A.Rcm, Roof - 4.0);
		// (Round the arch no further than its mud struck: round 53's ran on past the arch's rear leg onto the panel
		// behind it, and on the Gunner's front arches up beside her footwell.)
		TArray<double> AllTh;
		for (const FArchPt& Q : A.Pts) AllTh.Add(FMath::Atan2(Q.X, Q.Z));
		const double ThF = FMath::Min(FMath::Atan2(XF, Lip), Pct(AllTh, 0.92)), ThR = FMath::Max(FMath::Atan2(XR, Lip), Pct(AllTh, 0.08)); // (from straight up, + fore)
		if (ThF - ThR < 0.3) continue;
		auto Edge = [&](double Th)
		{
			const double Sn = FMath::Sin(Th), Cs = FMath::Cos(Th);
			double D = 1e9;
			if (Cs > 1e-3) D = FMath::Min(D, Roof / Cs);
			if (Sn > 1e-3) D = FMath::Min(D, XF / Sn);
			if (Sn < -1e-3) D = FMath::Min(D, XR / Sn);
			return D;
		};
		const int32 Steps = 72;
		const double DTh = (ThF - ThR) / Steps;
		// (And no further out than its mud struck, angle by angle: the arch's own faces, where the box's corners are
		// only guessed. The nearer side of the strikes about each angle, smoothed.)
		TArray<double> Prof;
		Prof.Init(-1.0, Steps + 1);
		for (int32 I = 0; I <= Steps; ++I)
		{
			const double Th = ThR + I * DTh;
			TArray<double> Near;
			for (const FArchPt& Q : A.Pts)
				if (FMath::Abs(FMath::Atan2(Q.X, Q.Z) - Th) < 0.12) Near.Add(FMath::Sqrt(Q.X * Q.X + Q.Z * Q.Z));
			if (Near.Num() >= 3) Prof[I] = Pct(Near, 0.65);
		}
		for (int32 I = 0; I <= Steps; ++I) // (gaps: from their neighbours, else the box)
			if (Prof[I] < 0.0)
			{
				int32 Lo = I, Hi = I;
				while (Lo >= 0 && Prof[Lo] < 0.0) --Lo;
				while (Hi <= Steps && Prof[Hi] < 0.0) ++Hi;
				if (Lo >= 0 && Hi <= Steps) Prof[I] = FMath::Lerp(Prof[Lo], Prof[Hi], double(I - Lo) / (Hi - Lo));
				else if (Lo >= 0) Prof[I] = Prof[Lo];
				else if (Hi <= Steps) Prof[I] = Prof[Hi];
				else Prof[I] = 1e9;
			}
		for (int32 Pass = 0; Pass < 3; ++Pass)
		{
			TArray<double> Sm = Prof;
			for (int32 I = 1; I < Steps; ++I) Sm[I] = 0.25 * Prof[I - 1] + 0.5 * Prof[I] + 0.25 * Prof[I + 1];
			Prof = Sm;
		}
		TArray<double> Bs;
		// (Over the tyre's top at least a lining a hand thick, all along: round 54's thinned to nothing mid-roof.)
		for (int32 I = 0; I <= Steps; ++I)
		{
			const double Th = ThR + I * DTh;
			const double Least = C + FMath::Lerp(2.0, 7.0, 1.0 - FMath::SmoothStep(0.45, 0.8, FMath::Abs(Th)));
			Bs.Add(FMath::Max(FMath::Max(C + 2.0, FMath::Min(Least, Edge(Th) - 0.5)), FMath::Min(Edge(Th), Prof[I]))); // (never past the arch's roof)
		}
		double Full = 0.0;
		for (int32 I = 0; I < Steps; ++I)
		{
			const double B = 0.5 * (Bs[I] + Bs[I + 1]);
			if (B > C) Full += 0.5 * (B * B - C * C) * DTh;
		}
		Full *= 2.0 * A.HalfW;
		if (Full <= 1.0) continue;
		// (How full: a lining at first, packed to the curve by a bog's worth.)
		// (Round 52: the Ranger's arches at 11-27% full read as no mud at all; a good thick lining from the first.)
		const double Fill = FMath::Clamp(Vol / (0.3 * Full), 0.3, 1.0);
		const double Ph = FMath::Frac(A.Hub.X * 0.0137 + A.Hub.Y * 0.0291) * 6.2832;
		TArray<FVector> Pos, Nrm;
		TArray<FVector2D> Uv;
		TArray<int32> Tri;
		auto At = [&](double Th, double R, double Ax) { return A.Hub + A.Axle * Ax + (A.F * FMath::Sin(Th) + A.U * FMath::Cos(Th)) * R; };
		auto Quad = [&](const FVector& P0, const FVector& P1, const FVector& P2, const FVector& P3, const FVector& N, const FVector2D& U0, const FVector2D& U1, const FVector2D& U2, const FVector2D& U3)
		{
			const int32 B0 = Pos.Num();
			Pos.Append({P0, P1, P2, P3});
			Nrm.Append({N, N, N, N});
			Uv.Append({U0, U1, U2, U3});
			// (Unreal's front faces wind clockwise seen from the front: their cross product points away from it.)
			if (FVector::DotProduct(FVector::CrossProduct(P1 - P0, P2 - P0), N) > 0.0) Tri.Append({B0, B0 + 2, B0 + 1, B0, B0 + 3, B0 + 2});
			else Tri.Append({B0, B0 + 1, B0 + 2, B0, B0 + 2, B0 + 3});
		};
		TArray<double> Ths, Ins, Outs;
		for (int32 I = 0; I <= Steps; ++I)
		{
			const double Th = ThR + I * DTh;
			const double B = Bs[I] - 0.3; // (just off the arch's face: a cm into it came through her thin cab floor, round 52)
			const double Rough = 1.2 * FMath::Sin(7.0 * Th + Ph) + 0.7 * FMath::Sin(17.0 * Th + 2.3 * Ph) + 0.4 * FMath::Sin(41.0 * Th + Ph);
			const double In = FMath::Clamp(B - Fill * (B - C) + Rough, C, B - 1.2);
			Ths.Add(Th);
			Ins.Add(In);
			Outs.Add(B);
		}
		const double HW = FMath::Max(5.0, A.HalfW - 2.0);
		// The face toward the tyre: lumpy packed mud, not a flat sheet (round 52's read as a painted panel). A grid
		// round the arch and across it; each point's depth its band's, rough in both ways, and rounding off toward
		// the tyre's walls as mud squeezed out at the sides does.
		const int32 Na = 10;
		auto Depth = [&](int32 I, int32 J)
		{
			const double Th = Ths[I];
			const double Ax = -HW + 2.0 * HW * J / Na;
			const double Sc = Th * C; // (cm round the arch)
			const double Lumps = 2.6 * FMath::Sin(0.23 * Sc + 0.17 * Ax + Ph) + 1.6 * FMath::Sin(0.51 * Sc - 0.37 * Ax + 2.1 * Ph)
				+ 0.7 * FMath::Sin(1.13 * Sc + 0.83 * Ax + 0.7 * Ph) + 0.4 * FMath::Sin(2.3 * Sc - 1.9 * Ax);
			const double Side = FMath::SmoothStep(0.55, 1.0, FMath::Abs(Ax) / HW);
			const double R = Ins[I] + Lumps + Side * 0.7 * (Outs[I] - Ins[I]);
			return FMath::Clamp(R, C, Outs[I] - 1.0);
		};
		auto Inner = [&](int32 I, int32 J) { return At(Ths[I], Depth(I, J), -HW + 2.0 * HW * J / Na); };
		{
			const int32 Base = Pos.Num();
			for (int32 I = 0; I <= Steps; ++I)
				for (int32 J = 0; J <= Na; ++J)
				{
					const FVector Pt = Inner(I, J);
					const FVector DT = Inner(FMath::Min(I + 1, Steps), J) - Inner(FMath::Max(I - 1, 0), J);
					const FVector DA = Inner(I, FMath::Min(J + 1, Na)) - Inner(I, FMath::Max(J - 1, 0));
					FVector N = FVector::CrossProduct(DT, DA).GetSafeNormal();
					const FVector Radial = A.F * FMath::Sin(Ths[I]) + A.U * FMath::Cos(Ths[I]);
					if (FVector::DotProduct(N, Radial) > 0.0) N = -N; // (looking in at the tyre)
					Pos.Add(Pt);
					Nrm.Add(N);
					Uv.Add(FVector2D(Ths[I] * C / 100.0, (-HW + 2.0 * HW * J / Na) / 100.0));
				}
			for (int32 I = 0; I < Steps; ++I)
				for (int32 J = 0; J < Na; ++J)
				{
					const int32 V0 = Base + I * (Na + 1) + J, V1 = V0 + 1, V2 = V0 + (Na + 1) + 1, V3 = V0 + (Na + 1);
					const FVector N = Nrm[V0] + Nrm[V2];
					if (FVector::DotProduct(FVector::CrossProduct(Pos[V1] - Pos[V0], Pos[V2] - Pos[V0]), N) > 0.0) Tri.Append({V0, V2, V1, V0, V3, V2});
					else Tri.Append({V0, V1, V2, V0, V2, V3});
				}
		}
		for (int32 I = 0; I < Steps; ++I)
		{
			const double T0 = Ths[I], T1 = Ths[I + 1];
			const double S0 = T0 * C / 100.0, S1 = T1 * C / 100.0; // (its uv in metres round the arch)
			// Its two sides, across the tyre's walls.
			for (const double Sd : {-1.0, 1.0})
			{
				const int32 J = Sd < 0.0 ? 0 : Na;
				const double D0 = Depth(I, J), D1 = Depth(I + 1, J);
				const FVector O0 = At(T0, Outs[I], Sd * HW), O1 = At(T1, Outs[I + 1], Sd * HW), N0 = At(T0, D0, Sd * HW), N1 = At(T1, D1, Sd * HW);
				Quad(N0, O0, O1, N1, A.Axle * Sd, FVector2D(S0, D0 / 100.0), FVector2D(S0, Outs[I] / 100.0), FVector2D(S1, Outs[I + 1] / 100.0), FVector2D(S1, D1 / 100.0));
			}
		}
		// Its two ends, at the legs' lips.
		for (const int32 E : {0, Steps})
		{
			const double Th = Ths[E];
			const FVector N = (A.F * FMath::Cos(Th) - A.U * FMath::Sin(Th)) * (E == 0 ? -1.0 : 1.0);
			for (int32 J = 0; J < Na; ++J)
			{
				const double A0 = -HW + 2.0 * HW * J / Na, A1 = -HW + 2.0 * HW * (J + 1) / Na;
				Quad(At(Th, Depth(E, J), A0), At(Th, Outs[E], A0), At(Th, Outs[E], A1), At(Th, Depth(E, J + 1), A1), N,
					FVector2D(0, A0 / 100.0), FVector2D((Outs[E] - Ins[E]) / 100.0, A0 / 100.0), FVector2D((Outs[E] - Ins[E]) / 100.0, A1 / 100.0), FVector2D(0, A1 / 100.0));
			}
		}
		// (Its earth's grain at the lumps' size: M_MudLump grains by the mesh's own place, made for a lump 100 units
		// across scaled down to some 20 cm, so drawn here at a quarter scale its crumbs and stones are theirs, not
		// round 52's camouflage blotches a hand across.)
		for (FVector& V : Pos) V *= 4.0;
		UProceduralMeshComponent* M = L.Bands.FindRef(P.Key).Get();
		if (!M)
		{
			M = NewObject<UProceduralMeshComponent>(T, MakeUniqueObjectName(T, UProceduralMeshComponent::StaticClass(), TEXT("MudArchBand")));
			M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			M->SetCanEverAffectNavigation(false);
			M->bReceivesDecals = false;
			M->SetCastShadow(true);
			M->SetMobility(EComponentMobility::Movable);
			M->bVisibleInRayTracing = false; // (as the lumps: the flung mud's traces must not strike it)
			M->bAffectDistanceFieldLighting = false;
			M->bUseComplexAsSimpleCollision = false;
			M->SetupAttachment(Root);
			M->SetUsingAbsoluteScale(true);
			M->RegisterComponent();
			L.Bands.Add(P.Key, M);
		}
		// (In her root's frame without its scale: the band's sums are in cm, her frame.)
		M->SetWorldTransform(FTransform(RF.GetRotation(), RF.GetLocation(), FVector(0.25)));
		M->CreateMeshSection_LinearColor(0, Pos, Tri, Nrm, Uv, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		if (LumpLook.IsValid()) M->SetMaterial(0, LumpLook.Get());
		M->SetVisibility(true);
		Drawn.Add(P.Key);
		LastBandFill.Add(FString::Printf(TEXT("w%d %.0f%% (roof %.0f, legs %.0f/%.0f, lips %.0f, curve %.0f cm)"), P.Key, 100.0 * Fill, Roof, XF, XR, Lip, C));
	}
	for (auto& B : L.Bands)
		if (!Drawn.Contains(B.Key))
			if (UProceduralMeshComponent* M = B.Value.Get()) M->SetVisibility(false);
	for (int32 I = 0; I < 3; ++I)
	{
		UInstancedStaticMeshComponent* C = L.Arch[I].Get();
		if (!C && Each[I].Num() > 0)
		{
			// (Flat pats of a layer; round 38's torn clumps read as stones stuck on the flap.)
			C = NewLumps(T, Pats[I].IsValid() ? Pats[I].Get() : Meshes[I].Get(), LumpLook.Get(), TEXT("MudArchLumps"));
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
		C = NewLumps(Truck, Band.IsValid() ? Band.Get() : Meshes[1].Get(), LumpLook.Get(), TEXT("MudTreadLumps"));
		// Its frame: at the middle of the tyre as modelled, X along the axle, Z up; then carried by the wheel's own
		// mesh, turning and steering with it (whichever way round it stands now: its lumps go all round). The tyre's
		// size is the mesh's own, not her spec's: Si-Beast round 21, at the spec's radius the middle lanes sat inside
		// the rubber and only the shoulder lane showed, a necklace of beads round the tyre's edge.
		const FVector Fwd = Wheel.Forward.GetSafeNormal(1e-3, FVector::ForwardVector);
		const FVector Axle = FVector::CrossProduct(FVector::UpVector, Fwd).GetSafeNormal(1e-3, FVector::RightVector);
		FVector Centre = Wheel.Hub;
		FVector BandAxle = Axle;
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
			UE_LOG(LogTemp, Log, TEXT("DI MUD: %s wheel %d tread band fit: mesh %s half size %.0f x %.0f x %.0f cm (axle its axis %d), round %.0f cm against her spec's %.0f cm"),
				*Truck->GetName(), I + 1, Mesh->GetStaticMesh() ? *Mesh->GetStaticMesh()->GetName() : TEXT("none"), Half.X, Half.Y, Half.Z, Ax, Rad, Size.X);
			// (On the wheel mesh's own spin: its pivot, round its own axle axis, so the band turns true with it. Set
			// on her hub and her axle (round 43), it ran out of true on a wheel mesh off its hub (4-21 cm on the
			// Ranger) and swelled over the lugs and past the tyre's inner wall on one side as it turned. Her spec's
			// size: the meshes' bounds measure past their tyres (88 cm round against 61).)
			const FVector AxisW = MT.TransformVectorNoScale(FVector(Ax == 0 ? 1.0 : 0.0, Ax == 1 ? 1.0 : 0.0, Ax == 2 ? 1.0 : 0.0));
			BandAxle = FVector::DotProduct(AxisW, Axle) >= 0.0 ? AxisW : -AxisW;
			Centre = MT.GetLocation();
			UE_LOG(LogTemp, Log, TEXT("DI MUD: %s wheel %d tread band: its pivot %.1f cm along her axle from her hub, %.1f cm off it across"),
				*Truck->GetName(), I + 1, FVector::DotProduct(Centre - Wheel.Hub, Axle), ((Centre - Wheel.Hub) - Axle * FVector::DotProduct(Centre - Wheel.Hub, Axle)).Size());
		}
		L.TreadSize[I] = Size;
		// (Its own scale, not the wheel's: her parts are scaled meshes, and a ring of lumps under a non-uniformly scaled
		// wheel turning round sheared into a flat band across the wheel's face (0.18.0, the person's picture).)
		C->SetUsingAbsoluteScale(true);
		C->SetWorldTransform(FTransform(FRotationMatrix::MakeFromX(BandAxle).ToQuat(), Centre));
		C->RegisterComponent();
		C->AttachToComponent(Mesh, FAttachmentTransformRules::KeepWorldTransform);
		L.Treads[I] = C;
	}
	L.TreadPacked[I] = Packed;
	// One hoop of packed mud round it (SM_MudBand), its face at the mud's level over the grooves' floor: under the lugs'
	// tops the rubber hides it and only the gaps show mud, filling; level with them (the person's second picture: the
	// grooves packed flush, the lugs' tops showing as lines through it), a slick band; wet, past them, a tyre wrapped in
	// mud. The person, 16 Dec 2026: "the tyre tread gaps would fill with mud not globs ... slowly filling with layers of
	// mud to the point where the tyre starts to resemble a slick tyre with no discernable grip"; "it can get real bad
	// when wet". (Si-Beast round 37b: tiles of the lump meshes still read as a string of pebbles, one per gap.)
	const FVector2D TS = L.TreadSize.IsValidIndex(I) && L.TreadSize[I].X > 0.0 ? L.TreadSize[I] : FVector2D(Wheel.Radius * 100.0, FMath::Max(10.0, Wheel.Width * 100.0));
	// (Its face, not its rounded shoulders: rounds 31-33's mud past the shoulders stood out as a string of beads.)
	const double Rcm = TS.X, Wcm = TS.Y * 0.84; // (the whole tread: the person, 16 Dec 2026, "should go to the extent of the tread itself"; set out from her hub below)
	const double Depth = FMath::Clamp(0.07 * Rcm, 2.0, 5.0); // (its lugs' depth: round 42, at 0.1 of its radius the band stood over the lugs' tops; that was its running out of true)
	// (Wet, past full, more over the lugs: a lug's depth and more of mud, smooth, no tread left to see.)
	const double Level = Depth * 0.95 * FMath::Clamp((Packed - 0.08) / 0.85, 0.0, 1.0) + Depth * 1.2 * FMath::Clamp(Packed - 1.0, 0.0, 1.0); // (its face over the grooves' floor)
	TArray<FTransform> Each;
	int32 Shown = 0;
	if (Level > 0.3 && Band.IsValid())
	{
		// (The hoop is 100 cm across and wide along its X, the axle: turned a little each time it's drawn again, so its
		// swells don't sit the same way round every wheel.)
		const double Rad = Rcm - Depth + Level;
		const FQuat Spin(FVector::ForwardVector, 2.0 * PI * FMath::Frac(0.37 * I + 0.11));
		Each.Add(FTransform(Spin, FVector::ZeroVector, FVector(Wcm / 100.0, Rad / 50.0, Rad / 50.0)));
		Shown = 1;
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
		for (auto& B : It.Value.Bands)
			if (UProceduralMeshComponent* C = B.Value.Get()) C->DestroyComponent();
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
	return FString::Printf(TEXT("lumps: %d in her arches from %d strikes (%d above the hubs, %d kept out of cabs; %d pats on no part, %d not in an arch's band) (%d grown on), bands %s,%s; %d treads packed with a band of mud%s"), ArchLumps(), Strikes, RoofStrikes, CabSkipped, OffParts, OffSweep, Model.Grown(), LastBandFill.IsEmpty() ? TEXT("none") : *FString::Join(LastBandFill, TEXT("; ")),
		ByWheel.IsEmpty() ? TEXT(" none by wheel") : *ByWheel, TreadLumps(), Ready() ? (Band.IsValid() ? TEXT("") : TEXT(", NO SM_MudBand")) : TEXT(", NO SM_MudGlob meshes"));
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
		FVector Hub, Axle;
		TyreFrame(Truck, I, W, Hub, Axle); // (the tyre's middle, as the pats are drawn about)
		const double Rcm = W.Radius * 100.0;
		const double Half = 0.5 * FMath::Max(10.0, W.Width * 100.0);
		TArray<double> Up, Gap, Along;
		int32 Over = 0, Down = 0;
		for (const DeadIronSim::FMudClump& K : Model.Clumps())
		{
			if (K.Truck != Id || K.Wheel != I + 1) continue;
			const FVector D = R.TransformPosition(ToVec(K.At)) - Hub;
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
