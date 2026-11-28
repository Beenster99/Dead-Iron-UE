#include "Severity/DISeverityHands.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kit/DIKitComponent.h"
#include "Severity/DISeveritySubsystem.h"
#include "Vehicle/DITruck.h"

UDISeverityHands::UDISeverityHands() { SetIsReplicatedByDefault(true); }

UDISeverityHands* UDISeverityHands::Of(const AActor* Pawn) { return Pawn ? Pawn->FindComponentByClass<UDISeverityHands>() : nullptr; }

void UDISeverityHands::ServerReport_Implementation(ADITruck* Truck, uint8 Cls)
{
	UDISeveritySubsystem* S = UDISeveritySubsystem::Get(this);
	if (!S || !Truck) return;
	FString Why;
	const bool bTaken = S->HostReport(Truck, Cls, Cast<APawn>(GetOwner()), &Why);
	ClientSaid(bTaken ? FString() : Why);
}

void UDISeverityHands::ClientSaid_Implementation(const FString& S)
{
	Said = S;
	SaidAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (!S.IsEmpty())
		if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S);
}
