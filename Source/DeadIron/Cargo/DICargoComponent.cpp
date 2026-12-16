#include "Cargo/DICargoComponent.h"

#include "Cargo/DICargoSubsystem.h"
#include "Cargo/DIStrapLook.h"
#include "Gear/DILoadSpace.h"
#include "Kit/DIKitComponent.h"
#include "Physics/DIPhysics.h"
#include "Physics/PhysicsData.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "PhysicsEngine/BodySetup.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Kit/DIKitItem.h"
#include "Net/UnrealNetwork.h"
#include "Trailer/DITrailerComponent.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckPhysics.h"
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

const FName UDICargoComponent::StrapKind(TEXT("ratchetStrap"));

UDICargoComponent::UDICargoComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (Every frame, after physics: the straps are drawn where the loads are now. The host's packing and
	// weighing still run ten times a second: HostAgo.)
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

UDICargoComponent* UDICargoComponent::Of(const AActor* Truck) { return Truck ? Truck->FindComponentByClass<UDICargoComponent>() : nullptr; }

void UDICargoComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDICargoComponent, Loaded);
	DOREPLIFETIME(UDICargoComponent, StrapList);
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
		// (Fitted to her, or lying loose on her floor: Chaos trucks, Gear/DICarryHands.)
		if (!IsValid(I) || (I->FittedTo() != T && !(I->FittedTo() == nullptr && !I->GetAttachParentActor() && FDILoadSpace::Holds(T, I)))) continue;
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
	UDIWorkshopHands* W = Who ? Who->FindComponentByClass<UDIWorkshopHands>() : nullptr;
	ADILoosePart* L = W ? W->Carrying() : nullptr;
	if (GetOwnerRole() != ROLE_Authority || !T) return TEXT("");
	if (!L) return TEXT("Nothing in your hands to put in");
	FString Why = Check(L);
	if (!Why.IsEmpty()) return Why;
	return HostLoad(L, Near ? *Near : Who->GetActorLocation(), *Who->GetName(), W);
}

FString UDICargoComponent::Check(const ADILoosePart* L) const
{
	ADITruck* T = Truck();
	if (!T || !L) return TEXT("That won't go in");
	if (!Open()) return TEXT("Her rear doors are shut");
	if (const UDITrailerComponent* Tr = T->IsTrailer() ? UDITrailerComponent::Of(T) : nullptr)
		if (Tr->LoadKg() + PartsKg() + L->Mass() > UDITrailerComponent::MostKg)
			return FString::Printf(TEXT("She is full: %.0f kg in her already"), Tr->LoadKg() + PartsKg());
	return TEXT("");
}

