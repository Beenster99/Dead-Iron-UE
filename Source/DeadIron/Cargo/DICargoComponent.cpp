#include "Cargo/DICargoComponent.h"

#include "Cargo/DICargoSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Kit/DIKitItem.h"
#include "Net/UnrealNetwork.h"
#include "Trailer/DITrailerComponent.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopHands.h"

namespace DICargoComponentDetail
{
// A part's mesh sits on its truck turned half round about her up (Vehicle/DITruck.cpp HalfRound).
const FQuat HalfRound(FVector::UpVector, UE_PI);

// An actor's footprint on her floor (her design frame, m): its bounds turned into her frame.
DeadIronCargo::Room RoomOf(const AActor* Truck, const AActor* A, const DeadIronSim::V3& Com)
{
	const FBox B = A->CalculateComponentsBoundingBoxInLocalSpace(true);
	const FTransform Rel = A->GetActorTransform().GetRelativeTransform(Truck->GetActorTransform());
	const FVector Mid = Rel.TransformPosition(B.GetCenter());
	const FVector Ext = B.GetExtent();
	const FVector H = Rel.TransformVectorNoScale(FVector(Ext.X, 0, 0)).GetAbs() + Rel.TransformVectorNoScale(FVector(0, Ext.Y, 0)).GetAbs() +
					  Rel.TransformVectorNoScale(FVector(0, 0, Ext.Z)).GetAbs();
	const DeadIronSim::V3 Lo = DITruckFrame::FromUnreal(Mid - H) + Com, Hi = DITruckFrame::FromUnreal(Mid + H) + Com;
	return {FMath::Min(Lo.x, Hi.x), FMath::Max(Lo.x, Hi.x), FMath::Min(Lo.z, Hi.z), FMath::Max(Lo.z, Hi.z)};
}
} // namespace DICargoComponentDetail

UDICargoComponent::UDICargoComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.1f;
	SetIsReplicatedByDefault(true);
}

UDICargoComponent* UDICargoComponent::Of(const AActor* Truck) { return Truck ? Truck->FindComponentByClass<UDICargoComponent>() : nullptr; }

void UDICargoComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDICargoComponent, Loaded);
}

ADITruck* UDICargoComponent::Truck() const { return Cast<ADITruck>(GetOwner()); }

const FDICargoFloor* UDICargoComponent::Floor() const
{
	const ADITruck* T = Truck();
	UDICargoSubsystem* S = UDICargoSubsystem::Get(this);
	return T && S ? S->FloorOf(T->Kind) : nullptr;
}

float UDICargoComponent::PartsKg() const
{
	float Kg = 0.f;
	for (const ADILoosePart* L : Loaded)
		if (IsValid(L)) Kg += L->Mass();
	return Kg;
}

bool UDICargoComponent::Open() const
{
	const ADITruck* T = Truck();
	if (const UDITrailerComponent* Tr = T && T->IsTrailer() ? UDITrailerComponent::Of(T) : nullptr) return Tr->DoorsOpen();
	return true;
}

FString UDICargoComponent::FloorWord() const
{
	const ADITruck* T = Truck();
	UDICargoSubsystem* S = UDICargoSubsystem::Get(this);
	return T && S ? S->WordOf(T->Kind) : FString(TEXT("her bed"));
}

FVector UDICargoComponent::LoadPoint(const FVector& From, double& Dist) const
{
	Dist = 1e18;
	ADITruck* T = Truck();
	const FDICargoFloor* F = Floor();
	if (!T || !F || !T->Sim()) return FVector::ZeroVector;
	// The trailer: only at her doors.
	if (const UDITrailerComponent* Tr = T->IsTrailer() ? UDITrailerComponent::Of(T) : nullptr)
	{
		const FVector D = Tr->DoorsAt();
		Dist = FVector::Dist2D(From, D);
		return D;
	}
	// A bed or a deck: the nearest point of her floor's outline, from anywhere round it.
	const DeadIronSim::V3 Com = T->Sim()->Kit().Com;
	const DeadIronSim::V3 P = DITruckFrame::FromUnreal(T->GetActorTransform().InverseTransformPosition(From)) + Com;
	const double X = FMath::Clamp(P.x, -F->F.X, F->F.X), Z = FMath::Clamp(P.z, F->F.Z0, F->F.Z1);
	const FVector At = T->GetActorTransform().TransformPosition(DITruckFrame::ToUnreal(DeadIronSim::V3(X, F->F.Y, Z) - Com));
	Dist = FVector::Dist2D(From, At);
	return At;
}

