#include "Repair/DIRepairSubsystem.h"
#include "Vehicle/DIPartIds.h"

#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "Repair/DIRepairHands.h"
#include "Repair/DIRepairSound.h"
#include "Repair/DIRepairTruck.h"
#include "Sim/Recovery/Recovery.h"
#include "Sim/Repair/Repair.h"
#include "Sim/Vehicle/Truck.h"
#include "Sim/Workshop/Finish.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DITeardownComponent.h"

namespace DIRepairDetail
{
const FName PressTag(TEXT("DIBodyPress"));
std::string Std(FName N) { return DIPartIds::Std(N); }
// The press's bed (Tools/shed/make_shed_models.py body_press): the V-blocks' tops 1.006 m up, in the
// press's middle; a part lies on them its long way front to back (the press's own +z, Unreal's -Y as
// placed: ue_shed.py lays a prop's front, +z, along the actor's -Y... found from the actor's axes here).
constexpr double BedHeight = 100.6;
} // namespace DIRepairDetail
using namespace DIRepairDetail;

// ---- what everyone shares ----

namespace DIRepair
{
FName FTarget::Kind() const
{
	if (const ADILoosePart* L = Loose.Get()) return L->Kind();
	if (const UDITeardownComponent* T = Truck.Get()) return T->Kind();
	return NAME_None;
}

UStaticMeshComponent* FTarget::Mesh() const
{
	if (const ADILoosePart* L = Loose.Get()) return L->MeshComponent();
	if (const UDITeardownComponent* T = Truck.Get()) return T->MeshOf(Part);
	return nullptr;
}

FString FTarget::Label() const
{
	if (Part == TrackRod()) return TEXT("track rod");
	if (const ADILoosePart* L = Loose.Get()) return L->Label();
	return DIPartShapes::Label(Kind(), Part);
}

const FDIPartFinish* FTarget::Finish() const
{
	if (const ADILoosePart* L = Loose.Get()) return &L->Finish();
	if (const UDITeardownComponent* T = Truck.Get()) return T->FinishOf(Part);
	return nullptr;
}

DeadIronSim::V3 PartPoint(FName Kind, const UStaticMeshComponent* C, const FVector& World)
{
	if (!C) return DeadIronSim::V3();
	// The mesh frame is the part's glTF frame with its axes swapped, in cm (Workshop/DIPartShapes ToMesh):
	// each glTF axis is one of the mesh's, so the way back is a projection on each.
	const FVector M = C->GetComponentTransform().InverseTransformPosition(World);
	double Out[3];
	for (int32 K = 0; K < 3; ++K)
	{
		const FVector E = DIPartShapes::ToMesh(Kind, DeadIronSim::V3(K == 0, K == 1, K == 2));
		Out[K] = FVector::DotProduct(M, E) / FMath::Max(1e-6, E.SizeSquared());
	}
	return DeadIronSim::V3(Out[0], Out[1], Out[2]);
}

FVector WorldOf(FName Kind, const UStaticMeshComponent* C, const DeadIronSim::V3& P)
{
	return C ? C->GetComponentTransform().TransformPosition(DIPartShapes::ToMesh(Kind, P)) : FVector::ZeroVector;
}

FVector WorldDir(FName Kind, const UStaticMeshComponent* C, const DeadIronSim::V3& D)
{
	return C ? C->GetComponentTransform().TransformVectorNoScale(DIPartShapes::DirToMesh(Kind, D)).GetSafeNormal() : FVector::ForwardVector;
}

FName NearestBent(const UDITeardownComponent* T, const FVector& At, double Within)
{
	if (!T || !T->Reg()) return NAME_None;
	FName Best = NAME_None;
	double BestD = Within * Within;
	auto Try = [&](const std::string& Id) {
		const FName P(UTF8_TO_TCHAR(Id.c_str()));
		if (!DeadIronRepair::Bendable(Id) || T->IsGone(P)) return;
		const FDIPartFinish* F = T->FinishOf(P);
		const UStaticMeshComponent* M = T->MeshOf(P);
		if (!F || F->Bend <= 0.f || !M) return;
		// (Nearest its box, not its middle: a long bumper is pulled at its end.)
		const FBox B = M->Bounds.GetBox();
		const double D = B.ComputeSquaredDistanceToPoint(At);
		if (D < BestD) BestD = D, Best = P;
	};
	for (const DeadIronWorkshop::Place& P : T->Reg()->Places) Try(P.Id);
	return Best;
}

bool HostEdit(const FTarget& Target, TFunctionRef<bool(DeadIronWorkshop::PartFinish&)> Fn)
{
	if (ADILoosePart* L = Target.Loose.Get())
	{
		DeadIronWorkshop::PartFinish F = L->Finish().ToSim();
		if (!Fn(F)) return false;
		L->HostSetFinish(FDIPartFinish::FromSim(L->Finish().Part, F));
		return true;
	}
	UDITeardownComponent* T = Target.Truck.Get();
	DeadIronWorkshop::PartFinish* F = T ? T->HostFinishFor(Target.Part) : nullptr;
	if (!F || !Fn(*F)) return false;
	T->HostFinishChanged();
	return true;
}
} // namespace DIRepair

