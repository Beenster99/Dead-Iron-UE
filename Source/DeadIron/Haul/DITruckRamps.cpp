#include "Haul/DITruckRamps.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Haul/DIHaulSubsystem.h"
#include "Look/DIFittings.h"
#include "Net/UnrealNetwork.h"
#include "Sim/Haul/Deck.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckPhysics.h"

namespace DITruckRampsDetail
{
// A ramp as Dead Iron's (its Carrier's baked pair, measured): two rails 5 cm wide and 9 cm deep at its edges
// (her kind's deck rampX, rampWidth), a steel slat 7 cm along and 3.5 cm thick every 20 cm between them
// (the first 8.5 cm up from its hinge), their tops flush with the rails'. The tilt bed's plate. A raised ramp
// stands leaning 11.6 degrees back past upright, behind her tail, as Dead Iron's stowed ones did.
constexpr double RailW = 0.05, RailT = 0.09;
// Each ramp's drive-up deck's depth under its rails' tops (m): a rail's own.
constexpr double DeckThick = RailT;
constexpr double SlatL = 0.07, SlatT = 0.035, SlatPitch = 0.2, SlatFirst = 0.085;
constexpr double BedW = 2.2, BedT = 0.06;
constexpr double UpDeg = 78.4;
// The fittings as Tools/fittings/blender_fittings.py models them (m): a rail 2.4 m long (stretched to the ramp
// less its toe), the toe 25 cm, a slat 60 cm across and the toe plate 50 (stretched across to the rails), a tilt
// bed section 50 cm long (as many as its length takes, each stretched a little to fit).
constexpr double RailModel = 2.40, ToeLong = 0.25, SlatModelW = 0.60, ToePlateModelW = 0.50, BedModelL = 0.50;
// The control box (her frame, m): out from her side, tall, along her; its buttons' size, how far they
// stand out of its face, and how far above and below its middle.
constexpr double BoxOut = 0.1, BoxTall = 0.36, BoxLong = 0.26;
constexpr double ButtonSize = 0.09, ButtonOut = 0.035, ButtonApart = 0.08;
} // namespace DITruckRampsDetail

using namespace DITruckRampsDetail;

UDITruckRamps::UDITruckRamps()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

UDITruckRamps* UDITruckRamps::Of(const AActor* Truck)
{
	return Truck ? Truck->FindComponentByClass<UDITruckRamps>() : nullptr;
}

void UDITruckRamps::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDITruckRamps, OpenNow);
	DOREPLIFETIME(UDITruckRamps, bWant);
	DOREPLIFETIME(UDITruckRamps, Length);
	DOREPLIFETIME(UDITruckRamps, bTilt);
	DOREPLIFETIME(UDITruckRamps, bPowered);
	DOREPLIFETIME(UDITruckRamps, bLoaded);
	DOREPLIFETIME(UDITruckRamps, Said);
	DOREPLIFETIME(UDITruckRamps, SaidCount);
}

void UDITruckRamps::HostSet(float InOpen, bool bInWant, float InLength, bool bInTilt, bool bInPowered, bool bInLoaded)
{
	// (Only what changed is written: a still deck sends nothing.)
	if (FMath::Abs(OpenNow - InOpen) > 1e-4f) OpenNow = InOpen;
	if (bWant != bInWant) bWant = bInWant;
	if (FMath::Abs(Length - InLength) > 1e-4f) Length = InLength;
	if (bTilt != bInTilt) bTilt = bInTilt;
	if (bPowered != bInPowered) bPowered = bInPowered;
	if (bLoaded != bInLoaded) bLoaded = bInLoaded;
}

void UDITruckRamps::HostSay(const FString& Line)
{
	Said = Line;
	SaidCount++;
}

UStaticMeshComponent* UDITruckRamps::NewPiece(const TCHAR* Name, const TCHAR* Mesh)
{
	AActor* Owner = GetOwner();
	USceneComponent* Root = Owner ? Owner->GetRootComponent() : nullptr;
	if (!Root) return nullptr;
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner, MakeUniqueObjectName(Owner, UStaticMeshComponent::StaticClass(), Name));
	C->SetupAttachment(Root);
	// (Its own baked look: the rails and toes in her dark paint, the slats bare steel, the box hi-vis yellow.)
	if (UStaticMesh* M = DIFittings::Mesh(Mesh)) C->SetStaticMesh(M);
	// (Drawn only: the deck's rails carry a truck, not the ramps' collision.)
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(true);
	C->SetVisibility(false);   // (until drawn where it goes)
	C->RegisterComponent();
	return C;
}