bool UDICargoComponent::LyingShape(const ADILoosePart* L, DeadIronCargo::Shape& Out, FQuat& OutLie, FVector& OutMid) const
{
	const UStaticMeshComponent* M = L ? L->MeshComponent() : nullptr;
	const UStaticMesh* SM = M ? M->GetStaticMesh() : nullptr;
	UDICargoSubsystem* Sub = UDICargoSubsystem::Get(this);
	if (!SM || !Sub) return false;
	const FBox B = SM->GetBoundingBox();
	const FVector Ext = B.GetExtent();
	OutMid = B.GetCenter();
	// As it sits on a truck, or turned on its side either way: the one that lies thinnest way up (a wheel
	// flat, a door on its face). A part lifted by its eye (an engine, a gearbox) stands on its foot.
	const DeadIronWorkshop::Register* Reg = DIPartShapes::RegisterOf(L->Kind());
	const DeadIronWorkshop::Place* P = Reg ? Reg->Find(TCHAR_TO_UTF8(*L->Part().ToString())) : nullptr;
	const FQuat Tries[3] = {DICargoComponentDetail::HalfRound, FQuat(FVector::ForwardVector, UE_HALF_PI) * DICargoComponentDetail::HalfRound,
							FQuat(FVector::RightVector, UE_HALF_PI) * DICargoComponentDetail::HalfRound};
	const int32 N = P && P->bEye ? 1 : 3;
	double Best = 1e18;
	for (int32 i = 0; i < N; i++)
	{
		const FQuat& Q = Tries[i];
		const FVector H = Q.RotateVector(FVector(Ext.X, 0, 0)).GetAbs() + Q.RotateVector(FVector(0, Ext.Y, 0)).GetAbs() + Q.RotateVector(FVector(0, 0, Ext.Z)).GetAbs();
		if (H.Z >= Best - 0.5) continue;
		Best = H.Z;
		OutLie = Q;
		// (Her actor's X is her design x, its Y her design z, its Z up: Vehicle/DITruckFrame.h.)
		Out.HX = FMath::Max(0.02, H.X / 100.0);
		Out.HZ = FMath::Max(0.02, H.Y / 100.0);
		Out.H = FMath::Max(0.02, 2.0 * H.Z / 100.0);
	}
	Out.Nest = DeadIronCargo::NestOf(TCHAR_TO_UTF8(*L->Kind().ToString()), TCHAR_TO_UTF8(*L->Part().ToString()), Sub->Tuning());
	return true;
}