// ---- the subsystem ----

UDIRepairSubsystem* UDIRepairSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIRepairSubsystem>() : nullptr;
}

bool UDIRepairSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDIRepairSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIRepairSubsystem, STATGROUP_Tickables); }

void UDIRepairSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_Client) return;
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { Arrived.Add(A); }));
	for (TActorIterator<AActor> It(&InWorld); It; ++It) Arrived.Add(*It);
}

void UDIRepairSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
	Super::Deinitialize();
}

void UDIRepairSubsystem::FitOut(AActor* A)
{
	if (ADITruck* T = Cast<ADITruck>(A))
	{
		if (T->IsTrailer() || UDIRepairTruck::Of(T)) return;
		UDIRepairTruck* C = NewObject<UDIRepairTruck>(T, TEXT("RepairTruck"));
		T->AddInstanceComponent(C);
		C->RegisterComponent();
	}
	else if (ADICharacter* P = Cast<ADICharacter>(A))
	{
		if (P->FindComponentByClass<UDIRepairHands>()) return;
		UDIRepairHands* H = NewObject<UDIRepairHands>(P, TEXT("RepairHands"));
		P->AddInstanceComponent(H);
		H->RegisterComponent();
	}
}

// (Hidden: the shed's "Bench press" upgrade isn't bought yet, Upgrades/DIUpgradeSubsystem.)
bool UDIRepairSubsystem::IsPress(const AActor* A) { return A && A->ActorHasTag(PressTag) && !A->IsHidden(); }

const TArray<TWeakObjectPtr<AActor>>& UDIRepairSubsystem::Presses()
{
	bool bLost = false;
	for (const TWeakObjectPtr<AActor>& P : PressList) bLost |= !P.IsValid();
	if (!bPressesFound || bLost)
	{
		bPressesFound = true;
		PressList.Reset();
		if (UWorld* W = GetWorld())
			for (TActorIterator<AActor> It(W); It; ++It)
				if (It->ActorHasTag(PressTag)) PressList.Add(*It);
	}
	return PressList;
}

FTransform UDIRepairSubsystem::BedOf(const AActor* Press)
{
	if (!Press) return FTransform::Identity;
	// The prop's own +z (its front, into the room) is the way a part lies; ue_shed.py places a prop's
	// model as Unreal's glTF import lays it, so its front is whichever level axis of the actor isn't
	// across the uprights: the actor's box is widest across them.
	const FTransform T = Press->GetActorTransform();
	FVector Origin, Extent;
	Press->GetActorBounds(false, Origin, Extent);
	const FVector X = T.GetUnitAxis(EAxis::X).GetSafeNormal2D(), Y = T.GetUnitAxis(EAxis::Y).GetSafeNormal2D();
	// (Across the uprights the frame is 1.4 m and more; front to back 0.64 m.)
	const double AlongX = FMath::Abs(X.X) * Extent.X + FMath::Abs(X.Y) * Extent.Y;
	const double AlongY = FMath::Abs(Y.X) * Extent.X + FMath::Abs(Y.Y) * Extent.Y;
	const FVector Front = AlongX < AlongY ? X : Y;
	const FVector Floor = T.GetLocation();
	return FTransform(FRotationMatrix::MakeFromX(Front).ToQuat(), FVector(Floor.X, Floor.Y, Floor.Z + BedHeight));
}

ADILoosePart* UDIRepairSubsystem::InPress(const AActor* Press) const
{
	if (!Press || !GetWorld()) return nullptr;
	for (TActorIterator<ADILoosePart> It(GetWorld()); It; ++It)
		if (It->StowedOn() == Press) return *It;
	return nullptr;
}

