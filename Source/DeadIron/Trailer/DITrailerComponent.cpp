#include "Trailer/DITrailerComponent.h"

#include "Cargo/DICargoComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Net/UnrealNetwork.h"
#include "Trailer/DITrailerSubsystem.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DITeardownComponent.h"


namespace DITrailerComponentDetail
{

// The spot a loaded thing is fitted at (ADIKitItem::FittedSpot): what marks it as hers.
const FName LoadSpot(TEXT("trailerLoad"));
// The gap kept between two things on her floor, and round her walls (cm).
constexpr double Gap = 3.0;
// The search's step over her floor (cm).
constexpr double Step = 5.0;

// A thing's footprint on her floor: its middle and half its size (her actor's frame, cm).
struct FFoot
{
	FVector2D Mid, Half;
	bool Overlaps(const FFoot& O) const
	{
		return FMath::Abs(Mid.X - O.Mid.X) < Half.X + O.Half.X + Gap && FMath::Abs(Mid.Y - O.Mid.Y) < Half.Y + O.Half.Y + Gap;
	}
};

FFoot FootOf(const AActor* Trailer, const AActor* Item)
{
	// (Its own box, turned into her frame: things lie square to her, so a turn of 0 or 90.)
	const FBox B = Item->CalculateComponentsBoundingBoxInLocalSpace(true);
	const FTransform Rel = Item->GetActorTransform().GetRelativeTransform(Trailer->GetActorTransform());
	const FVector Mid = Rel.TransformPosition(B.GetCenter());
	const FVector Ext = B.GetExtent();
	const FVector AX = Rel.TransformVectorNoScale(FVector(Ext.X, 0, 0)).GetAbs();
	const FVector AY = Rel.TransformVectorNoScale(FVector(0, Ext.Y, 0)).GetAbs();
	const FVector AZ = Rel.TransformVectorNoScale(FVector(0, 0, Ext.Z)).GetAbs();
	const FVector H = AX + AY + AZ;
	return {FVector2D(Mid.X, Mid.Y), FVector2D(H.X, H.Y)};
}
} // namespace DITrailerComponentDetail

UDITrailerComponent::UDITrailerComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (After the trucks have stepped and drawn this frame, so her jockey wheel is drawn where she is.)
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

UDITrailerComponent* UDITrailerComponent::Of(const AActor* Truck) { return Truck ? Truck->FindComponentByClass<UDITrailerComponent>() : nullptr; }

void UDITrailerComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDITrailerComponent, TowedBy);
	DOREPLIFETIME(UDITrailerComponent, JockeyUp);
	DOREPLIFETIME(UDITrailerComponent, Loaded);
	DOREPLIFETIME(UDITrailerComponent, Holder);
}

ADITruck* UDITrailerComponent::Trailer() const { return Cast<ADITruck>(GetOwner()); }

void UDITrailerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetOwnerRole() == ROLE_Authority) HostTick();
	DrawJockey();
}