std::vector<DeadIronCargo::Room> UDICargoComponent::FixedRooms() const
{
	std::vector<DeadIronCargo::Room> Out;
	ADITruck* T = Truck();
	const FDICargoFloor* F = Floor();
	if (!T || !F || !T->Sim()) return Out;
	Out = F->Fixed;
	const DeadIronSim::V3 Com = T->Sim()->Kit().Com;
	// Her own load where she carries it (the Ranger's crate and sacks), unless it is off her.
	const UDITeardownComponent* W = T->FindComponentByClass<UDITeardownComponent>();
	if (UStaticMeshComponent* Own = T->PartMesh(TEXT("load")))
		if (Own->IsVisible() && !(W && W->IsGone(TEXT("load"))))
		{
			const FBox B = Own->Bounds.GetBox();
			const DeadIronSim::V3 Lo = DITruckFrame::FromUnreal(T->GetActorTransform().InverseTransformPosition(B.Min)) + Com;
			const DeadIronSim::V3 Hi = DITruckFrame::FromUnreal(T->GetActorTransform().InverseTransformPosition(B.Max)) + Com;
			Out.push_back({FMath::Min(Lo.x, Hi.x), FMath::Max(Lo.x, Hi.x), FMath::Min(Lo.z, Hi.z), FMath::Max(Lo.z, Hi.z)});
		}
	// The kit fitted to her (the trailer's load, a truck's kit at its mounts) that stands on her floor.
	for (TActorIterator<ADIKitItem> It(GetWorld()); It; ++It)
	{
		const ADIKitItem* I = *It;
		if (!IsValid(I) || I->FittedTo() != T) continue;
		const double Y = DITruckFrame::FromUnreal(T->GetActorTransform().InverseTransformPosition(I->GetActorLocation())).y + Com.y;
		if (Y < F->F.Y - 0.1 || Y > F->F.Y + 1.0) continue;
		const DeadIronCargo::Room R = DICargoComponentDetail::RoomOf(T, I, Com);
		if (R.X1 < -F->F.X || R.X0 > F->F.X || R.Z1 < F->F.Z0 || R.Z0 > F->F.Z1) continue;
		Out.push_back(R);
	}
	// (Vehicle upgrades V5) The room her fittings take on her floor (a parts store's racks, a fit-out's bench).
	if (const UDIVehicleUpgradeSubsystem* U = UDIVehicleUpgradeSubsystem::Get(this))
		for (const std::array<double, 4>& R : U->FloorTakes(T)) Out.push_back({R[0], R[1], R[2], R[3]});
	return Out;
}

FTransform UDICargoComponent::WorldOf(const DeadIronCargo::Laid& At, const FQuat& Lie, const FVector& Mid) const
{
	ADITruck* T = Truck();
	const FDICargoFloor* F = Floor();
	if (!T || !F || !T->Sim()) return FTransform::Identity;
	const DeadIronSim::V3 Com = T->Sim()->Kit().Com;
	const FVector Centre = DITruckFrame::ToUnreal(DeadIronSim::V3(At.X, F->F.Y + At.Lift + At.S.H * 0.5 + 0.005, At.Z) - Com);
	const FQuat Rot = FQuat(FVector::UpVector, -At.Yaw) * Lie;
	const FTransform Rel(Rot, Centre - Rot.RotateVector(Mid));
	return Rel * T->GetActorTransform();
}