FString UDICargoComponent::HostLoad(ADILoosePart* L, const FVector& Near, const TCHAR* By, UDIWorkshopHands* From)
{
	ADITruck* T = Truck();
	const FDICargoFloor* F = Floor();
	UDICargoSubsystem* Sub = UDICargoSubsystem::Get(this);
	if (GetOwnerRole() != ROLE_Authority || !T || !F || !Sub || !T->Sim() || !L) return TEXT("That won't go in");
	DeadIronCargo::Shape S;
	FQuat Lie;
	FVector Mid;
	if (!LyingShape(L, S, Lie, Mid)) return TEXT("That won't go in");
	// Asked for where you stand, brought onto her floor.
	const DeadIronSim::V3 Com = T->Sim()->Kit().Com;
	const DeadIronSim::V3 P = DITruckFrame::FromUnreal(T->GetActorTransform().InverseTransformPosition(Near)) + Com;
	// (A tilt or a body over her bed holds a load in higher: Vehicle upgrades V5.)
	DeadIronCargo::Floor Fl = F->F;
	if (const UDIVehicleUpgradeSubsystem* U = UDIVehicleUpgradeSubsystem::Get(this)) Fl.High = U->FloorHigh(T);
	// Loose on a Chaos truck, a shell lies on her floor beside its family where there is room rather than in it (a
	// stack of loose panels slides as one, and a strap over one holds only that one).
	// Loose, it lies clear of her sides and tailgate too (a few cm in from her floor's edges): fitted, a part may
	// hang a little over them, but a Chaos body laid into her bed's sides is thrown out of them (PR 567, 9 Dec:
	// a door laid 3 cm into her left side flew over her cab).
	DeadIronCargo::Tuning Clear = Sub->Tuning();
	Clear.Overhang = -0.04;
	Clear.Tail = -0.04;
	// (And one shell on another lies on it, not sunk into it: nested, a Chaos body starts inside the one under.)
	Clear.Nest = 1.02;
	std::optional<DeadIronCargo::Spot> At;
	if (T->UsesPhysicsBody())
	{
		DeadIronCargo::Shape Flat = S;
		Flat.Nest.clear();
		At = DeadIronCargo::RoomFor(Fl, FixedRooms(), Lies, Flat, P.x, P.z, 0.0, Clear);
		if (At && At->Lift > 0.01 && !S.Nest.empty()) At.reset();
		if (!At && !S.Nest.empty()) At = DeadIronCargo::RoomFor(Fl, FixedRooms(), Lies, S, P.x, P.z, 0.0, Clear);
	}
	if (!At) At = DeadIronCargo::RoomFor(Fl, FixedRooms(), Lies, S, P.x, P.z, 0.0, Sub->Tuning());
	if (!At) return FString::Printf(TEXT("No room for the %s in %s"), *L->Label().ToLower(), *FloorWord());
	const DeadIronCargo::Laid Put{TCHAR_TO_UTF8(*L->GetName()), S, At->X, At->Z, At->Yaw, At->Lift, L->Mass()};
	if (From) From->HostHandOver();
	// On a Chaos truck it lies loose on her bed (it slides, and falls off unless strapped); else fitted still.
	if (T->UsesPhysicsBody())
	{
		const FTransform Want = WorldOf(Put, Lie, Mid);
		L->HostStowLoose(T, Want);
		// (Where its middle is meant to be and where its box's middle is, in her frame: a load that ends up
		// elsewhere says whether it was put there or thrown there.)
		const FTransform Her = T->GetActorTransform();
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] cargo: %s laid loose: its middle meant at %s, its box's at %s (her frame, cm)"), *L->Label(),
			   *Her.InverseTransformPosition(Want.TransformPosition(Mid)).ToCompactString(), *Her.InverseTransformPosition(L->GetComponentsBoundingBox(false).GetCenter()).ToCompactString());
		// (What its collision starts inside, if anything: Chaos throws a body out of what it starts in.)
		if (UStaticMeshComponent* M = L->MeshComponent())
		{
			TArray<FOverlapResult> Hits;
			FComponentQueryParams Q(SCENE_QUERY_STAT(DICargoLaidIn), L);
			GetWorld()->ComponentOverlapMulti(Hits, M, M->GetComponentLocation(), M->GetComponentQuat(), Q, FCollisionObjectQueryParams(FCollisionObjectQueryParams::InitType::AllObjects));
			FString In;
			for (const FOverlapResult& H : Hits)
				if (H.GetComponent()) In += FString::Printf(TEXT(" %s.%s"), *GetNameSafe(H.GetActor()), *H.GetComponent()->GetName());
			const FBox Agg = M->GetBodySetup() ? M->GetBodySetup()->AggGeom.CalcAABB(FTransform::Identity) : FBox(ForceInit);
			const FBox Box = M->GetStaticMesh() ? M->GetStaticMesh()->GetBoundingBox() : FBox(ForceInit);
			UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] cargo: %s's collision %s, its mesh %s; laid inside:%s"), *L->Label(), *Agg.ToString(), *Box.ToString(), In.IsEmpty() ? TEXT(" nothing") : *In);
		}
	}
	else L->HostStow(T, WorldOf(Put, Lie, Mid));
	Loaded.Add(L);
	Lies.push_back(Put);
	LieOf.push_back(Lie);
	MidOf.push_back(Mid);
	// Its weight on the truck at once, not on the next tick (a trailer's own tick writes its weight).
	HostWriteWeight();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] cargo: %s put the %s in %s's %s at (%.2f, %.2f) up %.2f m%s"), By, *L->Label(), *T->GetName(), *FloorWord(),
		   At->X, At->Z, At->Lift, L->LooseOnLoad() ? TEXT(", loose") : TEXT(""));
	return TEXT("");
}

