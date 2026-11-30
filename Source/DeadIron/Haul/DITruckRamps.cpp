#include "Haul/DITruckRamps.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Haul/DIHaulSubsystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Sim/Haul/Deck.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"

namespace DITruckRampsDetail
{
// The ramps' thickness (where they stand across her tail and how wide: her kind's deck, rampX and
// rampWidth); the tilt bed's plate; how far past upright a raised ramp leans forward against her tail.
constexpr double RampT = 0.08;
constexpr double BedW = 2.2, BedT = 0.06;
constexpr double UpDeg = 98.0;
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

void UDITruckRamps::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const
{
	Super::GetLifetimeReplicatedProps(Out);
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

void UDITruckRamps::BeginPlay()
{
	Super::BeginPlay();
	AActor* Owner = GetOwner();
	USceneComponent* Root = Owner ? Owner->GetRootComponent() : nullptr;
	if (!Root) return;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		// Worn steel chequer plate (no texture yet: a dark grey steel).
		Steel = UMaterialInstanceDynamic::Create(Base, this);
		Steel->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.11f, 0.11f, 0.105f));
	}
	auto Make = [&](const TCHAR* Name) {
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner, Name);
		C->SetupAttachment(Root);
		if (Cube) C->SetStaticMesh(Cube);
		if (Steel) C->SetMaterial(0, Steel);
		// (Drawn only: the deck's rails carry a truck, not the ramps' collision.)
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(true);
		C->RegisterComponent();
		return C;
	};
	Ramps.Add(Make(TEXT("RampL")));
	Ramps.Add(Make(TEXT("RampR")));
	Bed = Make(TEXT("TiltBed"));
	Bed->SetVisibility(false);
	Draw();
}

void UDITruckRamps::EndPlay(const EEndPlayReason::Type Why)
{
	for (UStaticMeshComponent* C : Ramps)
		if (C) C->DestroyComponent();
	if (Bed) Bed->DestroyComponent();
	Ramps.Reset();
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
} // namespace

void UDITruckRamps::Draw()
{
	const ADITruck* T = Cast<ADITruck>(GetOwner());
	UDIHaulSubsystem* Haul = UDIHaulSubsystem::Get(this);
	const DeadIronSim::HaulSpec* K = T && Haul ? Haul->KindHaul(T->Kind) : nullptr;
	if (!T || !T->Sim() || !K || Ramps.Num() < 2) return;
	DrawnOpen = OpenNow;
	DrawnLength = Length;
	bDrawnTilt = bTilt;
	DeadIronSim::DeckSpec D = K->Deck;
	if (Length > 0.f) D.RampLength = Length;
	D.Tilt = bTilt;
	const DeadIronSim::V3 Com = T->Sim()->Kit().Com;
	const double o = FMath::Clamp(double(OpenNow), 0.0, 1.0);
	// Each ramp turns about its hinge at her tail: from leaning against it (raised) to lying from the
	// hinge to its foot on the ground (down; a tilt bed's hinge is lower, where her slope is).
	const double HingeY = D.Rail(D.HingeZ, o);
	const double FootZ = D.FootZ();
	const double Down = FMath::Atan2(-HingeY, FMath::Max(1e-3, FootZ - D.HingeZ));
	const double Up = FMath::DegreesToRadians(UpDeg);
	const double A = Up + (Down - Up) * o;
	const double L = o >= 0.999 ? FMath::Sqrt(FMath::Square(FootZ - D.HingeZ) + HingeY * HingeY) : D.RampLength;
	for (int32 s = 0; s < 2; s++)
	{
		const double X = (s == 0 ? -1.0 : 1.0) * D.RampX;
		const DeadIronSim::V3 Hinge(X, HingeY, D.HingeZ);
		const DeadIronSim::V3 End(X, HingeY + FMath::Sin(A) * L, D.HingeZ + FMath::Cos(A) * L);
		Place(Ramps[s], Com, Hinge, End, D.RampWidth, RampT);
	}
	// The tilt bed's plate, from the headboard to her tail, on its slope (on her deck when raised).
	if (Bed)
	{
		if (!bTilt) Bed->SetVisibility(false);
		else Place(Bed, Com, DeadIronSim::V3(0, D.Rail(D.Stop, o), D.Stop), DeadIronSim::V3(0, HingeY, D.HingeZ), BedW, BedT);
	}
}

FVector UDITruckRamps::ControlAt() const
{
	const ADITruck* T = Cast<ADITruck>(GetOwner());
	UDIHaulSubsystem* Haul = UDIHaulSubsystem::Get(this);
	const DeadIronSim::HaulSpec* K = T && Haul ? Haul->KindHaul(T->Kind) : nullptr;
	if (!T || !K) return T ? T->GetActorLocation() : FVector::ZeroVector;
	// (Just outboard of her right ramp: 1.3 m out on the Carrier.)
	const double X = K->Deck.RampX + K->Deck.RampWidth / 2 + 0.2;
	return T->DesignFrame().TransformPosition(DITruckFrame::ToUnreal(DeadIronSim::V3(X, 1.0, K->Deck.HingeZ - 0.25)));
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