void UDITruckRamps::BeginPlay()
{
	Super::BeginPlay();
	AActor* Owner = GetOwner();
	if (!Owner || !Owner->GetRootComponent()) return;
	// Her ramps' rails in her dark painted steel, their slats bare steel (Dead Iron's: paint and raw_steel).
	for (int32 i = 0; i < 4; i++)
	{
		Rails.Add(NewPiece(TEXT("RampRail"), TEXT("RampRail")));
		Hinges.Add(NewPiece(TEXT("RampHinge"), TEXT("RampHinge")));
		Toes.Add(NewPiece(TEXT("RampToe"), TEXT("RampToe")));
	}
	for (int32 i = 0; i < 2; i++) ToePlates.Add(NewPiece(TEXT("RampToePlate"), TEXT("RampToePlate")));
	// The control box: hi-vis yellow, a green UP button over a red DOWN one.
	Box = NewPiece(TEXT("RampBox"), TEXT("RampControl"));
	Draw();
}

void UDITruckRamps::EndPlay(const EEndPlayReason::Type Why)
{
	for (TArray<TObjectPtr<UStaticMeshComponent>>* L : {&Rails, &Hinges, &Toes, &ToePlates, &Slats, &BedPieces})
	{
		for (UStaticMeshComponent* C : *L)
			if (C) C->DestroyComponent();
		L->Reset();
	}
	if (Box) Box->DestroyComponent();
	Box = nullptr;
	for (UBoxComponent* B : Decks)
		if (B) B->DestroyComponent();
	Decks.Reset();
	Super::EndPlay(Why);
}

void UDITruckRamps::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (OpenNow != DrawnOpen || Length != DrawnLength || bTilt != bDrawnTilt) Draw();
	// (Down before her body simulated, at her spawn or a load: her ramps' decks welded once it does.)
	else if (OpenNow >= 0.999f && Decks.Num() > 0 && Decks[0] && Decks[0]->BodyInstance.WeldParent == nullptr)
		if (const ADITruck* T = Cast<ADITruck>(GetOwner()); T && T->UsesPhysicsBody() && GetWorld()->GetNetMode() != NM_Client)
			if (const UPrimitiveComponent* R = Cast<UPrimitiveComponent>(T->GetRootComponent()); R && R->IsSimulatingPhysics()) Draw();
}

namespace
{
// A fitting laid from From along Along (her design frame, m; Along a unit direction) with its top on that line,
// its x along it, its y across her (to her left) and its z out of its top, stretched by Scale along its own axes.
void Lay(UStaticMeshComponent* C, const DeadIronSim::V3& Com, const DeadIronSim::V3& From, const DeadIronSim::V3& Along, const FVector& Scale = FVector::OneVector)
{
	if (!C) return;
	const FVector X = DITruckFrame::DirToUnreal(Along).GetSafeNormal();
	if (X.IsNearlyZero())
	{
		C->SetVisibility(false);
		return;
	}
	const FQuat Rot = FRotationMatrix::MakeFromXY(X, FVector(-1, 0, 0)).ToQuat();
	C->SetRelativeTransform(DIFittings::Put(C->GetStaticMesh(), FTransform(Rot, DITruckFrame::ToUnreal(From - Com)), Scale));
	C->SetVisibility(true);
}
} // namespace

