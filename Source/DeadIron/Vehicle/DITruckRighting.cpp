#include "Vehicle/DITruckRighting.h"
#include "UI/DIPrompts.h"

#include "Game/DIKeys.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"

UDITruckRighting::UDITruckRighting()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (After the kit's own tick, which clears the line other areas add to its prompt.)
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

void UDITruckRighting::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const APawn* Me = Cast<APawn>(GetOwner());
	APlayerController* PC = Me ? Cast<APlayerController>(Me->GetController()) : nullptr;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!PC || !PC->IsLocalController() || !Trucks || PC->bShowMouseCursor) return;
	UDIKitComponent* K = UDIKitComponent::Of(Me);
	if (K && K->PanelOpen()) return;
	// The nearest truck lying over within reach.
	ADITruck* Best = nullptr;
	double BestD = Reach;
	for (ADITruck* T : Trucks->All())
	{
		if (!IsValid(T) || !T->IsOver()) continue;
		const double D = FVector::Dist(T->GetActorLocation(), Me->GetActorLocation());
		if (D < BestD)
		{
			BestD = D;
			Best = T;
		}
	}
	if (!Best) return;
	if (K) K->SetPrompt(FString::Printf(TEXT("%s: stand the truck back on her wheels"), *FDIPrompts::Key(EDIKey::RightTruck)));
	if (FDIKeys::Just(PC, EDIKey::RightTruck)) ServerRight(Best);
}

void UDITruckRighting::ServerRight_Implementation(ADITruck* Truck)
{
	const AActor* Me = GetOwner();
	if (!IsValid(Truck) || !Me || !Truck->IsOver()) return;
	if (FVector::Dist(Truck->GetActorLocation(), Me->GetActorLocation()) > Reach * 1.5f) return;
	Truck->RightHer();
}
