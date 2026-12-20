#include "Bike/DIBikeHands.h"

#include "Bike/DIBike.h"
#include "Bike/DIBikeSubsystem.h"
#include "Engine/World.h"
#include "Game/DIKeys.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "UI/DIPrompts.h"

UDIBikeHands::UDIBikeHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (After the kit's own tick, which clears the prompt line, as the other hands: Docs/Kit.md.)
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	SetIsReplicatedByDefault(true);
}

UDIBikeHands* UDIBikeHands::Of(const AActor* Owner) { return Owner ? Owner->FindComponentByClass<UDIBikeHands>() : nullptr; }

APlayerController* UDIBikeHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

void UDIBikeHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner()); K && !bKitFirst)
	{
		bKitFirst = true;
		AddTickPrerequisiteComponent(K);
	}
	if (LocalPC()) Local();
}

void UDIBikeHands::Local()
{
	APlayerController* PC = LocalPC();
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	UDIBikeSubsystem* Bikes = UDIBikeSubsystem::Get(this);
	if (!PC || !K || !Bikes || PC->bShowMouseCursor || K->PanelOpen()) return;
	const FVector Feet = GetOwner()->GetActorLocation();
	// [M3] Just thrown off one: the Board key puts them back on it (ADICharacter::ServerBoard, ADIBike::RespawnOn).
	for (ADIBike* B : Bikes->All())
	{
		if (!IsValid(B) || !B->CanRespawn(Cast<APawn>(GetOwner()))) continue;
		K->SetPrompt(FString::Printf(TEXT("%s: back on the %s"), *FDIPrompts::Key(EDIKey::Board), *B->DisplayName()));
		return;
	}
	// By a bike's seat: what the Board key does.
	for (ADIBike* B : Bikes->All())
	{
		if (!IsValid(B) || B->HasRider() || !B->InReach(Feet)) continue;
		const FString Board = FDIPrompts::Key(EDIKey::Board);
		K->SetPrompt(B->IsDown() ? FString::Printf(TEXT("%s: pick the %s up"), *Board, *B->DisplayName())
								 : FString::Printf(TEXT("%s: ride the %s"), *Board, *B->DisplayName()));
		return;
	}
	// In the lean-to, empty-handed: the first bike that is out, fetched home by a click.
	FBox Box;
	if (!K->HandsEmpty() || !Bikes->LeanToBox(Box) || !Box.IsInsideOrOn(Feet)) return;
	for (ADIBike* B : Bikes->All())
	{
		FVector Home;
		float Yaw = 0.f;
		if (!IsValid(B) || B->HasRider() || !Bikes->LeanToPlace(B->BikeId, Home, Yaw)) continue;
		if (FVector::Dist2D(Home, B->GetActorLocation()) < AwayCm) continue;
		const FString Use = FDIPrompts::Key(EDIKey::Work);
		K->ClaimAim(150.f, TEXT("bikes"));
		K->SetPrompt(FString::Printf(TEXT("%s: fetch the %s back to the lean-to (tank filled)"), *Use, *B->DisplayName()));
		if (FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work))
		{
			K->TakeWorkPress(TEXT("bikes"));
			ServerFetch(B);
		}
		return;
	}
}

void UDIBikeHands::ServerFetch_Implementation(ADIBike* Bike)
{
	UDIBikeSubsystem* Bikes = UDIBikeSubsystem::Get(this);
	FBox Box;
	if (!Bike || !Bikes || !Bikes->LeanToBox(Box) || !Box.ExpandBy(150.0).IsInsideOrOn(GetOwner()->GetActorLocation())) return;
	if (Bikes->HostSendHome(Bike)) Tell(FString::Printf(TEXT("The %s is back in the lean-to"), *Bike->DisplayName()));
}

void UDIBikeHands::Tell(const FString& S) { ClientSay(S); }

void UDIBikeHands::ClientSay_Implementation(const FString& S)
{
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S, 3.f);
}
