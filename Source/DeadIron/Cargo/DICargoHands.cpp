#include "Cargo/DICargoHands.h"

#include "Cargo/DICargoComponent.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kit/DIKitComponent.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIWorkshopHands.h"

UDICargoHands::UDICargoHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (After the kit's own tick, which clears the line other areas add to its prompt.)
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

APlayerController* UDICargoHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

void UDICargoHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (LocalPC()) Local();
}

void UDICargoHands::Local()
{
	Aim = nullptr;
	APlayerController* PC = LocalPC();
	const AActor* Me = GetOwner();
	const UDIWorkshopHands* W = Me ? Me->FindComponentByClass<UDIWorkshopHands>() : nullptr;
	UDIKitComponent* K = UDIKitComponent::Of(Me);
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	const ADILoosePart* L = W ? W->Carrying() : nullptr;
	if (!PC || !L || !K || !Trucks || PC->bShowMouseCursor || K->PanelOpen()) return;
	const FVector Feet = Me->GetActorLocation();
	double Best = UDICargoComponent::Reach;
	for (ADITruck* T : Trucks->All())
	{
		UDICargoComponent* C = IsValid(T) ? UDICargoComponent::Of(T) : nullptr;
		if (!C) continue;
		double D = 0;
		C->LoadPoint(Feet, D);
		if (D < Best)
		{
			Best = D;
			Aim = C;
		}
	}
	UDICargoComponent* C = Aim.Get();
	if (!C) return;
	if (!C->Open()) K->SetPrompt(TEXT("Her rear doors are shut: open one to put it in"));
	else K->SetPrompt(FString::Printf(TEXT("J: put the %s in %s"), *L->Label().ToLower(), *C->FloorWord()));
	if (PC->WasInputKeyJustPressed(EKeys::J)) ServerStow(C);
}

void UDICargoHands::ServerStow_Implementation(UDICargoComponent* Cargo)
{
	APawn* Who = Cast<APawn>(GetOwner());
	if (!Cargo || !Who) return;
	double D = 0;
	Cargo->LoadPoint(Who->GetActorLocation(), D);
	if (D > UDICargoComponent::HostNear)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] cargo hands: %s too far from %s (%.0f cm)"), *Who->GetName(), *Cargo->GetOwner()->GetName(), D);
		return;
	}
	const FString Why = Cargo->HostStow(Who);
	if (!Why.IsEmpty()) ClientSay(Why);
}

void UDICargoHands::ClientSay_Implementation(const FString& S)
{
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S);
}
