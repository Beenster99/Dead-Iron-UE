#include "Haul/DITruckRamps.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Haul/DIHaulSubsystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Sim/Haul/Deck.h"
#include "Vehicle/DIShapeLook.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"

namespace DITruckRampsDetail
{
// A ramp as Dead Iron's (its Carrier's baked pair, measured): two rails 5 cm wide and 9 cm deep at its edges
// (her kind's deck rampX, rampWidth), a steel slat 7 cm along and 3.5 cm thick every 20 cm between them
// (the first 8.5 cm up from its hinge), their tops flush with the rails'. The tilt bed's plate. A raised ramp
// stands leaning 11.6 degrees back past upright, behind her tail, as Dead Iron's stowed ones did.
constexpr double RailW = 0.05, RailT = 0.09;
constexpr double SlatL = 0.07, SlatT = 0.035, SlatPitch = 0.2, SlatFirst = 0.085;
constexpr double BedW = 2.2, BedT = 0.06;
constexpr double UpDeg = 78.4;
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

UStaticMeshComponent* UDITruckRamps::NewPiece(const TCHAR* Name, UMaterialInstanceDynamic* Look)
{
	AActor* Owner = GetOwner();
	USceneComponent* Root = Owner ? Owner->GetRootComponent() : nullptr;
	if (!Root) return nullptr;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner, MakeUniqueObjectName(Owner, UStaticMeshComponent::StaticClass(), Name));
	C->SetupAttachment(Root);
	if (Cube) C->SetStaticMesh(Cube);
	if (Look) C->SetMaterial(0, Look);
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
	Steel = DIShapeLook::Make(this, FLinearColor(0.11f, 0.11f, 0.105f), TEXT("Steel"), 0.7f, 0.55f);
	SlatSteel = DIShapeLook::Make(this, FLinearColor(0.27f, 0.296f, 0.323f), TEXT("Steel"), 1.f, 0.55f);
	for (int32 i = 0; i < 4; i++) Rails.Add(NewPiece(TEXT("RampRail"), Steel));
	Bed = NewPiece(TEXT("TiltBed"), Steel);
	// The control box: hi-vis yellow, a green UP button over a red DOWN one.
	Box.Add(NewPiece(TEXT("RampBox"), DIShapeLook::Make(this, FLinearColor(0.85f, 0.6f, 0.03f), TEXT("Paint"), 0.f, 0.5f)));
	Box.Add(NewPiece(TEXT("RampUp"), DIShapeLook::Make(this, FLinearColor(0.05f, 0.6f, 0.08f), TEXT("Paint"), 0.f, 0.35f)));
	Box.Add(NewPiece(TEXT("RampDown"), DIShapeLook::Make(this, FLinearColor(0.75f, 0.04f, 0.03f), TEXT("Paint"), 0.f, 0.35f)));
	Draw();
}

void UDITruckRamps::EndPlay(const EEndPlayReason::Type Why)
{
	for (TArray<TObjectPtr<UStaticMeshComponent>>* L : {&Rails, &Slats, &Box})
	{
		for (UStaticMeshComponent* C : *L)
			if (C) C->DestroyComponent();
		L->Reset();
	}
	if (Bed) Bed->DestroyComponent();
	Bed = nullptr;
	Super::EndPlay(Why);
}

void UDITruckRamps::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (OpenNow != DrawnOpen || Length != DrawnLength || bTilt != bDrawnTilt) Draw();
}