FString UDIRepairSubsystem::PressRefusal(const ADILoosePart* L)
{
	if (!L) return TEXT("nothing in your hands");
	if (!DeadIronRepair::SmallEnough(L->Mass())) return FString::Printf(TEXT("the %s is too heavy for the press (%.0f kg)"), *L->Label(), L->Mass());
	if (!DeadIronRepair::Bendable(Std(L->Part()))) return FString::Printf(TEXT("the %s doesn't bend: nothing for the press to do"), *L->Label());
	return FString();
}

bool UDIRepairSubsystem::HostLayInPress(AActor* Press, ADILoosePart* L, FString& Why)
{
	Why = PressRefusal(L);
	if (!Why.IsEmpty()) return false;
	if (!IsPress(Press))
	{
		Why = TEXT("that isn't a press");
		return false;
	}
	if (ADILoosePart* Was = InPress(Press))
		if (Was != L)
		{
			Why = FString::Printf(TEXT("the press has the %s in it"), *Was->Label());
			return false;
		}
	// Its bottom's middle on the bed, its long way along the press's front-to-back.
	const UStaticMeshComponent* M = L->MeshComponent();
	const FBox Box = M && M->GetStaticMesh() ? M->GetStaticMesh()->GetBoundingBox() : FBox(FVector::ZeroVector, FVector::ZeroVector);
	const FVector Size = Box.GetSize();
	// (Lying flat: its thinnest way up. Its longest level way along the bed.)
	FRotator Lay = FRotator::ZeroRotator;
	if (Size.Z > FMath::Min(Size.X, Size.Y)) Lay = Size.X < Size.Y ? FRotator(0.f, 0.f, 90.f) : FRotator(90.f, 0.f, 0.f);
	const FBox Turned = Box.TransformBy(FTransform(Lay));
	const FVector TS = Turned.GetSize();
	if (TS.Y > TS.X) Lay = (FQuat(FRotator(0.f, 90.f, 0.f)) * FQuat(Lay)).Rotator();
	const FTransform Bed = BedOf(Press);
	const FQuat Q = Bed.GetRotation() * FQuat(Lay);
	const FBox World = Box.TransformBy(FTransform(Q));
	const FVector Foot(World.GetCenter().X, World.GetCenter().Y, World.Min.Z);
	L->HostStow(Press, FTransform(Q, Bed.GetLocation() - Foot + FVector(0, 0, 0.5)));
	return true;
}

FString UDIRepairSubsystem::HostPumpPress(AActor* Press, bool& bOutStraight, bool& bOutPumped)
{
	bOutStraight = bOutPumped = false;
	ADILoosePart* L = InPress(Press);
	if (!L) return TEXT("Nothing in the press: carry a bent part to it and press E");
	DIRepair::FTarget Tg;
	Tg.Loose = L;
	DeadIronRepair::PullResult R;
	const bool bDid = DIRepair::HostEdit(Tg, [&](DeadIronWorkshop::PartFinish& F) {
		R = DeadIronRepair::Straighten(F, DeadIronRepair::PullAmount(DeadIronRepair::EPull::Press));
		return R.Took > 0;
	});
	bOutPumped = true;
	if (!bDid) return FString::Printf(TEXT("The %s is straight: pick it up"), *L->Label());
	bOutStraight = R.bStraight;
	return R.bStraight ? FString::Printf(TEXT("The %s is straight"), *L->Label()) : FString();
}

void UDIRepairSubsystem::HostKnock(ADITruck* T, const DeadIronCondition::Knock& K)
{
	UDIRepairTruck* R = UDIRepairTruck::Of(T);
	if (!R) return;
	const double Bent = DeadIronRepair::RodFromKnock(K, R->FrontZ());
	if (Bent > R->TrackRod()) R->HostSetRod(float(Bent));
}

