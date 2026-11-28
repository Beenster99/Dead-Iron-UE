#include "Game/DITitlePawn.h"

#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"

ADITitlePawn::ADITitlePawn()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetRootComponent());
	Camera->SetFieldOfView(60.f);
}

void ADITitlePawn::BeginPlay()
{
	Super::BeginPlay();
	// Turn round the point the start looks at, 25 m ahead of it, from where it stands.
	Centre = GetActorLocation() + GetActorForwardVector() * 2500.f;
	Centre.Z = GetActorLocation().Z - 600.f;
	const FVector Offset = GetActorLocation() - Centre;
	Angle = FMath::Atan2(Offset.Y, Offset.X);
}

void ADITitlePawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Angle += DeltaSeconds * 0.03f;   // a full turn in about three and a half minutes
	const FVector Flat = GetActorLocation() - Centre;
	const float Radius = FVector(Flat.X, Flat.Y, 0.f).Size();
	const FVector Pos = Centre + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, Flat.Z);
	SetActorLocationAndRotation(Pos, (Centre - Pos).Rotation());
}