namespace
{
// A plate from A to B (her design frame, m) with its top on the line, Width across, Thick deep.
void Place(UStaticMeshComponent* C, const DeadIronSim::V3& Com, const DeadIronSim::V3& A, const DeadIronSim::V3& B, double Width, double Thick)
{
	if (!C) return;
	const DeadIronSim::V3 Mid = (A + B) * 0.5;
	const FVector Along = DITruckFrame::DirToUnreal(B - A);
	const double Len = Along.Size();
	if (Len < 1e-3)
	{
		C->SetVisibility(false);
		return;
	}
	// (Its Y across her, to her left, so its Z is the plate's top.)
	const FQuat Rot = FRotationMatrix::MakeFromXY(Along / Len, FVector(-1, 0, 0)).ToQuat();
	const FVector Loc = DITruckFrame::ToUnreal(Mid - Com) - Rot.GetAxisZ() * (Thick * 50.0);
	C->SetRelativeTransform(FTransform(Rot, Loc, FVector(Len, Width, Thick)));
	C->SetVisibility(true);
}

// A box square to her (her design frame, m): its middle and its size across, up and along her.
void PlaceBox(UStaticMeshComponent* C, const DeadIronSim::V3& Com, const DeadIronSim::V3& Mid, const DeadIronSim::V3& Size)
{
	if (!C) return;
	C->SetRelativeTransform(FTransform(FQuat::Identity, DITruckFrame::ToUnreal(Mid - Com), FVector(Size.x, Size.z, Size.y)));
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
	// Slats a ramp this long takes (the last one whole on it).
	const int32 PerRamp = FMath::Max(0, int32(FMath::FloorToDouble((L - SlatFirst - SlatL) / SlatPitch)) + 1);
	while (Slats.Num() < PerRamp * 2) Slats.Add(NewPiece(TEXT("RampSlat"), SlatSteel));
	const double Inner = FMath::Max(0.05, D.RampWidth - 2.0 * RailW);
	for (int32 s = 0; s < 2; s++)
	{
		const double X = (s == 0 ? -1.0 : 1.0) * D.RampX;
		const DeadIronSim::V3 Hinge(X, HingeY, D.HingeZ);
		for (int32 r = 0; r < 2; r++)
		{
			const DeadIronSim::V3 Edge(X + (r == 0 ? -1.0 : 1.0) * (D.RampWidth - RailW) * 0.5, HingeY, D.HingeZ);
			Place(Rails[s * 2 + r], Com, Edge, Edge + Along * L, RailW, RailT);
		}
		for (int32 k = 0; k < PerRamp; k++)
		{
			const DeadIronSim::V3 From = Hinge + Along * (SlatFirst + k * SlatPitch);
			Place(Slats[s * PerRamp + k], Com, From, From + Along * SlatL, Inner, SlatT);
		}
	}
	for (int32 i = PerRamp * 2; i < Slats.Num(); i++)
		if (Slats[i]) Slats[i]->SetVisibility(false);
	// The tilt bed's plate, from the headboard to her tail, on its slope (on her deck when raised).
	if (Bed)
	{
		if (!bTilt) Bed->SetVisibility(false);
		else Place(Bed, Com, DeadIronSim::V3(0, D.Rail(D.Stop, o), D.Stop), DeadIronSim::V3(0, HingeY, D.HingeZ), BedW, BedT);
	}
	DrawBox();
}

void UDITruckRamps::DrawBox()
{
	const ADITruck* T = Cast<ADITruck>(GetOwner());
	UDIHaulSubsystem* Haul = UDIHaulSubsystem::Get(this);
	const DeadIronSim::HaulSpec* K = T && Haul ? Haul->KindHaul(T->Kind) : nullptr;
	if (!T || !T->Sim() || !K || Box.Num() < 3) return;
	const DeadIronSim::V3 Com = T->Sim()->Kit().Com;
	// (Its back on her side at the control point, its face out to her right.)
	const DeadIronSim::V3 C = K->Deck.ControlAt();
	PlaceBox(Box[0], Com, C + DeadIronSim::V3(BoxOut * 0.5, 0, 0), DeadIronSim::V3(BoxOut, BoxTall, BoxLong));
	for (int32 b = 0; b < 2; b++)
		PlaceBox(Box[1 + b], Com, C + DeadIronSim::V3(BoxOut + ButtonOut * 0.5, b == 0 ? ButtonApart : -ButtonApart, 0), DeadIronSim::V3(ButtonOut, ButtonSize, ButtonSize));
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
