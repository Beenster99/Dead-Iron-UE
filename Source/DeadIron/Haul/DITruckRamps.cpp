#include "Haul/DITruckRamps.h"

#include "Cargo/DIStrapLook.h"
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
#include "Vehicle/DITruckSubsystem.h"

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
// A tilt bed on a pivot (the car transporter, deck "tiltPivot"): its loading skids ride in sleeves this far under
// the bed's top while they are slid in, and its plate's solid box is this wide (Tools/vehicles/blender/
// car_trailer.py's bed: 2 m across).
constexpr double SkidDrop = 0.07, PivotBedW = 2.0;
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
	DOREPLIFETIME(UDITruckRamps, CarriedTruck);
	DOREPLIFETIME(UDITruckRamps, StrapMask);
}

void UDITruckRamps::HostSet(float InOpen, bool bInWant, float InLength, bool bInTilt, bool bInPowered, bool bInLoaded)
{
	// (Only what changed is written: a still deck sends nothing.)
	// (But always the last step home, all the way up or down: a ramp's last step can be smaller than the
	// threshold, and the bed was left a hair open for good, 15 Dec, haul:car-level.)
	if (OpenNow != InOpen && (FMath::Abs(OpenNow - InOpen) > 1e-4f || InOpen <= 0.f || InOpen >= 1.f)) OpenNow = InOpen;
	if (bWant != bInWant) bWant = bInWant;
	if (FMath::Abs(Length - InLength) > 1e-4f) Length = InLength;
	if (bTilt != bInTilt) bTilt = bInTilt;
	if (bPowered != bInPowered) bPowered = bInPowered;
	if (bLoaded != bInLoaded) bLoaded = bInLoaded;
}

void UDITruckRamps::HostCarry(ADITruck* InCarried, int32 InStraps)
{
	if (CarriedTruck != InCarried) CarriedTruck = InCarried;
	if (StrapMask != InStraps) StrapMask = InStraps;
}

UDITruckRamps* UDITruckRamps::Carrying(const UObject* Ctx, const ADITruck* Truck)
{
	UDITruckSubsystem* Trucks = Truck ? UDITruckSubsystem::Get(Ctx) : nullptr;
	if (!Trucks) return nullptr;
	for (ADITruck* L : Trucks->All())
		if (UDITruckRamps* R = IsValid(L) && L != Truck ? Of(L) : nullptr; R && R->Carried() == Truck) return R;
	return nullptr;
}

bool UDITruckRamps::HasLashRings() const
{
	const ADITruck* T = Cast<ADITruck>(GetOwner());
	UDIHaulSubsystem* Haul = UDIHaulSubsystem::Get(this);
	const DeadIronSim::HaulSpec* K = T && Haul ? Haul->KindHaul(T->Kind) : nullptr;
	return K && K->Deck.LashRings > 0;
}