void UDICargoComponent::Weigh(double& Kg, DeadIronSim::V3& Moment) const
{
	const FDICargoFloor* F = Floor();
	if (!F) return;
	// (Loose on her, a part's weight is on her through Chaos.)
	std::vector<DeadIronCargo::Laid> Held;
	for (int32 i = 0; i < Loaded.Num() && size_t(i) < Lies.size(); i++)
		if (!(IsValid(Loaded[i]) && Loaded[i]->LooseOnLoad())) Held.push_back(Lies[size_t(i)]);
	const DeadIronCargo::Weight Wt = DeadIronCargo::Weigh(F->F, Held);
	Kg += Wt.Kg;
	Moment = Moment + DeadIronSim::V3(Wt.X, Wt.Y, Wt.Z) * Wt.Kg;
}

void UDICargoComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	TickStraps();
	if (GetOwnerRole() != ROLE_Authority) return;
	HostAgo += DeltaTime;
	if (HostAgo < 0.1f) return;
	const float Dt = HostAgo;
	HostAgo = 0.f;
	// Loose on her: slid off her floor for half a second, it is off her. Where it lies now is where the packing
	// has it (so the next part put in goes round it).
	ADITruck* T = Truck();
	const FDICargoFloor* F = Floor();
	for (int32 i = 0; T && i < Loaded.Num(); i++)
	{
		ADILoosePart* L = Loaded[i];
		if (!IsValid(L) || !L->LooseOnLoad() || L->StowedOn() != T) continue;
		float& Off = OffFor.FindOrAdd(L->GetFName());
		Off = OnFloor(L, i) || FDILoadSpace::Holds(T, L) ? 0.f : Off + Dt;
		if (Off > 0.5f)
		{
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] cargo: the %s slid off %s's %s"), *L->Label(), *T->GetName(), *FloorWord());
			OffFor.Remove(L->GetFName());
			L->HostOffLoad();
			continue;
		}
		if (F && T->Sim() && size_t(i) < Lies.size() && size_t(i) < MidOf.size())
		{
			const FVector Centre = T->GetActorTransform().InverseTransformPosition(L->GetActorTransform().TransformPosition(MidOf[size_t(i)]));
			const DeadIronSim::V3 D = DITruckFrame::FromUnreal(Centre) + T->Sim()->Kit().Com;
			Lies[size_t(i)].X = D.x;
			Lies[size_t(i)].Z = D.z;
		}
	}
	HostTick();
}

bool UDICargoComponent::OnFloor(const ADILoosePart* L, int32 i) const
{
	// Over her own load floor (the one it was packed on), its middle a little above it: still on her.
	ADITruck* T = Truck();
	const FDICargoFloor* F = Floor();
	if (!T || !F || !T->Sim() || !L || size_t(i) >= MidOf.size()) return false;
	const FVector Centre = T->GetActorTransform().InverseTransformPosition(L->GetActorTransform().TransformPosition(MidOf[size_t(i)]));
	const DeadIronSim::V3 D = DITruckFrame::FromUnreal(Centre) + T->Sim()->Kit().Com;
	const DeadIronCargo::Floor& Fl = F->F;
	return FMath::Abs(D.x) <= Fl.X + 0.1 && D.z >= Fl.Z0 - 0.1 && D.z <= Fl.Z1 + 0.1 && D.y >= Fl.Y - 0.1 && D.y <= Fl.Y + 1.5;
}

// ---- ratchet straps ----

UPrimitiveComponent* UDICargoComponent::BodyOf(const AActor* Thing)
{
	if (!Thing) return nullptr;
	if (UPrimitiveComponent* P = Cast<UPrimitiveComponent>(Thing->GetRootComponent())) return P;
	return Thing->FindComponentByClass<UStaticMeshComponent>();
}

