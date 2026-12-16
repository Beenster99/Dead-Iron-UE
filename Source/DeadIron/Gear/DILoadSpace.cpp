#include "Gear/DILoadSpace.h"

#include "Cargo/DICargoComponent.h"
#include "Cargo/DICargoSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/DIKeys.h"
#include "GameFramework/Pawn.h"
#include "Gear/DIGearSubsystem.h"
#include "Gear/Gear.h"
#include "Kit/DIKitItem.h"
#include "Trailer/DITrailerComponent.h"
#include "UI/DIPrompts.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DITeardownComponent.h"

const FName FDILoadSpace::FloorSpot(TEXT("cargoFloor"));
const FName FDILoadSpace::RoofSpot(TEXT("cargoRoof"));

namespace DILoadSpaceDetail
{
// The shed's ladder (Data/Gear/gear.json): stood by her, it reaches her roof.
const char* const LadderProp = "ladder_sectioned_01";
// How far in from a roof model's edges things stand (its gutter, its curve down at the sides) (cm).
constexpr double RoofIn = 8.0;

// A part's box on her, in her actor frame (cm). Invalid if it isn't drawn.
FBox PartBox(const ADITruck* T, FName Part)
{
	const UStaticMeshComponent* C = T ? T->PartMesh(Part) : nullptr;
	if (!C || !C->GetStaticMesh() || !ADITruck::PartShown(C)) return FBox(ForceInit);
	if (const UDITeardownComponent* W = T->FindComponentByClass<UDITeardownComponent>())
		if (W->IsGone(Part)) return FBox(ForceInit);
	const FTransform ToHer = C->GetComponentTransform().GetRelativeTransform(T->GetActorTransform());
	return C->CalcBounds(ToHer).GetBox();
}
} // namespace DILoadSpaceDetail
using namespace DILoadSpaceDetail;

void FDILoadSpace::Of(ADITruck* T, TArray<FDILoadSpace>& Out, bool bShutToo)
{
	if (!IsValid(T) || !T->Sim() || T->IsOver()) return;
	// The box trailer: its floor while a rear door is open, nothing on its roof (the person, 0.11.0: "when I
	// try to put things in the trailer they fall through the floor - this should be a place where I put
	// stuff - any movable stuff").
	if (T->IsTrailer())
	{
		const UDITrailerComponent* Tr = UDITrailerComponent::Of(T);
		if (!Tr || !Tr->DoorsOpen()) return;
	}
	UDICargoSubsystem* Sub = UDICargoSubsystem::Get(T);
	if (!Sub) return;
	const DeadIronSim::V3 Com = T->Sim()->Kit().Com;
	// Her load floor (as the cargo's packing has it: Cargo/).
	if (const FDICargoFloor* F = Sub->FloorOf(T->Kind))
	{
		const FVector A = DITruckFrame::ToUnreal(DeadIronSim::V3(-F->F.X, F->F.Y, F->F.Z0) - Com);
		const FVector B = DITruckFrame::ToUnreal(DeadIronSim::V3(F->F.X, F->F.Y, F->F.Z1) - Com);
		FDILoadSpace S;
		S.Truck = T;
		S.bRoof = false;
		S.Rect = {FMath::Min(A.X, B.X), FMath::Max(A.X, B.X), FMath::Min(A.Y, B.Y), FMath::Max(A.Y, B.Y), A.Z};
		S.Word = Sub->WordOf(T->Kind);
		Out.Add(S);
	}
	// Her locker bays (the Drover's side lockers, 15 Dec 2026: "open them independently, put stuff in and close
	// them"): each a floor space while its door is open; shut, what is in it stays (Holds).
	const UDITeardownComponent* Td = T->FindComponentByClass<UDITeardownComponent>();
	for (const FDILocker& L : Sub->LockersOf(T->Kind))
	{
		if (!bShutToo && (!Td || !Td->IsOpen(L.Door))) continue;
		const FVector A = DITruckFrame::ToUnreal(DeadIronSim::V3(L.X0, L.Y, L.Z0) - Com);
		const FVector B = DITruckFrame::ToUnreal(DeadIronSim::V3(L.X1, L.Y, L.Z1) - Com);
		FDILoadSpace S;
		S.Truck = T;
		S.bRoof = false;
		S.Rect = {FMath::Min(A.X, B.X), FMath::Max(A.X, B.X), FMath::Min(A.Y, B.Y), FMath::Max(A.Y, B.Y), A.Z};
		S.Word = L.Word;
		Out.Add(S);
	}
	// Her roof: her roof rack's top if one is fitted, else her roof's own (its model: a raised roof is higher),
	// else her JSON's. None if her roof is off.
	if (const FDIRoofLoad* R = T->IsTrailer() ? nullptr : Sub->RoofOf(T->Kind))
	{
		FDILoadSpace S;
		S.Truck = T;
		S.bRoof = true;
		S.Word = R->Word;
		const FVector A = DITruckFrame::ToUnreal(DeadIronSim::V3(-R->X, R->Y, R->Z0) - Com);
		const FVector B = DITruckFrame::ToUnreal(DeadIronSim::V3(R->X, R->Y, R->Z1) - Com);
		S.Rect = {FMath::Min(A.X, B.X), FMath::Max(A.X, B.X), FMath::Min(A.Y, B.Y), FMath::Max(A.Y, B.Y), A.Z};
		const bool bModel = T->ModelParts() > 0;
		const FBox Rack = PartBox(T, TEXT("upg_roofRack"));
		const FBox Roof = PartBox(T, TEXT("roof"));
		const FBox& Use = Rack.IsValid ? Rack : Roof;
		if (bModel && T->PartMesh(TEXT("roof")) && !Roof.IsValid) return;   // (her roof is off)
		if (Use.IsValid && Use.GetSize().X > 2.0 * RoofIn + 30.0 && Use.GetSize().Y > 2.0 * RoofIn + 30.0)
		{
			S.Rect = {Use.Min.X + RoofIn, Use.Max.X - RoofIn, Use.Min.Y + RoofIn, Use.Max.Y - RoofIn, Use.Max.Z};
			if (Rack.IsValid) S.Word = TEXT("her roof rack");
		}
		Out.Add(S);
	}
}