void UDITruckRamps::DrawWheelStraps()
{
	const ADITruck* L = Cast<ADITruck>(GetOwner());
	const ADITruck* C = CarriedTruck;
	const TArray<FDIDrawnWheel>* W = IsValid(C) ? &C->Wheels() : nullptr;
	for (int32 i = 0; i < 32; i++)
	{
		const bool bOn = W && L && WheelStrapped(i) && W->IsValidIndex(i) && (*W)[i].Radius > 0.f;
		TObjectPtr<UDIStrapLook>* Have = WheelStraps.Find(i);
		if (!bOn)
		{
			if (Have && *Have) (*Have)->Hide();
			continue;
		}
		if (!Have || !*Have)
		{
			UDIStrapLook* S = NewObject<UDIStrapLook>(GetOwner(), MakeUniqueObjectName(GetOwner(), UDIStrapLook::StaticClass(), TEXT("WheelStrap")));
			S->SetupAttachment(GetOwner()->GetRootComponent());
			S->RegisterComponent();
			Have = &WheelStraps.Add(i, S);
		}
		// Over the tyre's top from the bed ahead of it to the bed behind it (a wheel strap, its buckle on the near
		// run), hooked to her deck where it meets it, square to the wheel's axle.
		const FDIDrawnWheel& D = (*W)[i];
		const FVector Up = L->GetActorQuat().GetUpVector();
		FVector F = D.Forward - Up * FVector::DotProduct(D.Forward, Up);
		if (!F.Normalize()) F = L->GetActorQuat().RotateVector(FVector(0.f, -1.f, 0.f));
		const float R = D.Radius * 100.f;
		const FVector Bed = D.Hub - Up * R;
		TArray<FVector> Path;
		Path.Add(Bed - F * R * 1.1f + Up * 2.f);
		Path.Add(D.Hub - F * R * 0.78f + Up * R * 0.6f);
		Path.Add(D.Hub + Up * R * 1.03f);
		Path.Add(D.Hub + F * R * 0.78f + Up * R * 0.6f);
		Path.Add(Bed + F * R * 1.1f + Up * 2.f);
		(*Have)->Draw(Path, 0, FVector::CrossProduct(F, Up).GetSafeNormal(), D.Hub);
	}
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
	for (TPair<int32, TObjectPtr<UDIStrapLook>>& S : WheelStraps)
		if (S.Value) S.Value->DestroyComponent();
	WheelStraps.Reset();
	Super::EndPlay(Why);
}