bool UDICargoComponent::IsStrapped(const AActor* Thing) const
{
	for (const FDICargoStrap& S : StrapList)
		if (S.Thing == Thing) return true;
	return false;
}

bool UDICargoComponent::CanStrap(const AActor* Thing) const
{
	ADITruck* T = Truck();
	const UPrimitiveComponent* B = BodyOf(Thing);
	if (!T || !B || !Thing || Thing == T || IsStrapped(Thing) || !T->UsesPhysicsBody()) return false;
	// (Loose on her: a Chaos body on one of her spaces. On a guest the shed's equipment riding on her is put
	// where the host has it, not simulated: the host decides.)
	if (GetOwnerRole() == ROLE_Authority && !B->IsSimulatingPhysics()) return false;
	return FDILoadSpace::Holds(T, Thing);
}

const UDIStrapLook* UDICargoComponent::StrapLook(const AActor* Thing) const
{
	const FStrapNow* N = StrapsNow.Find(const_cast<AActor*>(Thing));
	return N ? N->Look.Get() : nullptr;
}

UPhysicsConstraintComponent* UDICargoComponent::StrapJoint(const AActor* Thing) const
{
	const FStrapNow* N = StrapsNow.Find(const_cast<AActor*>(Thing));
	return N ? N->Joint.Get() : nullptr;
}

FString UDICargoComponent::HostStrap(APawn* Who, AActor* Thing)
{
	ADITruck* T = Truck();
	UDIKitComponent* K = UDIKitComponent::Of(Who);
	if (GetOwnerRole() != ROLE_Authority || !T || !K || !Thing) return TEXT("");
	if (IsStrapped(Thing)) return TEXT("It's strapped down already");
	if (!CanStrap(Thing)) return TEXT("Only something loose on a truck's bed or roof can be strapped down");
	if (FVector::Dist(Who->GetActorLocation(), Thing->GetActorLocation()) > 400.f) return TEXT("Too far away to strap it");
	if (!K->HostUsePacked(StrapKind)) return TEXT("You need a ratchet strap (the Shed Shop sells them)");
	FDICargoStrap S;
	S.Thing = Thing;
	StrapList.Add(S);
	TickStraps();   // (joined now, before it can slide)
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] cargo: %s strapped %s down on %s"), *Who->GetName(), *Thing->GetName(), *T->GetName());
	return TEXT("");
}

FString UDICargoComponent::HostUnstrap(APawn* Who, AActor* Thing)
{
	UDIKitComponent* K = UDIKitComponent::Of(Who);
	if (GetOwnerRole() != ROLE_Authority || !K || !Thing) return TEXT("");
	const int32 N = StrapList.RemoveAll([Thing](const FDICargoStrap& S) { return S.Thing == Thing; });
	if (N == 0) return TEXT("It isn't strapped down");
	TickStraps();
	FString Why;
	if (!K->HostAddPacked(StrapKind, &Why))
		ADIKitItem::SpawnKind(GetWorld(), StrapKind, FTransform(Who->GetActorLocation() + Who->GetActorForwardVector() * 40.f - FVector(0, 0, Who->GetSimpleCollisionHalfHeight() - 5.f)));
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] cargo: %s undid the strap on %s"), *Who->GetName(), *Thing->GetName());
	return TEXT("");
}