void UDITrailerComponent::HostTick()
{
	ADITruck* T = Trailer();
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!T || !Trucks) return;
	// Her coupling as the hitches have it (stepped by the trucks' tick).
	ADITruck* Tug = Trucks->TugOf(T);
	if (TowedBy != Tug) TowedBy = Tug;
	// By hand at her drawbar: her head drawn to the holder's hands, out ahead of them where they face.
	if (Holder && (!IsValid(Holder) || Tug || FVector::Dist2D(Holder->GetActorLocation(), CouplingAt()) > 450.f)) Holder = nullptr;
	T->Hitch.Hand = Holder != nullptr && !Tug;
	if (T->Hitch.Hand)
	{
		const FVector Ahead = Holder->GetActorRotation().Vector().GetSafeNormal2D();
		T->Hitch.HandAt = DITruckFrame::FromUnreal(Holder->GetActorLocation() + Ahead * HandsOut);
	}
	const float Up = float(T->Hitch.Jockey);
	if (FMath::Abs(Up - JockeyUp) > 0.002f || (Up == 0.f && JockeyUp != 0.f)) JockeyUp = Up;
	// Her load: whatever is no longer fitted to her (taken out, picked up from her floor, gone) is off it.
	for (int32 i = Loaded.Num() - 1; i >= 0; i--)
	{
		const ADIKitItem* I = Loaded[i];
		if (!IsValid(I) || I->FittedTo() != T || I->FittedSpot() != DITrailerComponentDetail::LoadSpot) Loaded.RemoveAt(i);
	}
	// Its weight on her where it lies (her sim: TruckState.Cargo, CargoAt in her design frame).
	DeadIronSim::TruckState* S = T->SimState();
	const DeadIronSim::TruckSim* Sim = T->Sim();
	if (!S || !Sim) return;
	double Kg = 0;
	DeadIronSim::V3 Moment(0, 0, 0);
	const FTransform& At = T->GetActorTransform();
	for (const ADIKitItem* I : Loaded)
	{
		const double M = I->Mass();
		const DeadIronSim::V3 P = DITruckFrame::FromUnreal(At.InverseTransformPosition(I->GetActorLocation())) + Sim->Kit().Com;
		Kg += M;
		Moment = Moment + P * M;
	}
	// (And the workshop parts on her floor: Cargo/DICargoComponent.)
	if (const UDICargoComponent* C = UDICargoComponent::Of(T)) C->Weigh(Kg, Moment);
	S->Cargo = Kg;
	if (Kg > 0) S->CargoAt = Moment * (1.0 / Kg);
}

FString UDITrailerComponent::HostHold(APawn* Who, bool bHold)
{
	if (!bHold)
	{
		if (Holder == Who) Holder = nullptr;
		return FString();
	}
	if (TowedBy) return TEXT("She's on a tow hook: let her go off the ball first (J)");
	if (Holder && Holder != Who && IsValid(Holder)) return TEXT("Someone else has her by the drawbar");
	Holder = Who;
	return FString();
}

void UDITrailerComponent::DrawJockey()
{
	ADITruck* T = Trailer();
	UStaticMeshComponent* J = T ? T->PartMesh(TEXT("jockey")) : nullptr;
	if (!J) return;
	if (!bJockeyRest)
	{
		bJockeyRest = true;
		JockeyRest = J->GetRelativeLocation();
	}
	// (Her frame's up is the actor's +Z: Vehicle/DITruckFrame.h.)
	const FVector Want = JockeyRest + FVector(0, 0, JockeyUp * 100.f);
	if (!J->GetRelativeLocation().Equals(Want, 0.05)) J->SetRelativeLocation(Want);
}

FVector UDITrailerComponent::CouplingAt() const
{
	ADITruck* T = Trailer();
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	const DeadIronSim::HitchSpec* H = T && Trucks ? Trucks->HitchOf(T->Kind) : nullptr;
	if (!H || !T->Sim()) return T ? T->GetActorLocation() : FVector::ZeroVector;
	return T->GetActorTransform().TransformPosition(DITruckFrame::ToUnreal(H->Pivot - T->Sim()->Kit().Com));
}

FVector UDITrailerComponent::DoorsAt() const
{
	ADITruck* T = Trailer();
	UDITrailerSubsystem* S = UDITrailerSubsystem::Get(this);
	const FDILoadFloor* F = T && S ? S->FloorOf(T->Kind) : nullptr;
	if (!F || !T->Sim()) return T ? T->GetActorLocation() : FVector::ZeroVector;
	// Just behind her doors, at a standing person's middle.
	return T->GetActorTransform().TransformPosition(DITruckFrame::ToUnreal(DeadIronSim::V3(0.0, F->Y + 0.35, F->Z1 + 0.15) - T->Sim()->Kit().Com));
}

bool UDITrailerComponent::DoorsOpen() const
{
	const UDITeardownComponent* W = GetOwner() ? GetOwner()->FindComponentByClass<UDITeardownComponent>() : nullptr;
	// (No teardown on her: her doors are taken as open.)
	if (!W) return true;
	for (const TCHAR* D : {TEXT("doorL"), TEXT("doorR")})
		if (W->IsOpen(D) || W->IsGone(D)) return true;
	return false;
}