void UDITruckRamps::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (StrapMask != 0 || WheelStraps.Num() > 0) DrawWheelStraps();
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
	double A = Up + (Down - Up) * o;
	double L = o >= 0.999 ? FMath::Sqrt(FMath::Square(FootZ - D.HingeZ) + HingeY * HingeY) : D.RampLength;
	// The ramps drawn from Shift along them past the hinge (and Drop under her rails' line), Long of them.
	double Shift = 0, Drop = 0, Long = L;
	const bool bPivot = D.HasTiltPivot && D.Tilt;
	if (bPivot)
	{
		// A pivot tilt bed's loading skids don't stand up: they slide out of their sleeves under the bed's tail along
		// its slope as it tips, the last of them reaching the ground as it lands (the deck's rail is one straight
		// line from the bed's front to the foot), and back in as it comes level.
		A = -FMath::DegreesToRadians(D.TiltDeg(o));
		const double Reach = FMath::Sqrt(FMath::Square(FootZ - D.HingeZ) + FMath::Square(D.Rail(D.HingeZ, 1.0)));
		L = Reach;
		Long = D.RampLength;
		Shift = Reach * o - Long;
		Drop = SkidDrop * (1.0 - o);
	}
	const DeadIronSim::V3 Along(0.0, FMath::Sin(A), FMath::Cos(A));
	// Each rail runs from the hinge to its toe, the toe (and the toe plate between) on to her foot. Slats a ramp
	// this long takes up to its toe (the last one whole on it).
	const double RailLong = FMath::Max(0.05, Long - ToeLong);
	const int32 PerRamp = FMath::Max(0, int32(FMath::FloorToDouble((RailLong - SlatFirst - SlatL) / SlatPitch)) + 1);
	while (Slats.Num() < PerRamp * 2) Slats.Add(NewPiece(TEXT("RampSlat"), TEXT("RampSlat")));
	const double Inner = FMath::Max(0.05, D.RampWidth - 2.0 * RailW);
	TArray<FTransform> DeckAt;
	TArray<FVector> DeckHalf;
	for (int32 s = 0; s < 2; s++)
	{
		const double X = (s == 0 ? -1.0 : 1.0) * D.RampX;
		const DeadIronSim::V3 Hinge(X, HingeY, D.HingeZ);
		// (Where the drawn ramp starts: its hinge, or a skid's front end in its sleeve.)
		const DeadIronSim::V3 Start = Hinge + Along * Shift + DeadIronSim::V3(0.0, -FMath::Cos(A), FMath::Sin(A)) * Drop;
		for (int32 r = 0; r < 2; r++)
		{
			const int32 i = s * 2 + r;
			const DeadIronSim::V3 Edge = Start + DeadIronSim::V3((r == 0 ? -1.0 : 1.0) * (D.RampWidth - RailW) * 0.5, 0.0, 0.0);
			Lay(Rails[i], Com, Edge, Along, FVector(RailLong / RailModel, 1.0, 1.0));
			if (bPivot) Hinges[i]->SetVisibility(false);
			else Lay(Hinges[i], Com, Edge, Along);
			Lay(Toes[i], Com, Edge + Along * RailLong, Along);
		}
		Lay(ToePlates[s], Com, Start + Along * RailLong, Along, FVector(1.0, Inner / ToePlateModelW, 1.0));
		{
			// Its deck: hinge to foot, the ramp's width, DeckThick deep under the line its rails' tops lie on.
			const DeadIronSim::V3 Below(0.0, FMath::Cos(A), -FMath::Sin(A));
			const DeadIronSim::V3 Mid = Hinge + Along * (L * 0.5) - Below * (DeckThick * 0.5);
			const FVector DeckX = DITruckFrame::DirToUnreal(Along).GetSafeNormal();
			DeckAt.Add(FTransform(FRotationMatrix::MakeFromXY(DeckX, FVector(-1, 0, 0)).ToQuat(), DITruckFrame::ToUnreal(Mid - Com)));
			DeckHalf.Add(FVector(L * 50.0, D.RampWidth * 50.0, DeckThick * 50.0));
		}
		for (int32 k = 0; k < PerRamp; k++)
			Lay(Slats[s * PerRamp + k], Com, Start + Along * (SlatFirst + k * SlatPitch), Along, FVector(1.0, Inner / SlatModelW, 1.0));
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
			const double BedLong = Run.Length();
			const DeadIronSim::V3 Way = Run * (1.0 / BedLong);
			const DeadIronSim::V3 Below(0.0, Way.z, -Way.y);   // (down from the rails' line, across her: Way turned a quarter)
			const DeadIronSim::V3 Below2 = Below.y > 0 ? Below * -1.0 : Below;
			const DeadIronSim::V3 Mid = A + Run * 0.5 + Below2 * (DeckThick * 0.5);
			const FVector BX = DITruckFrame::DirToUnreal(Way).GetSafeNormal();
			DeckAt.Add(FTransform(FRotationMatrix::MakeFromXY(BX, FVector(-1, 0, 0)).ToQuat(), DITruckFrame::ToUnreal(Mid - Com)));
			DeckHalf.Add(FVector(BedLong * 50.0, D.RampWidth * 50.0, DeckThick * 50.0));
			Solid.Add(true);
		};
		for (int32 s = 0; s < 2; s++)
		{
			const double X = (s == 0 ? -1.0 : 1.0) * D.RampX;
			Bed(X, D.HingeZ, D.CrestZ);
			Bed(X, D.CrestZ, D.Stop);
		}
	}
	else if (bPivot)
	{
		// A pivot tilt bed's plate (its parts are her model's, turned by her teardown's bed tilt, never welded): a
		// box PivotBedW across under its top from its front to the tail, on its slope, solid while it stands still,
		// level or tipped right down (a truck drives up it; cargo rides on it), nothing while it moves.
		const DeadIronSim::V3 Front(0, D.Rail(D.BedFront(), o), D.BedFront()), Tail(0, HingeY, D.HingeZ);
		const DeadIronSim::V3 Run = Tail - Front;
		const double Len = Run.Length();
		if (Len > 0.05)
		{
			const DeadIronSim::V3 Way = Run * (1.0 / Len);
			const DeadIronSim::V3 Below(0.0, -Way.z, Way.y);
			const DeadIronSim::V3 Mid = Front + Run * 0.5 + Below * (DeckThick * 0.5);
			const FVector BX = DITruckFrame::DirToUnreal(Way).GetSafeNormal();
			DeckAt.Add(FTransform(FRotationMatrix::MakeFromXY(BX, FVector(-1, 0, 0)).ToQuat(), DITruckFrame::ToUnreal(Mid - Com)));
			DeckHalf.Add(FVector(Len * 50.0, PivotBedW * 50.0, DeckThick * 50.0));
			Solid.Add(o <= 0.001 || o >= 0.999);
		}
	}
	SetDecks(DeckAt, DeckHalf, Solid);
	// The tilt bed, from the headboard to her tail, on its slope (on her deck when raised): BedW across, BedT deep,
	// in sections of about half a metre. (Not where her own model has the bed: deck bedModelled.)
	int32 Sections = 0;
	if (bTilt && !D.BedModelled)
	{
		const DeadIronSim::V3 Head(0, D.Rail(D.Stop, o), D.Stop), Tail(0, HingeY, D.HingeZ);
		const DeadIronSim::V3 Run = Tail - Head;
		const double BedLong = Run.Length();
		if (BedLong > 1e-3)
		{
			Sections = FMath::Max(1, FMath::CeilToInt(BedLong / BedModelL));
			const double Each = BedLong / Sections;
			const DeadIronSim::V3 Way = Run * (1.0 / BedLong);
			while (BedPieces.Num() < Sections) BedPieces.Add(NewPiece(TEXT("TiltBed"), TEXT("TiltBedSection")));
			for (int32 k = 0; k < Sections; k++) Lay(BedPieces[k], Com, Head + Way * (k * Each), Way, FVector(Each / BedModelL, 1.0, 1.0));
		}
	}
	for (int32 i = Sections; i < BedPieces.Num(); i++)
		if (BedPieces[i]) BedPieces[i]->SetVisibility(false);
	DrawBox();
}