void UDICargoComponent::TickStraps()
{
	ADITruck* T = Truck();
	const bool bHost = GetOwnerRole() == ROLE_Authority;
	// (Host) a strap over something gone, or taken off her some other way (hooked, carried): it comes off and
	// is put down on her where the load was.
	if (bHost)
		for (int32 i = StrapList.Num() - 1; i >= 0; i--)
		{
			AActor* A = StrapList[i].Thing;
			const UPrimitiveComponent* B = BodyOf(A);
			const bool bGone = !IsValid(A) || A->IsHidden() || !B || (!B->IsSimulatingPhysics() && A->GetAttachParentActor() != nullptr && A->GetAttachParentActor() != T);
			if (!bGone) continue;
			if (IsValid(A)) ADIKitItem::SpawnKind(GetWorld(), StrapKind, FTransform(FDILoadSpace::FootOf(A) + FVector(0, 0, 5)));
			StrapList.RemoveAt(i);
		}
	// Every machine: a joint and a look for each strap, none for a strap no longer there.
	for (auto It = StrapsNow.CreateIterator(); It; ++It)
	{
		const AActor* A = It.Key().Get();
		if (A && IsStrapped(A)) continue;
		if (UPhysicsConstraintComponent* J = It.Value().Joint.Get()) J->DestroyComponent();
		if (UDIStrapLook* L = It.Value().Look.Get()) L->DestroyComponent();
		It.RemoveCurrent();
	}
	AActor* Snapped = nullptr;
	for (const FDICargoStrap& S : StrapList)
	{
		AActor* A = S.Thing;
		if (!IsValid(A) || !T) continue;
		FStrapNow& Now = StrapsNow.FindOrAdd(A);
		UPrimitiveComponent* B = BodyOf(A);
		const bool bJoin = B && B->IsSimulatingPhysics() && T->UsesPhysicsBody();
		UPhysicsConstraintComponent* J = Now.Joint.Get();
		// (Host) its pull held past the strap's breaking load for a tenth of a second (a roll, a crash): it snaps,
		// and is never made again where the load has got to.
		if (bHost && J && !J->IsBroken())
		{
			FVector Lin, Ang;
			J->GetConstraintForce(Lin, Ang);
			const float Kn = float(Lin.Size() / 1.0e5);   // (kg cm/s^2 to kN)
			const DeadIronPhysics::Rope* R = DIPhysics::Rope(StrapKind);
			Now.Peak = FMath::Max(Now.Peak, Kn);
			Now.Over = R && Kn > float(R->BreakKn) ? Now.Over + GetWorld()->GetDeltaSeconds() : 0.f;
			if (Now.Over > 0.1f)
			{
				UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] cargo: the ratchet strap over %s snapped (pulling %.1f kN)"), *GetNameSafe(A), Kn);
				J->BreakConstraint();
				Snapped = A;
				break;
			}
		}
		if (bHost && J && J->IsBroken())
		{
			Snapped = A;
			break;
		}
		if (J && (!bJoin || J->IsBroken()))
		{
			J->DestroyComponent();
			Now.Joint = nullptr;
		}
		else if (!J && bJoin) MakeJoint(A, Now);
		DrawStrap(A, Now);
	}
	if (Snapped)
		for (int32 i = StrapList.Num() - 1; i >= 0; i--)
			if (StrapList[i].Thing == Snapped) StrapList.RemoveAt(i);
}

void UDICargoComponent::MakeJoint(AActor* Thing, FStrapNow& Now)
{
	ADITruck* T = Truck();
	UPrimitiveComponent* B = BodyOf(Thing);
	UPrimitiveComponent* Bed = T ? Cast<UPrimitiveComponent>(T->GetRootComponent()) : nullptr;
	const DeadIronPhysics::Rope* R = DIPhysics::Rope(StrapKind);
	if (!B || !Bed || !R) return;
	UPhysicsConstraintComponent* C = NewObject<UPhysicsConstraintComponent>(T);
	C->SetUsingAbsoluteLocation(true);
	C->SetUsingAbsoluteRotation(true);
	C->SetupAttachment(Bed);
	C->RegisterComponent();
	T->AddInstanceComponent(C);
	C->SetWorldLocationAndRotation(B->Bounds.Origin, T->GetActorQuat());
	// Webbing pulled tight over it: a couple of centimetres and a few degrees of give, the load still resting on
	// her bed (its contacts kept: the joint doesn't switch them off).
	C->SetLinearXLimit(ELinearConstraintMotion::LCM_Limited, 2.f);
	C->SetLinearYLimit(ELinearConstraintMotion::LCM_Limited, 2.f);
	C->SetLinearZLimit(ELinearConstraintMotion::LCM_Limited, 2.f);
	C->SetAngularSwing1Limit(EAngularConstraintMotion::ACM_Limited, 4.f);
	C->SetAngularSwing2Limit(EAngularConstraintMotion::ACM_Limited, 4.f);
	C->SetAngularTwistLimit(EAngularConstraintMotion::ACM_Limited, 4.f);
	C->SetDisableCollision(false);
	// Not Chaos's own breaking: a joint's first solve, or a bump of her suspension, reads one step's spike far over a
	// strap's load with nothing pulling (PR 567: snapped 1.6 s after doing up, the truck at rest). TickStraps snaps
	// it on a pull held past its breaking load instead.
	C->SetLinearBreakable(false, 0.f);
	C->OnConstraintBroken.AddDynamic(this, &UDICargoComponent::OnStrapBroken);
	C->SetConstrainedComponents(B, NAME_None, Bed, NAME_None);
	Now.Joint = C;
}