void UDITruckRamps::Draw()
{
	const ADITruck* T = Cast<ADITruck>(GetOwner());
	UDIHaulSubsystem* Haul = UDIHaulSubsystem::Get(this);
	const DeadIronSim::HaulSpec* K = T && Haul ? Haul->KindHaul(T->Kind) : nullptr;
	if (!T || !T->Sim() || !K || Rails.Num() < 4) return;
	DrawnOpen = OpenNow;
	DrawnLength = Length;
	bDrawnTilt = bTilt;
	DeadIronSim::DeckSpec D = K->Deck;
	if (Length > 0.f) D.RampLength = Length;
	D.Tilt = bTilt;
	const DeadIronSim::V3 Com = T->Sim()->Kit().Com;
	const double o = FMath::Clamp(double(OpenNow), 0.0, 1.0);
	// Each ramp turns about its hinge at her tail: from standing up behind it (raised) to lying from the
	// hinge to its foot on the ground (down; a tilt bed's hinge is lower, where her slope is).
	const double HingeY = D.Rail(D.HingeZ, o);
	const double FootZ = D.FootZ();
	const double Down = FMath::Atan2(-HingeY, FMath::Max(1e-3, FootZ - D.HingeZ));
	const double Up = FMath::DegreesToRadians(UpDeg);
	const double A = Up + (Down - Up) * o;
	const double L = o >= 0.999 ? FMath::Sqrt(FMath::Square(FootZ - D.HingeZ) + HingeY * HingeY) : D.RampLength;
	const DeadIronSim::V3 Along(0.0, FMath::Sin(A), FMath::Cos(A));
	// Each rail runs from the hinge to its toe, the toe (and the toe plate between) on to her foot. Slats a ramp
	// this long takes up to its toe (the last one whole on it).
	const double RailLong = FMath::Max(0.05, L - ToeLong);
	const int32 PerRamp = FMath::Max(0, int32(FMath::FloorToDouble((RailLong - SlatFirst - SlatL) / SlatPitch)) + 1);
	while (Slats.Num() < PerRamp * 2) Slats.Add(NewPiece(TEXT("RampSlat"), TEXT("RampSlat")));
	const double Inner = FMath::Max(0.05, D.RampWidth - 2.0 * RailW);
	TArray<FTransform> DeckAt;
	TArray<FVector> DeckHalf;
	for (int32 s = 0; s < 2; s++)
	{
		const double X = (s == 0 ? -1.0 : 1.0) * D.RampX;
		const DeadIronSim::V3 Hinge(X, HingeY, D.HingeZ);
		for (int32 r = 0; r < 2; r++)
		{
			const int32 i = s * 2 + r;
			const DeadIronSim::V3 Edge(X + (r == 0 ? -1.0 : 1.0) * (D.RampWidth - RailW) * 0.5, HingeY, D.HingeZ);
			Lay(Rails[i], Com, Edge, Along, FVector(RailLong / RailModel, 1.0, 1.0));
			Lay(Hinges[i], Com, Edge, Along);
			Lay(Toes[i], Com, Edge + Along * RailLong, Along);
		}
		Lay(ToePlates[s], Com, Hinge + Along * RailLong, Along, FVector(1.0, Inner / ToePlateModelW, 1.0));
		{
			// Its deck: hinge to foot, the ramp's width, DeckThick deep under the line its rails' tops lie on.
			const DeadIronSim::V3 Below(0.0, FMath::Cos(A), -FMath::Sin(A));
			const DeadIronSim::V3 Mid = Hinge + Along * (L * 0.5) - Below * (DeckThick * 0.5);
			const FVector DeckX = DITruckFrame::DirToUnreal(Along).GetSafeNormal();
			DeckAt.Add(FTransform(FRotationMatrix::MakeFromXY(DeckX, FVector(-1, 0, 0)).ToQuat(), DITruckFrame::ToUnreal(Mid - Com)));
			DeckHalf.Add(FVector(L * 50.0, D.RampWidth * 50.0, DeckThick * 50.0));
		}
		for (int32 k = 0; k < PerRamp; k++)
			Lay(Slats[s * PerRamp + k], Com, Hinge + Along * (SlatFirst + k * SlatPitch), Along, FVector(1.0, Inner / SlatModelW, 1.0));
	}
	for (int32 i = PerRamp * 2; i < Slats.Num(); i++)
		if (Slats[i]) Slats[i]->SetVisibility(false);
	// Her own rails behind the ramps, to drive up on (not a tilt bed's, which moves): the sloping tail from the
	// hinge to its crest, and the flat on to the headboard's stop, each the ramps' width, solid whether her
	// ramps are down or up. (Her shell and frame are kept off the room over them: Tools/vehicles/part_collision.py
	// deck spaces. 0.13.0 playtest: a Scout driven up the Carrier's ramps stopped at her shell's one box.)
	TArray<bool> Solid;
	Solid.Init(o >= 0.999, DeckAt.Num());
	if (!bTilt)
	{
		auto Bed = [&](double X, double Z0, double Z1)
		{
			if (Z0 - Z1 < 0.05) return;
			const DeadIronSim::V3 A(X, D.Rail(Z0, 1.0), Z0), B(X, D.Rail(Z1, 1.0), Z1);
			const DeadIronSim::V3 Run = B - A;
			const double Long = Run.Length();
			const DeadIronSim::V3 Way = Run * (1.0 / Long);
			const DeadIronSim::V3 Below(0.0, Way.z, -Way.y);   // (down from the rails' line, across her: Way turned a quarter)
			const DeadIronSim::V3 Below2 = Below.y > 0 ? Below * -1.0 : Below;
			const DeadIronSim::V3 Mid = A + Run * 0.5 + Below2 * (DeckThick * 0.5);
			const FVector BX = DITruckFrame::DirToUnreal(Way).GetSafeNormal();
			DeckAt.Add(FTransform(FRotationMatrix::MakeFromXY(BX, FVector(-1, 0, 0)).ToQuat(), DITruckFrame::ToUnreal(Mid - Com)));
			DeckHalf.Add(FVector(Long * 50.0, D.RampWidth * 50.0, DeckThick * 50.0));
			Solid.Add(true);
		};
		for (int32 s = 0; s < 2; s++)
		{
			const double X = (s == 0 ? -1.0 : 1.0) * D.RampX;
			Bed(X, D.HingeZ, D.CrestZ);
			Bed(X, D.CrestZ, D.Stop);
		}
	}
	SetDecks(DeckAt, DeckHalf, Solid);
	// The tilt bed, from the headboard to her tail, on its slope (on her deck when raised): BedW across, BedT deep,
	// in sections of about half a metre.
	int32 Sections = 0;
	if (bTilt)
	{
		const DeadIronSim::V3 Head(0, D.Rail(D.Stop, o), D.Stop), Tail(0, HingeY, D.HingeZ);
		const DeadIronSim::V3 Run = Tail - Head;
		const double Long = Run.Length();
		if (Long > 1e-3)
		{
			Sections = FMath::Max(1, FMath::CeilToInt(Long / BedModelL));
			const double Each = Long / Sections;
			const DeadIronSim::V3 Way = Run * (1.0 / Long);
			while (BedPieces.Num() < Sections) BedPieces.Add(NewPiece(TEXT("TiltBed"), TEXT("TiltBedSection")));
			for (int32 k = 0; k < Sections; k++) Lay(BedPieces[k], Com, Head + Way * (k * Each), Way, FVector(Each / BedModelL, 1.0, 1.0));
		}
	}
	for (int32 i = Sections; i < BedPieces.Num(); i++)
		if (BedPieces[i]) BedPieces[i]->SetVisibility(false);
	DrawBox();
}

