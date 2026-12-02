#include "Fix/DIFillerCap.h"

#include "Sim/Workshop/Threads.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Kit/DIFluidDraw.h"
#include "Net/UnrealNetwork.h"
#include "ProceduralMeshComponent.h"

ADIFillerCap::ADIFillerCap()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
}

void ADIFillerCap::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIFillerCap, OwnerTruck);
	DOREPLIFETIME(ADIFillerCap, PointId);
	DOREPLIFETIME(ADIFillerCap, OffAt);
	DOREPLIFETIME(ADIFillerCap, OffFrom);
	DOREPLIFETIME(ADIFillerCap, OffUp);
}

FName ADIFillerCap::KindOf(EDIServicePoint P)
{
	switch (P)
	{
	case EDIServicePoint::FuelCap: return TEXT("fuelCap");
	case EDIServicePoint::RadCap: return TEXT("radCap");
	case EDIServicePoint::OilCap: return TEXT("oilCap");
	default: return NAME_None;
	}
}

EDIServicePoint ADIFillerCap::PointOf(FName Kind)
{
	if (Kind == TEXT("fuelCap")) return EDIServicePoint::FuelCap;
	if (Kind == TEXT("radCap")) return EDIServicePoint::RadCap;
	if (Kind == TEXT("oilCap")) return EDIServicePoint::OilCap;
	return EDIServicePoint::None;
}

float ADIFillerCap::RadiusOf(EDIServicePoint P)
{
	// Dead Iron's caps (liveParts.ts): the tank's 5.8 cm, the radiator's 5, the oil filler's 4.5.
	return P == EDIServicePoint::FuelCap ? 5.8f : (P == EDIServicePoint::OilCap ? 4.5f : 5.f);
}

FLinearColor ADIFillerCap::ColourOf(EDIServicePoint P)
{
	// Brass, the oil filler's a brighter gold (liveParts.ts 0xa8873a, 0xd8962a).
	return P == EDIServicePoint::OilCap ? FLinearColor::FromSRGBColor(FColor(0xd8, 0x96, 0x2a)) : FLinearColor::FromSRGBColor(FColor(0xa8, 0x87, 0x3a));
}

double ADIFillerCap::Now() const
{
	const UWorld* W = GetWorld();
	const AGameStateBase* GS = W ? W->GetGameState() : nullptr;
	return GS ? GS->GetServerWorldTimeSeconds() : (W ? W->GetTimeSeconds() : 0.0);
}

void ADIFillerCap::HostSetFrom(AActor* InTruck, EDIServicePoint InPoint, const FVector& From, const FVector& Up, bool bAnimate)
{
	if (!HasAuthority()) return;
	OwnerTruck = InTruck;
	PointId = uint8(InPoint);
	OffFrom = From;
	OffUp = Up.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	OffAt = bAnimate ? Now() : -100.0;
}

bool ADIFillerCap::Animating() const { return Now() - OffAt < double(UnscrewTime + ToHandTime); }

void ADIFillerCap::BuildShape()
{
	const FName K = Kind();
	if (!Mesh || K.IsNone() || DrawnFor == K) return;
	const EDIServicePoint P = PointOf(K);
	if (P == EDIServicePoint::None)
	{
		Super::BuildShape();
		return;
	}
	DrawnFor = K;
	const float R = RadiusOf(P);
	Height = float(DeadIronFluid::CapHeight(R));
	// The root: a short cylinder round it, for its collision and the put-down square; never seen.
	if (UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"))) Mesh->SetStaticMesh(Cyl);
	Mesh->SetWorldScale3D(FVector(R * 2.f / 100.f, R * 2.f / 100.f, Height / 100.f));
	Mesh->SetVisibility(false);
	Mesh->SetCastShadow(false);
	if (GetNetMode() == NM_DedicatedServer) return;
	CapLook = DIFluidDraw::Make(this, Mesh, DIFluidDraw::CapOf(R), DIFluidDraw::Solid(this, ColourOf(P)), TEXT("CapLook"));
	if (CapLook)
	{
		CapLook->SetUsingAbsoluteScale(true);
		CapLook->SetCastShadow(true);
		CapLook->SetWorldTransform(RestPose());
	}
}

FTransform ADIFillerCap::RestPose() const
{
	// Its underside's middle: half its height under the box's middle.
	const FTransform Box = Mesh->GetComponentTransform();
	return FTransform(Box.GetRotation(), Box.GetLocation() - Box.GetRotation().RotateVector(FVector(0, 0, Height * 0.5f)), FVector::OneVector);
}

FVector ADIFillerCap::DrawnAt() const { return CapLook ? CapLook->GetComponentLocation() : GetActorLocation(); }

void ADIFillerCap::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!CapLook || !Mesh) return;
	const FTransform Rest = RestPose();
	const float T = float(Now() - OffAt);
	if (T < 0.f || T >= UnscrewTime + ToHandTime)
	{
		CapLook->SetWorldTransform(Rest);
		return;
	}
	// Unscrewing on her neck: a turn and a half the undoing way, rising off its thread; then up to the hand.
	const FVector Up = FVector(OffUp).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	const FQuat Seat = FRotationMatrix::MakeFromZ(Up).ToQuat();
	const float U = FMath::Clamp(T / UnscrewTime, 0.f, 1.f);
	// (Unscrewing: anticlockwise seen from above, a right-hand thread. Sim/Workshop/Threads.h.)
	const FQuat Turned = FQuat(Up, float(DeadIronWorkshop::TurnAngleUE(DeadIronWorkshop::EThreadWay::Undo, 2.f * PI * Turns * U))) * Seat;
	const FTransform OnNeck(Turned, FVector(OffFrom) + Up * (Rise * U), FVector::OneVector);
	if (T < UnscrewTime)
	{
		CapLook->SetWorldTransform(OnNeck);
		return;
	}
	const float A = FMath::SmoothStep(0.f, 1.f, (T - UnscrewTime) / ToHandTime);
	FTransform X;
	X.Blend(OnNeck, Rest, A);
	X.SetScale3D(FVector::OneVector);
	CapLook->SetWorldTransform(X);
}
