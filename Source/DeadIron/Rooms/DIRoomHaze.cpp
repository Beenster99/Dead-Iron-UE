#include "Rooms/DIRoomHaze.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

ADIRoomHaze::ADIRoomHaze()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	Puffs = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Haze"));
	Puffs->SetMobility(EComponentMobility::Movable);
	Puffs->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Puffs->SetCastShadow(false);
	Puffs->bDisableCollision = true;
	Puffs->NumCustomDataFloats = 4;
	Puffs->ComponentTags.Add(TEXT("DINotGround"));
	RootComponent = Puffs;
	Tags.Add(TEXT("DINotGround"));
}

void ADIRoomHaze::BeginPlay()
{
	Super::BeginPlay();
	if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"))) Puffs->SetStaticMesh(M);
	UMaterialInterface* PM = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Rooms/M_JetPuff.M_JetPuff"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (PM) Puffs->SetMaterial(0, PM);
	else Puffs->DestroyComponent();   // (no material: no haze, rather than grey balls)
	Place();
}

void ADIRoomHaze::SetBox(const FVector& Lo, const FVector& Hi)
{
	BoxLo = Lo;
	BoxHi = Hi;
	Place();
}

void ADIRoomHaze::Place()
{
	if (!IsValid(Puffs) || !Puffs->GetStaticMesh()) return;
	Puffs->ClearInstances();
	// Two rows of three, filling the room, each a puff a bit wider than its share so they blend.
	const FVector Size = BoxHi - BoxLo;
	for (int32 I = 0; I < 3; ++I)
		for (int32 J = 0; J < 2; ++J)
		{
			const FVector At(BoxLo.X + Size.X * (I + 0.5) / 3.0, BoxLo.Y + Size.Y * (J + 0.5) / 2.0, BoxLo.Z + Size.Z * 0.45);
			const double R = FMath::Max(Size.X / 3.0, Size.Y / 2.0) * 0.8;
			Puffs->AddInstance(FTransform(FQuat::Identity, At, FVector(R / 50.0, R / 50.0, Size.Z * 0.55 / 50.0)), false);
		}
	Puffs->SetVisibility(false);
	Shown = -1.f;
}

void ADIRoomHaze::Show(float Dust, float Mist, bool bPaintRoom)
{
	if (!IsValid(Puffs) || Puffs->GetInstanceCount() == 0) return;
	const float A = FMath::Clamp(Dust * 0.5f + Mist * 0.3f, 0.f, 0.6f);
	if (FMath::Abs(A - Shown) < 0.004f) return;
	Shown = A;
	const FLinearColor C = Dust >= Mist || !bPaintRoom ? FLinearColor(0.6f, 0.56f, 0.48f) : FLinearColor(0.75f, 0.75f, 0.75f);
	for (int32 I = 0; I < Puffs->GetInstanceCount(); ++I)
	{
		Puffs->SetCustomDataValue(I, 0, C.R, false);
		Puffs->SetCustomDataValue(I, 1, C.G, false);
		Puffs->SetCustomDataValue(I, 2, C.B, false);
		Puffs->SetCustomDataValue(I, 3, A, false);
	}
	Puffs->MarkRenderStateDirty();
	Puffs->SetVisibility(A > 0.01f);
}