void UDIRepairSubsystem::HostDealRods()
{
	UDITruckSubsystem* TS = UDITruckSubsystem::Get(this);
	if (!TS) return;
	for (const TObjectPtr<ADITruck>& T : TS->AllTrucks())
	{
		UDIRepairTruck* R = IsValid(T) ? UDIRepairTruck::Of(T) : nullptr;
		if (!R || !T->SimState()) continue;
		if (!R->bDealt)
		{
			// Her age is the workshop's (set as she arrives); a wreck may have a bent track rod.
			const UDITeardownComponent* Td = T->FindComponentByClass<UDITeardownComponent>();
			if (!Td) continue;
			R->bDealt = true;
			const int32 Seed = int32(GetTypeHash(T->GetName()) & 0x7fffffff);
			R->HostSetRod(float(DeadIronRepair::DealRod(Td->Age, Seed)));
		}
		// (Her sim keeps it; written again in case her state was made anew, righted or reset.)
		else if (R->TrackRod() > 0.f && T->SimState()->FaultIn(DeadIronRepair::TrackRodSlot(), DeadIronRepair::TrackRodFault()) != double(R->TrackRod()))
			R->HostSetRod(R->TrackRod());
	}
}

void UDIRepairSubsystem::HostWinches(float Dt)
{
	UDIRecoverySubsystem* Rec = UDIRecoverySubsystem::Get(this);
	DeadIronSim::RecoveryWorld* W = Rec ? Rec->World() : nullptr;
	if (!W || Dt <= 0.f) return;
	CreakWait -= Dt;
	bool bCreak = false;
	for (int32 Slot = 0; Slot < W->Slots(); ++Slot)
	{
		const DeadIronSim::WinchState* Wi = W->Has(Slot) ? W->Winch(Slot) : nullptr;
		if (!Wi || Wi->Hook != DeadIronSim::EHook::Anchored || Wi->Tension <= DeadIronRepair::Tune().WinchLeast) continue;
		// What the pull is on: another truck's tow point (her part there), or a post or tree (her own
		// part at her fairlead: she pulls against it).
		ADITruck* On = nullptr;
		FVector At;
		if (Wi->On.IsTruck())
		{
			On = Rec->TruckAt(Wi->On.Truck);
			if (!On || !Rec->TowPoint(On, Wi->On.Point, At)) continue;
		}
		else
		{
			On = Rec->TruckAt(Slot);
			if (!On || !Rec->Fairlead(On, At, W->MainOf(Slot) != Slot ? 1 : 0)) continue;
		}
		UDITeardownComponent* Td = On->FindComponentByClass<UDITeardownComponent>();
		const FName Part = DIRepair::NearestBent(Td, At, 120.0);
		if (Part.IsNone()) continue;
		DIRepair::FTarget Tg;
		Tg.Truck = Td;
		Tg.Part = Part;
		DeadIronRepair::PullResult R;
		DeadIronWorkshop::PartFinish* F = Td->HostFinishFor(Part);
		if (!F) continue;
		R = DeadIronRepair::Straighten(*F, DeadIronRepair::PullAmount(DeadIronRepair::EPull::Winch, Dt, Wi->Tension));
		if (R.Took <= 0) continue;
		WinchWorked += Dt;
		Changed.Add(Td);
		UDIRepairTruck* RT = UDIRepairTruck::Of(On);
		if (R.bStraight)
		{
			Td->HostFinishChanged();
			Changed.Remove(Td);
			if (RT) RT->HostSound(uint8(EDIRepairSound::Clunk), At);
			UE_LOG(LogDeadIron, Log, TEXT("repair: the winch has %s's %s straight"), *On->GetName(), *Part.ToString());
		}
		else if (CreakWait <= 0.f && RT)
		{
			RT->HostSound(uint8(EDIRepairSound::Creak), At);
			bCreak = true;
		}
	}
	if (bCreak) CreakWait = FMath::FRandRange(0.5f, 0.9f);
	// (Bending a little each tick: sent four times a second, not sixty.)
	PublishWait -= Dt;
	if (PublishWait <= 0.f && Changed.Num() > 0)
	{
		PublishWait = 0.25f;
		for (const TWeakObjectPtr<UDITeardownComponent>& C : Changed)
			if (UDITeardownComponent* Td = C.Get()) Td->HostFinishChanged();
		Changed.Reset();
	}
}

void UDIRepairSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client) return;
	if (Arrived.Num() > 0)
	{
		TArray<TWeakObjectPtr<AActor>> Now = MoveTemp(Arrived);
		Arrived.Reset();
		for (const TWeakObjectPtr<AActor>& A : Now)
			if (A.IsValid()) FitOut(A.Get());
	}
	HostDealRods();
	HostWinches(DeltaTime);
}