ADITruck* UDITrailerComponent::HookInReach() const
{
	ADITruck* T = Trailer();
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	const DeadIronSim::HitchSpec* Mine = T && Trucks ? Trucks->HitchOf(T->Kind) : nullptr;
	if (!Mine || !Mine->IsTrailer) return nullptr;
	const FVector Head = CouplingAt();
	ADITruck* Best = nullptr;
	double BestD = 1e18;
	for (ADITruck* O : Trucks->All())
	{
		if (!IsValid(O) || O == T || !O->Sim() || O->IsTrailer()) continue;
		const DeadIronSim::HitchSpec* H = Trucks->HitchOf(O->Kind);
		if (!H || !H->HasHook) continue;
		const FVector Hook = O->GetActorTransform().TransformPosition(DITruckFrame::ToUnreal(H->Hook - O->Sim()->Kit().Com));
		const double Across = FVector::Dist2D(Hook, Head);
		if (Across > Mine->Reach * 100.0 || FMath::Abs(Hook.Z - Head.Z) > Mine->Lift * 100.0 || Across >= BestD) continue;
		Best = O;
		BestD = Across;
	}
	return Best;
}

ADIKitItem* UDITrailerComponent::NearestToDoors() const
{
	const FVector Doors = DoorsAt();
	ADIKitItem* Best = nullptr;
	double BestD = 1e18;
	for (ADIKitItem* I : Loaded)
	{
		if (!IsValid(I)) continue;
		const double D = FVector::DistSquared(I->GetActorLocation(), Doors);
		if (D < BestD)
		{
			BestD = D;
			Best = I;
		}
	}
	return Best;
}

float UDITrailerComponent::LoadKg() const
{
	float Kg = 0.f;
	for (const ADIKitItem* I : Loaded)
		if (IsValid(I)) Kg += I->Mass();
	return Kg;
}

bool UDITrailerComponent::FreePlace(const FVector& SizeCm, FVector& OutWorld) const
{
	ADITruck* T = Trailer();
	UDITrailerSubsystem* S = UDITrailerSubsystem::Get(this);
	const FDILoadFloor* F = T && S ? S->FloorOf(T->Kind) : nullptr;
	if (!F || !T->Sim()) return false;
	// Her floor in her actor's frame (cm): across is its X (design x), along is its Y (design z, front at -Y).
	const DeadIronSim::V3 Com = T->Sim()->Kit().Com;
	const double X0 = (-F->X - Com.x) * 100.0, X1 = (F->X - Com.x) * 100.0;
	const double Y0 = (F->Z0 - Com.z) * 100.0, Y1 = (F->Z1 - Com.z) * 100.0;
	const double Floor = (F->Y - Com.y) * 100.0;
	if (SizeCm.Z > (F->Top - F->Y) * 100.0) return false;
	TArray<DITrailerComponentDetail::FFoot> Taken;
	for (const ADIKitItem* I : Loaded)
		if (IsValid(I)) Taken.Add(DITrailerComponentDetail::FootOf(T, I));
	// (And the workshop parts on her floor: Cargo/DICargoComponent.)
	if (const UDICargoComponent* C = UDICargoComponent::Of(T))
		for (const ADILoosePart* L : C->Parts())
			if (IsValid(L)) Taken.Add(DITrailerComponentDetail::FootOf(T, L));
	const FVector2D Half(SizeCm.X * 0.5, SizeCm.Y * 0.5);
	// Front first, and across from her middle out, so the weight sits ahead of her axles and evenly.
	const double Mid = (X0 + X1) * 0.5;
	for (double Y = Y0 + DITrailerComponentDetail::Gap + Half.Y; Y <= Y1 - DITrailerComponentDetail::Gap - Half.Y; Y += DITrailerComponentDetail::Step)
		for (int32 k = 0;; k++)
		{
			const double Off = ((k + 1) / 2) * DITrailerComponentDetail::Step * (k % 2 ? 1.0 : -1.0);
			const double X = Mid + Off;
			if (X - Half.X < X0 + DITrailerComponentDetail::Gap && X + Half.X > X1 - DITrailerComponentDetail::Gap) break;
			if (X - Half.X < X0 + DITrailerComponentDetail::Gap || X + Half.X > X1 - DITrailerComponentDetail::Gap) continue;
			const DITrailerComponentDetail::FFoot Try{FVector2D(X, Y), Half};
			bool bFree = true;
			for (const DITrailerComponentDetail::FFoot& O : Taken)
				if (Try.Overlaps(O))
				{
					bFree = false;
					break;
				}
			if (!bFree) continue;
			OutWorld = T->GetActorTransform().TransformPosition(FVector(X, Y, Floor + SizeCm.Z * 0.5 + 0.5));
			return true;
		}
	return false;
}