void UDITruckRamps::SetDecks(const TArray<FTransform>& At, const TArray<FVector>& Half, const TArray<bool>& SolidOf)
{
	ADITruck* T = Cast<ADITruck>(GetOwner());
	UPrimitiveComponent* Root = T ? Cast<UPrimitiveComponent>(T->GetRootComponent()) : nullptr;
	if (!T || !Root) return;
	// (Only the host's body, simulating: a guest's view of her is posed from the host's, and -DITrucksNoChaos
	// has no body to weld to.)
	const bool bCan = T->UsesPhysicsBody() && Root->IsSimulatingPhysics() && GetWorld() && GetWorld()->GetNetMode() != NM_Client;
	bool bChanged = false;
	for (int32 i = 0; i < At.Num(); i++)
	{
		const bool bSolid = bCan && SolidOf.IsValidIndex(i) && SolidOf[i];
		if (!Decks.IsValidIndex(i))
		{
			// Its channels once, before it is ever welded (set again while welded, a part crashed Chaos: DITruck
			// PartBody): a truck's shape to other trucks (and their wheels' casts) and loose things, nothing to
			// the ground (its foot lies on it; she stands on her own wheels) or to people's looks.
			UBoxComponent* B = NewObject<UBoxComponent>(T, MakeUniqueObjectName(T, UBoxComponent::StaticClass(), TEXT("RampDeck")));
			B->SetupAttachment(Root);
			B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			FCollisionResponseContainer R(ECR_Ignore);
			for (const ECollisionChannel Ch : {ECC_PhysicsBody, ECC_Vehicle, ECC_Destructible, DITruckPhysics::TruckChannel}) R.SetResponse(Ch, ECR_Block);
			B->SetCollisionObjectType(DITruckPhysics::TruckChannel);
			B->SetCollisionResponseToChannels(R);
			B->SetGenerateOverlapEvents(false);
			B->SetCanEverAffectNavigation(false);
			B->SetHiddenInGame(true);
			B->RegisterComponent();
			Decks.Add(B);
		}
		UBoxComponent* B = Decks[i];
		const bool bWelded = B->BodyInstance.WeldParent != nullptr;
		const bool bMoved = !B->GetRelativeTransform().Equals(At[i], 0.5) || !B->GetUnscaledBoxExtent().Equals(Half[i], 0.5);
		if (bWelded && (!bSolid || bMoved))
		{
			B->UnWeldFromParent();
			B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			bChanged = true;
		}
		if (bMoved)
		{
			B->SetRelativeTransform(At[i]);
			B->SetBoxExtent(Half[i], false);
		}
		if (bSolid && B->BodyInstance.WeldParent == nullptr)
		{
			B->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			B->WeldTo(Root);
			bChanged = true;
		}
	}
	// (A weld or unweld has Chaos work her mass out again from her shapes: hers set back.)
	if (bChanged) T->ApplyMass();
}

