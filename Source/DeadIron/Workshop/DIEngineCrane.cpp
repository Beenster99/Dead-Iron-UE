#include "Workshop/DIEngineCrane.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "Workshop/DILoosePart.h"

namespace DIEngineCraneDetail
{
// The boom's tip ahead of the base's middle (cm): the hook hangs there.
constexpr float Reach = 120.f;
// Where the pusher stands behind it, holding the handle.
const FVector HandleBehind(-150.f, 0.f, -90.f);
}
using namespace DIEngineCraneDetail;

ADIEngineCrane::ADIEngineCrane()
{
	bReplicates = true;
	SetReplicatingMovement(true);
	PrimaryActorTick.bCanEverTick = true;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	auto Piece = [&](const TCHAR* Name, UStaticMesh* M, const FVector& At, const FVector& Scale, const FRotator& Rot = FRotator::ZeroRotator)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Root);
		if (M) C->SetStaticMesh(M);
		C->SetRelativeLocation(At);
		C->SetRelativeRotation(Rot);
		C->SetRelativeScale3D(Scale);
		return C;
	};
	UStaticMesh* CubeM = Cube.Succeeded() ? Cube.Object : nullptr;
	UStaticMesh* CylM = Cylinder.Succeeded() ? Cylinder.Object : nullptr;
	// The engine cube is 1 m a side, the cylinder 1 m across and tall, both about their middles. Pieces
	// stand a few mm apart where they meet so no two faces share a plane.
	Base = Piece(TEXT("Base"), CubeM, FVector(40.f, 0.f, 6.f), FVector(1.6f, 0.9f, 0.1f));
	Mast = Piece(TEXT("Mast"), CubeM, FVector(-30.f, 0.f, 11.3f + 115.f), FVector(0.1f, 0.1f, 2.3f));
	Boom = Piece(TEXT("Boom"), CubeM, FVector(45.f, 0.f, TipHeight - 3.f), FVector(1.6f, 0.08f, 0.08f));
	Chain = Piece(TEXT("Chain"), CylM, FVector(Reach, 0.f, TipHeight - 40.f), FVector(0.02f, 0.02f, 0.6f));
	Base->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Mast->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Boom->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Chain->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Hook = CreateDefaultSubobject<USceneComponent>(TEXT("Hook"));
	Hook->SetupAttachment(Root);
	OnRep_Drop();
}

void ADIEngineCrane::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIEngineCrane, HookDrop);
	DOREPLIFETIME(ADIEngineCrane, PushedBy);
	DOREPLIFETIME(ADIEngineCrane, Hung);
}

void ADIEngineCrane::OnRep_Drop()
{
	const float Z = TipHeight - 6.f - HookDrop;
	if (Hook) Hook->SetRelativeLocation(FVector(Reach, 0.f, Z));
	if (Chain)
	{
		Chain->SetRelativeLocation(FVector(Reach, 0.f, Z + HookDrop * 0.5f));
		Chain->SetRelativeScale3D(FVector(0.02f, 0.02f, FMath::Max(0.02f, HookDrop / 100.f)));
	}
}

void ADIEngineCrane::HostPush(APawn* Who)
{
	if (!HasAuthority() || !Who || PushedBy) return;
	PushedBy = Who;
}

void ADIEngineCrane::HostLetGo()
{
	if (!HasAuthority()) return;
	PushedBy = nullptr;
}

void ADIEngineCrane::HostWinch(float Rate, float Dt)
{
	if (!HasAuthority()) return;
	HookDrop = FMath::Clamp(HookDrop + Rate * Dt, 0.f, MostDrop);
	OnRep_Drop();
}

void ADIEngineCrane::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority() || !PushedBy) return;
	// Pushed by its handle: it rolls to stay in front of whoever has it, turned their way, on the floor.
	const FRotator Yaw(0.f, PushedBy->GetActorRotation().Yaw, 0.f);
	const FVector Want = PushedBy->GetActorLocation() - Yaw.RotateVector(HandleBehind);
	const FVector Now = GetActorLocation();
	const float K = FMath::Clamp(DeltaSeconds * 8.f, 0.f, 1.f);
	SetActorLocationAndRotation(FMath::Lerp(Now, Want, K), FMath::RInterpTo(GetActorRotation(), Yaw, DeltaSeconds, 6.f), true);
}