void UDICargoComponent::OnStrapBroken(int32 ConstraintIndex)
{
	// Snapped (a roll, a crash): the strap is gone, the load loose. (The host says so; the others drop their
	// joint and follow the host's list.)
	if (GetOwnerRole() != ROLE_Authority) return;
	for (int32 i = StrapList.Num() - 1; i >= 0; i--)
	{
		const FStrapNow* N = StrapsNow.Find(StrapList[i].Thing.Get());
		UPhysicsConstraintComponent* J = N ? N->Joint.Get() : nullptr;
		if (!J || !J->IsBroken()) continue;
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] cargo: the ratchet strap over %s snapped"), *GetNameSafe(StrapList[i].Thing));
		StrapList.RemoveAt(i);
	}
}

void UDICargoComponent::DrawStrap(const AActor* Thing, FStrapNow& Now) const
{
	ADITruck* T = Truck();
	const UPrimitiveComponent* B = BodyOf(Thing);
	if (!T || !B) return;
	UDIStrapLook* L = Now.Look.Get();
	if (!L)
	{
		L = NewObject<UDIStrapLook>(T);
		L->RegisterComponent();
		Now.Look = L;
	}
	// Over its box as it lies, in its frame (X across, Y along, Z up): hooked on the rail at the foot of its bed's
	// near side, pulled up to the load's top edge, over, and down to the rail on the far side; the buckle on the
	// near side. (Without its floor's measure: hooked on the floor a hand's width out from the load.)
	const FTransform Her = T->GetActorTransform();
	// (Its mesh's own box, turned as it lies: its world bounds are a box round a box, a lot wider than it is,
	// 9 Dec: a 120 cm door's strap was 220 cm across.)
	const UStaticMeshComponent* SM = Cast<UStaticMeshComponent>(B);
	// (Any other body, a kit item's collision box: its own box at no transform, turned by its own transform. 0.18.0, a
	// strapped water bottle.)
	const FBox W = SM && SM->GetStaticMesh() ? SM->GetStaticMesh()->GetBoundingBox() : B->CalcBounds(FTransform::Identity).GetBox();
	const FTransform WT = B->GetComponentTransform();
	FBox Box(ForceInit);
	for (int32 c = 0; c < 8; c++)
		Box += Her.InverseTransformPosition(WT.TransformPosition(FVector(c & 1 ? W.Max.X : W.Min.X, c & 2 ? W.Max.Y : W.Min.Y, c & 4 ? W.Max.Z : W.Min.Z)));
	const double Y = Box.GetCenter().Y;
	const double Hi = Box.Max.Z + 0.6;
	const double X0 = Box.Min.X, X1 = Box.Max.X;
	double Rail0 = X0 - 12.0, Rail1 = X1 + 12.0, RailZ = Box.Min.Z + 2.0;
	if (const FDICargoFloor* F = Floor())
		if (T->Sim())
		{
			const DeadIronSim::V3 Com = T->Sim()->Kit().Com;
			const DeadIronSim::V3 At = DITruckFrame::FromUnreal(FVector(0.0, Y, 0.0)) + Com;
			const FVector R0 = DITruckFrame::ToUnreal(DeadIronSim::V3(-(F->F.X - 0.02), F->F.Y + 0.02, At.z) - Com);
			const FVector R1 = DITruckFrame::ToUnreal(DeadIronSim::V3(F->F.X - 0.02, F->F.Y + 0.02, At.z) - Com);
			Rail0 = FMath::Min(R0.X, R1.X);
			Rail1 = FMath::Max(R0.X, R1.X);
			RailZ = R0.Z;
			// (A load hanging over her side: hooked just beyond its edge instead.)
			Rail0 = FMath::Min(Rail0, X0 - 3.0);
			Rail1 = FMath::Max(Rail1, X1 + 3.0);
		}
	// Her bed's sides, where it has them: hooked over the top rail of each, the strap pulled down from it onto the
	// load's edge (as a strap over a low load in a pickup's bed is done up). Found by tracing her body at the
	// strap's line: out from the load's middle to the side's inner face, then down onto its top just beyond. (Her
	// parts are welded into her one body, so it's a trace of her channel kept to her, not of a part's own: 9 Dec,
	// a part's own trace found nothing. A part's box put one end a metre up in the air.)
	double Z0 = RailZ, Z1 = RailZ;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIStrapRail), true, Thing);
	const FCollisionObjectQueryParams Hers(DITruckPhysics::TruckChannel);
	auto HitHer = [&](const FVector& From, const FVector& To, FHitResult& Hit)
	{
		TArray<FHitResult> Hits;
		GetWorld()->LineTraceMultiByObjectType(Hits, Her.TransformPosition(From), Her.TransformPosition(To), Hers, Q);
		for (const FHitResult& H : Hits)
			if (H.GetActor() == T)
			{
				Hit = H;
				return true;
			}
		return false;
	};
	for (int32 e = 0; e < 2; e++)
	{
		const double Way = e == 0 ? -1.0 : 1.0;
		const double From = Box.GetCenter().X;
		FHitResult In, Top;
		// (Its inner face: level, a hand below the load's top, from the load's middle outward.)
		if (!HitHer(FVector(From, Y, Hi - 4.0), FVector(From + Way * 400.0, Y, Hi - 4.0), In)) continue;
		const double Face = Her.InverseTransformPosition(In.ImpactPoint).X;
		// (Its top: straight down, 2 cm beyond the inner face, from a metre and a half above the load.)
		if (!HitHer(FVector(Face + Way * 2.0, Y, Hi + 150.0), FVector(Face + Way * 2.0, Y, RailZ), Top)) continue;
		const double TopZ = Her.InverseTransformPosition(Top.ImpactPoint).Z;
		if (TopZ <= Hi || TopZ > Hi + 120.0) continue;   // (lower than the load, or not a bed side: hooked at the floor)
		(e == 0 ? Rail0 : Rail1) = Face + Way * 2.0;
		(e == 0 ? Z0 : Z1) = TopZ + 0.5;
	}
	TArray<FVector> Path = {Her.TransformPosition(FVector(Rail0, Y, Z0)), Her.TransformPosition(FVector(X0 - 0.4, Y, Hi)),
							Her.TransformPosition(FVector(X1 + 0.4, Y, Hi)), Her.TransformPosition(FVector(Rail1, Y, Z1))};
	if (!Now.bSaid)
	{
		Now.bSaid = true;
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] cargo: strap over %s on her frame: ends (%.0f, %.0f) and (%.0f, %.0f) cm (x, z), over the load %.0f..%.0f at %.0f, along %.0f"),
			   *GetNameSafe(Thing), Rail0, Z0, Rail1, Z1, X0, X1, Hi, Y);
	}
	L->Draw(Path, 0, Her.GetUnitAxis(EAxis::Y), B->Bounds.Origin);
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
			if (L->LooseOnLoad()) continue;   // (Chaos lets it down)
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
