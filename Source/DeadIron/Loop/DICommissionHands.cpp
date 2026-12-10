#include "Loop/DICommissionHands.h"

#include "Engine/World.h"
#include "Game/DIKeys.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Loop/DICommissionSheet.h"
#include "Loop/DICommissionSubsystem.h"
#include "UI/DIPrompts.h"
#include "Vehicle/DITruck.h"

#define DI_PRESSED(A) (FDIKeys::Any(EDIKey::A, [this](const FKey& InKey) { return Pressed(InKey); }) || FDIKeys::PadJust(LocalPC(), EDIKey::A))

const FName UDICommissionHands::By(TEXT("commission"));

namespace DICommissionHandsDetail
{
constexpr float Reach = 450.f;   // how far a look reaches the truck to hand over (cm)
constexpr float Near = 900.f;    // the host takes a hand-over from this near the truck (cm)
} // namespace DICommissionHandsDetail
using namespace DICommissionHandsDetail;

UDICommissionHands::UDICommissionHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (Before the kit's look, as the strap hands: Docs/Kit.md ClaimAim.)
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	SetIsReplicatedByDefault(true);
}

APlayerController* UDICommissionHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

bool UDICommissionHands::Pressed(const FKey& K) const
{
	const APlayerController* P = LocalPC();
	return P && P->WasInputKeyJustPressed(K);
}

void UDICommissionHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bOrdered)
		if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner()))
		{
			bOrdered = true;
			K->PrimaryComponentTick.AddPrerequisite(this, PrimaryComponentTick);
		}
	Aimed = nullptr;
	if (LocalPC()) Local();
}

void UDICommissionHands::Local()
{
	APlayerController* PC = LocalPC();
	APawn* Me = Cast<APawn>(GetOwner());
	UDIKitComponent* K = UDIKitComponent::Of(Me);
	if (!PC || !Me || !K || PC->bShowMouseCursor || K->PanelOpen() || !K->HandsEmpty()) return;
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DICommissionLook), false, Me);
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Look.Vector() * Reach, ECC_Visibility, Q)) return;
	ADITruck* T = Cast<ADITruck>(Hit.GetActor());
	const UDICommissionSheet* S = UDICommissionSheet::Of(T);
	if (!T || !S || !S->Ready()) return;
	Aimed = T;
	K->ClaimAim(FMath::Max(0.f, Hit.Distance - 1.f), By);
	K->SetPrompt(FString::Printf(TEXT("%s: hand the %s over to %s for %s pounds"), *FDIPrompts::Key(EDIKey::Work), *T->KindTitle(), *S->ReadyTo(), *FString::FormatAsNumber(S->Price())));
	if (DI_PRESSED(Work))
	{
		K->TakeWorkPress(By);
		ServerHandOver(T);
	}
}

void UDICommissionHands::ServerHandOver_Implementation(ADITruck* Truck)
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDICommissionSubsystem* C = UDICommissionSubsystem::Get(this);
	if (!Who || !Truck || !C) return;
	if (FVector::Dist(Who->GetActorLocation(), Truck->GetActorLocation()) > Near) return ClientSay(TEXT("Too far from it to hand it over"));
	FString Said;
	C->HostHandOver(Truck, Who, Said);
	if (!Said.IsEmpty()) ClientSay(Said);
}

void UDICommissionHands::ClientSay_Implementation(const FString& S)
{
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S, 5.f);
}