FString UDITrailerComponent::HostHitch()
{
	ADITruck* T = Trailer();
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (GetOwnerRole() != ROLE_Authority || !T || !Trucks) return TEXT("");
	const bool bWas = T->Hitch.Tug != nullptr;
	if (Trucks->ToggleHitch(T))
	{
		TowedBy = Trucks->TugOf(T);
		return TEXT("");
	}
	if (bWas) return TEXT("She won't come off the ball");
	const UDITeardownComponent* W = T->FindComponentByClass<UDITeardownComponent>();
	if (W && (W->IsGone(TEXT("drawbar")) || W->IsGone(TEXT("hitch")))) return TEXT("Her drawbar or coupling is off");
	return TEXT("No tow hook near enough her coupling: back a truck up to her");
}

FString UDITrailerComponent::HostLoadFrom(APawn* Who)
{
	ADITruck* T = Trailer();
	UDIKitComponent* K = UDIKitComponent::Of(Who);
	ADIKitItem* I = K ? K->Carrying() : nullptr;
	if (GetOwnerRole() != ROLE_Authority || !T || !I) return TEXT("Nothing in your hands to load");
	if (!DoorsOpen()) return TEXT("Her rear doors are shut");
	const float Parts = UDICargoComponent::Of(T) ? UDICargoComponent::Of(T)->PartsKg() : 0.f;
	if (LoadKg() + Parts + I->Mass() > MostKg) return FString::Printf(TEXT("She is full: %.0f kg in her already"), LoadKg() + Parts);
	// Laid square to her, its long side along her.
	const FBox B = I->CalculateComponentsBoundingBoxInLocalSpace(true);
	FVector Size = B.GetSize();
	FRotator Turn = FRotator::ZeroRotator;
	if (Size.X > Size.Y)
	{
		Turn.Yaw = 90.f;
		Size = FVector(Size.Y, Size.X, Size.Z);
	}
	FVector At;
	if (!FreePlace(Size, At)) return TEXT("No room for that in her");
	// (Its box's middle at the place found: its origin may not be its middle.)
	const FQuat Rot = T->GetActorQuat() * Turn.Quaternion();
	At -= Rot.RotateVector(B.GetCenter());
	K->HostReleaseCarried();
	I->HostFit(T, DITrailerComponentDetail::LoadSpot, FTransform(Rot, At));
	Loaded.Add(I);
	return TEXT("");
}

FString UDITrailerComponent::HostUnloadTo(APawn* Who)
{
	UDIKitComponent* K = UDIKitComponent::Of(Who);
	if (GetOwnerRole() != ROLE_Authority || !K) return TEXT("");
	if (!DoorsOpen()) return TEXT("Her rear doors are shut");
	if (!K->HandsEmpty()) return TEXT("Your hands are full");
	ADIKitItem* I = NearestToDoors();
	if (!I) return TEXT("She is empty");
	if (!K->HostTake(I)) return TEXT("You can't take that now");
	Loaded.Remove(I);
	return TEXT("");
}
