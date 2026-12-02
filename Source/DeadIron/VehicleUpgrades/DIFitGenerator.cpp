#include "VehicleUpgrades/DIFitGenerator.h"

#include "Components/BoxComponent.h"
#include "Net/UnrealNetwork.h"

ADIFitGenerator::ADIFitGenerator()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicateMovement(true);
	Tags.Add(FName(TEXT("DIGenerator")));
	// (Its place is its foot's middle; the box stands on it, where a look at it lands.)
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->InitBoxExtent(FVector(HalfAcross, HalfAlong, Height / 2.f));
	Box->SetupAttachment(Root);
	Box->SetRelativeLocation(FVector(0.f, 0.f, Height / 2.f));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetCollisionResponseToAllChannels(ECR_Ignore);
	Box->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Box->SetHiddenInGame(true);
	Box->SetCanEverAffectNavigation(false);
}

void ADIFitGenerator::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIFitGenerator, Key);
}