FString UDITruckRamps::DescribeDecks() const
{
	FString Out = FString::Printf(TEXT("%d boxes, open %.3f"), Decks.Num(), OpenNow);
	for (int32 i = 0; i < Decks.Num(); i++)
	{
		const UBoxComponent* B = Decks[i];
		if (!B) continue;
		Out += FString::Printf(TEXT("; #%d %s%s at %s half %s pitch %.1f"), i, B->BodyInstance.WeldParent ? TEXT("welded") : TEXT("loose"),
			B->GetCollisionEnabled() == ECollisionEnabled::NoCollision ? TEXT(" no-collision") : TEXT(""), *B->GetComponentLocation().ToCompactString(),
			*B->GetUnscaledBoxExtent().ToCompactString(), B->GetComponentRotation().Pitch);
	}
	return Out;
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
	// Boxes this layout has no use for any more: out of her body. (15 Dec: the car transporter's level bed
	// laid two rail boxes, the tipped one only one plate, so the second rail stayed welded across its tipped
	// bed, 50 cm up; a Scout driven up the skids caught on its end, haul:car-drive-on.)
	for (int32 i = At.Num(); i < Decks.Num(); i++)
	{
		UBoxComponent* B = Decks[i];
		if (!B) continue;
		if (B->BodyInstance.WeldParent != nullptr)
		{
			B->UnWeldFromParent();
			bChanged = true;
		}
		B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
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
	// (Her own model's pump and valve block where it has one: deck controlModelled. It is still worked there.)
	Box->SetVisibility(!K->Deck.ControlModelled);
}

bool UDITruckRamps::TipsBed() const
{
	const ADITruck* T = Cast<ADITruck>(GetOwner());
	UDIHaulSubsystem* Haul = UDIHaulSubsystem::Get(this);
	const DeadIronSim::HaulSpec* K = T && Haul ? Haul->KindHaul(T->Kind) : nullptr;
	return K && K->Deck.Tilt && K->Deck.HasTiltPivot;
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