FString UDICargoComponent::HostStow(APawn* Who, const FVector* Near)
{
	ADITruck* T = Truck();
	const FDICargoFloor* F = Floor();
	UDICargoSubsystem* Sub = UDICargoSubsystem::Get(this);
	UDIWorkshopHands* W = Who ? Who->FindComponentByClass<UDIWorkshopHands>() : nullptr;
	ADILoosePart* L = W ? W->Carrying() : nullptr;
	if (GetOwnerRole() != ROLE_Authority || !T || !F || !Sub || !T->Sim()) return TEXT("");
	if (!L) return TEXT("Nothing in your hands to put in");
	if (!Open()) return TEXT("Her rear doors are shut");
	if (const UDITrailerComponent* Tr = T->IsTrailer() ? UDITrailerComponent::Of(T) : nullptr)
		if (Tr->LoadKg() + PartsKg() + L->Mass() > UDITrailerComponent::MostKg)
			return FString::Printf(TEXT("She is full: %.0f kg in her already"), Tr->LoadKg() + PartsKg());
	DeadIronCargo::Shape S;
	FQuat Lie;
	FVector Mid;
	if (!LyingShape(L, S, Lie, Mid)) return TEXT("That won't go in");
	// Asked for where you stand, brought onto her floor.
	const DeadIronSim::V3 Com = T->Sim()->Kit().Com;
	const DeadIronSim::V3 P = DITruckFrame::FromUnreal(T->GetActorTransform().InverseTransformPosition(Near ? *Near : Who->GetActorLocation())) + Com;
	// (A tilt or a body over her bed holds a load in higher: Vehicle upgrades V5.)
	DeadIronCargo::Floor Fl = F->F;
	if (const UDIVehicleUpgradeSubsystem* U = UDIVehicleUpgradeSubsystem::Get(this)) Fl.High = U->FloorHigh(T);
	const std::optional<DeadIronCargo::Spot> At = DeadIronCargo::RoomFor(Fl, FixedRooms(), Lies, S, P.x, P.z, 0.0, Sub->Tuning());
	if (!At) return FString::Printf(TEXT("No room for the %s in %s"), *L->Label().ToLower(), *FloorWord());
	const DeadIronCargo::Laid Put{TCHAR_TO_UTF8(*L->GetName()), S, At->X, At->Z, At->Yaw, At->Lift, L->Mass()};
	W->HostHandOver();
	L->HostStow(T, WorldOf(Put, Lie, Mid));
	Loaded.Add(L);
	Lies.push_back(Put);
	LieOf.push_back(Lie);
	MidOf.push_back(Mid);
	// Its weight on the truck at once, not on the next tick (a trailer's own tick writes its weight).
	HostWriteWeight();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] cargo: %s put the %s in %s's %s at (%.2f, %.2f) up %.2f m"), *Who->GetName(), *L->Label(), *T->GetName(), *FloorWord(),
		   At->X, At->Z, At->Lift);
	return TEXT("");
}

void UDICargoComponent::Weigh(double& Kg, DeadIronSim::V3& Moment) const
{
	const FDICargoFloor* F = Floor();
	if (!F) return;
	const DeadIronCargo::Weight Wt = DeadIronCargo::Weigh(F->F, Lies);
	Kg += Wt.Kg;
	Moment = Moment + DeadIronSim::V3(Wt.X, Wt.Y, Wt.Z) * Wt.Kg;
}

void UDICargoComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetOwnerRole() == ROLE_Authority) HostTick();
}

void UDICargoComponent::HostTick()
{
	ADITruck* T = Truck();
	UDICargoSubsystem* Sub = UDICargoSubsystem::Get(this);
	if (!T || !Sub) return;
	// Whatever is no longer on her (picked up, hooked, gone) is off her floor.
	bool bLess = false;
	for (int32 i = Loaded.Num() - 1; i >= 0; i--)
	{
		const ADILoosePart* L = Loaded[i];
		if (IsValid(L) && L->StowedOn() == T && size_t(i) < Lies.size()) continue;
		Loaded.RemoveAt(i);
		if (size_t(i) < Lies.size())
		{
			Lies.erase(Lies.begin() + i);
			LieOf.erase(LieOf.begin() + i);
			MidOf.erase(MidOf.begin() + i);
		}
		bLess = true;
	}
	// What was on it comes down.
	if (bLess && DeadIronCargo::Settle(Lies, Sub->Tuning()))
		for (int32 i = 0; i < Loaded.Num(); i++)
		{
			ADILoosePart* L = Loaded[i];
			const FTransform At = WorldOf(Lies[size_t(i)], LieOf[size_t(i)], MidOf[size_t(i)]);
			if (!L->GetActorLocation().Equals(At.GetLocation(), 0.5)) L->SetActorTransform(At);
		}
	// Their weight on her where they lie (a trailer's: UDITrailerComponent adds her kit and writes it).
	HostWriteWeight();
}

void UDICargoComponent::HostWriteWeight()
{
	ADITruck* T = Truck();
	if (!T || T->IsTrailer()) return;
	DeadIronSim::TruckState* S = T->SimState();
	if (!S) return;
	double Kg = 0;
	DeadIronSim::V3 Moment(0, 0, 0);
	Weigh(Kg, Moment);
	S->Cargo = Kg;
	if (Kg > 0) S->CargoAt = Moment * (1.0 / Kg);
}