void UDITruckRamps::DrawBox()
{
	const ADITruck* T = Cast<ADITruck>(GetOwner());
	UDIHaulSubsystem* Haul = UDIHaulSubsystem::Get(this);
	const DeadIronSim::HaulSpec* K = T && Haul ? Haul->KindHaul(T->Kind) : nullptr;
	if (!T || !T->Sim() || !K || !Box) return;
	const DeadIronSim::V3 Com = T->Sim()->Kit().Com;
	// (Its back on her side at the control point, its face out to her right: BoxOut deep, BoxTall high, BoxLong
	// along her, its buttons ButtonApart over and under its middle, their faces ButtonOut proud, as modelled.)
	const DeadIronSim::V3 C = K->Deck.ControlAt();
	Box->SetRelativeTransform(DIFittings::Put(Box->GetStaticMesh(), FTransform(DITruckFrame::ToUnreal(C - Com))));
	Box->SetVisibility(true);
}

FVector UDITruckRamps::ControlAt() const
{
	const ADITruck* T = Cast<ADITruck>(GetOwner());
	UDIHaulSubsystem* Haul = UDIHaulSubsystem::Get(this);
	const DeadIronSim::HaulSpec* K = T && Haul ? Haul->KindHaul(T->Kind) : nullptr;
	if (!T || !K) return T ? T->GetActorLocation() : FVector::ZeroVector;
	// (Its face's middle, between its buttons.)
	const DeadIronSim::V3 C = K->Deck.ControlAt() + DeadIronSim::V3(BoxOut + ButtonOut, 0, 0);
	return T->DesignFrame().TransformPosition(DITruckFrame::ToUnreal(C));
}

FVector UDITruckRamps::ButtonAt(bool bDown) const
{
	const ADITruck* T = Cast<ADITruck>(GetOwner());
	UDIHaulSubsystem* Haul = UDIHaulSubsystem::Get(this);
	const DeadIronSim::HaulSpec* K = T && Haul ? Haul->KindHaul(T->Kind) : nullptr;
	if (!T || !K) return ControlAt();
	const DeadIronSim::V3 C = K->Deck.ControlAt() + DeadIronSim::V3(BoxOut + ButtonOut, bDown ? -ButtonApart : ButtonApart, 0);
	return T->DesignFrame().TransformPosition(DITruckFrame::ToUnreal(C));
}

FVector UDITruckRamps::FootAt() const
{
	const ADITruck* T = Cast<ADITruck>(GetOwner());
	UDIHaulSubsystem* Haul = UDIHaulSubsystem::Get(this);
	const DeadIronSim::HaulSpec* K = T && Haul ? Haul->KindHaul(T->Kind) : nullptr;
	if (!T || !K) return T ? T->GetActorLocation() : FVector::ZeroVector;
	DeadIronSim::DeckSpec D = K->Deck;
	if (Length > 0.f) D.RampLength = Length;
	return T->DesignFrame().TransformPosition(DITruckFrame::ToUnreal(DeadIronSim::V3(0, 0, D.FootZ())));
}