void FDILoadSpace::Near(const UObject* Ctx, const FVector& Where, float Within, TArray<FDILoadSpace>& Out)
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(Ctx);
	if (!Trucks) return;
	for (ADITruck* T : Trucks->All())
		if (IsValid(T) && FVector::Dist(T->GetActorLocation(), Where) <= Within) Of(T, Out);
}

bool FDILoadSpace::Find(ADITruck* T, bool bWantRoof, FDILoadSpace& Out)
{
	TArray<FDILoadSpace> All;
	Of(T, All);
	for (const FDILoadSpace& S : All)
		if (S.bRoof == bWantRoof)
		{
			Out = S;
			return true;
		}
	return false;
}

FVector FDILoadSpace::FootOf(const AActor* A)
{
	if (!A) return FVector::ZeroVector;
	const FBox B = A->GetComponentsBoundingBox(false);
	return B.IsValid ? FVector(B.GetCenter().X, B.GetCenter().Y, B.Min.Z) : A->GetActorLocation();
}

bool FDILoadSpace::Holds(ADITruck* T, const AActor* A)
{
	if (!IsValid(T) || !A) return false;
	TArray<FDILoadSpace> All;
	Of(T, All, true);
	const FVector Foot = FootOf(A);
	for (const FDILoadSpace& S : All)
	{
		const FVector L = S.Frame().InverseTransformPosition(Foot);
		if (DeadIronGear::OnRect(S.Rect, L.X, L.Y, L.Z, 10.0, 60.0)) return true;
	}
	return false;
}

bool FDILoadSpace::At(const UObject* Ctx, const FVector& Foot, FDILoadSpace& Out)
{
	TArray<FDILoadSpace> All;
	Near(Ctx, Foot, 1500.f, All);
	double Best = 1e18;
	for (const FDILoadSpace& S : All)
	{
		const FVector L = S.Frame().InverseTransformPosition(Foot);
		if (!DeadIronGear::OnRect(S.Rect, L.X, L.Y, L.Z, 20.0, 30.0)) continue;
		const double D = FMath::Abs(L.Z - S.Rect.Z);
		if (D >= Best) continue;
		Best = D;
		Out = S;
	}
	return Best < 1e17;
}

FTransform FDILoadSpace::Frame() const
{
	const ADITruck* T = Truck.Get();
	return T ? T->GetActorTransform() : FTransform::Identity;
}

FVector FDILoadSpace::ToWorld(double X, double Y) const { return Frame().TransformPosition(FVector(X, Y, Rect.Z)); }

