#include "VehicleUpgrades/DIFieldPress.h"

#include "Components/BoxComponent.h"

ADIFieldPress::ADIFieldPress()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicateMovement(true);
	Tags.Add(FName(TEXT("DIBodyPress")));
	// (Its place is where the shed press's floor would be: its bed is 100.6 cm above, as
	// UDIRepairSubsystem::BedOf has it. The box stands over the bed, where a look at it lands.)
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->InitBoxExtent(FVector(HalfAcross, HalfAlong, 18.f));
	Box->SetupAttachment(Root);
	Box->SetRelativeLocation(FVector(0.f, 0.f, BedHeight + 12.f));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetCollisionResponseToAllChannels(ECR_Ignore);
	Box->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Box->SetHiddenInGame(true);
	Box->SetCanEverAffectNavigation(false);
}