bool FDILoadSpace::CanReach(const APawn* Who, FString& Why, float Slack) const
{
	const ADITruck* T = Truck.Get();
	if (!T || !Who) return false;
	const FVector Me = Frame().InverseTransformPosition(Who->GetActorLocation());
	const double Across = DeadIronGear::DistToRect(Rect, Me.X, Me.Y);
	if (!bRoof)
	{
		if (DeadIronGear::CanReachFloor(Across - Slack)) return true;
		Why = FString::Printf(TEXT("Go up to her to put it %s"), *OnWords());
		return false;
	}
	// Her roof: stood up on her (bonnet, rear step, a wheel), or the ladder stood by her and you by it.
	const double Feet = Who->GetActorLocation().Z - Who->GetSimpleCollisionHalfHeight();
	const double Top = ToWorld(0.5 * (Rect.X0 + Rect.X1), 0.5 * (Rect.Y0 + Rect.Y1)).Z;
	bool bLadder = false;
	if (const UDIGearSubsystem* G = UDIGearSubsystem::Get(Who))
		for (AActor* A : G->All())
		{
			const DeadIronGear::Kind* K = G->KindOf(A);
			if (!K || K->Prop != LadderProp || G->HolderOf(A)) continue;
			const FVector L = Frame().InverseTransformPosition(A->GetActorLocation());
			if (FVector::Dist2D(A->GetActorLocation(), Who->GetActorLocation()) <= DeadIronGear::LadderNear + Slack
				&& DeadIronGear::DistToRect(Rect, L.X, L.Y) <= DeadIronGear::LadderToHer + Slack)
				bLadder = true;
		}
	if (Across <= DeadIronGear::FloorReach + 30.0 + Slack && DeadIronGear::CanReachRoof(Top - Feet - Slack, bLadder)) return true;
	Why = Across > DeadIronGear::FloorReach + 30.0 + Slack
		? FString::Printf(TEXT("Go up to her to put it %s"), *OnWords())
		: FString::Printf(TEXT("Climb up to reach %s: stand on her bonnet, her rear step or a wheel (%s climbs), or stand the ladder by her"), *Word,
			  *FDIPrompts::Key(EDIKey::Jump));
	return false;
}

FString FDILoadSpace::OnWords() const { return (Word.StartsWith(TEXT("the trailer")) || Word.EndsWith(TEXT("locker")) ? TEXT("in ") : TEXT("on ")) + Word; }

ADITruck* FDILoadSpace::RidesOn(const AActor* A)
{
	if (!A) return nullptr;
	for (const AActor* P = A->GetAttachParentActor(); P; P = P->GetAttachParentActor())
		if (ADITruck* T = Cast<ADITruck>(const_cast<AActor*>(P))) return T;
	if (const ADIKitItem* I = Cast<ADIKitItem>(A))
		if (ADITruck* T = Cast<ADITruck>(I->FittedTo())) return T;
	if (const ADILoosePart* L = Cast<ADILoosePart>(A))
		if (ADITruck* T = Cast<ADITruck>(L->StowedOn())) return T;
	if (const UDIGearSubsystem* G = UDIGearSubsystem::Get(A))
		if (ADITruck* T = Cast<ADITruck>(G->TruckOf(A))) return T;
	// Loose on a Chaos truck (Docs/Cargo.md "Loose on her"): a body lying on one of her spaces.
	if (const UPrimitiveComponent* B = Cast<UPrimitiveComponent>(A->GetRootComponent()))
		if (B->IsSimulatingPhysics())
			if (UDITruckSubsystem* Ts = UDITruckSubsystem::Get(A))
				for (ADITruck* T : Ts->All())
					if (IsValid(T) && T != A && T->UsesPhysicsBody() && FVector::DistSquared(T->GetActorLocation(), A->GetActorLocation()) < FMath::Square(1500.0) && Holds(T, A))
						return T;
	return nullptr;
}

bool FDILoadSpace::LookThrough(const UWorld* World, const FVector& From, const FVector& To, ECollisionChannel Channel, const FCollisionQueryParams& Q, FHitResult& Hit)
{
	if (!World || !World->LineTraceSingleByChannel(Hit, From, To, Channel, Q)) return false;
	ADITruck* T = Cast<ADITruck>(Hit.GetActor());
	if (!T) return true;
	// Her body's box: a thing riding on her, behind it along the look, is what is seen.
	FCollisionQueryParams Past(Q);
	Past.AddIgnoredActor(T);
	FHitResult Behind;
	if (World->LineTraceSingleByChannel(Behind, From, To, Channel, Past) && RidesOn(Behind.GetActor()) == T) Hit = Behind;
	return true;
}
