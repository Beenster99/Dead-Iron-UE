#include "Cargo/DIStrapHands.h"

#include "Cargo/DICargoComponent.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "Game/DIKeys.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Haul/DIHaulSubsystem.h"
#include "Haul/DITruckRamps.h"
#include "Gear/DIGearSubsystem.h"
#include "Gear/DILoadSpace.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "UI/DIPrompts.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIWorkshopHands.h"

#define DI_PRESSED(A) (FDIKeys::Any(EDIKey::A, [this](const FKey& InKey) { return Pressed(InKey); }) || FDIKeys::PadJust(LocalPC(), EDIKey::A))

const FName UDIStrapHands::By(TEXT("cargo"));

namespace DIStrapHandsDetail
{
constexpr float Reach = 320.f;   // how far a look reaches a load to strap (cm)

// What the load is called in the prompt.
FString NameOf(const UObject* Ctx, const AActor* A)
{
	if (const ADILoosePart* L = Cast<ADILoosePart>(A)) return L->Label().ToLower();
	if (const ADIKitItem* I = Cast<ADIKitItem>(A)) return I->Label().ToLower();
	if (const UDIGearSubsystem* G = UDIGearSubsystem::Get(Ctx))
		if (G->KindOf(A)) return G->Label(A).ToLower();
	return TEXT("load");
}
} // namespace DIStrapHandsDetail
using namespace DIStrapHandsDetail;

UDIStrapHands::UDIStrapHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (Before the kit's and the workshop's look: Docs/Kit.md ClaimAim. The kit is made to tick after it.)
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	SetIsReplicatedByDefault(true);
}

APlayerController* UDIStrapHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

bool UDIStrapHands::Pressed(const FKey& K) const
{
	const APlayerController* P = LocalPC();
	return P && P->WasInputKeyJustPressed(K);
}

void UDIStrapHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bOrdered)
		if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner()))
		{
			bOrdered = true;
			K->PrimaryComponentTick.AddPrerequisite(this, PrimaryComponentTick);
		}
	Thing = nullptr;
	Cargo = nullptr;
	WheelTruck = nullptr;
	WheelAim = -1;
	if (LocalPC()) Local();
}

void UDIStrapHands::Local()
{
	APlayerController* PC = LocalPC();
	APawn* Me = Cast<APawn>(GetOwner());
	UDIKitComponent* K = UDIKitComponent::Of(Me);
	if (!PC || !Me || !K || PC->bShowMouseCursor || K->PanelOpen()) return;
	const ADIKitItem* InHand = K->Carrying();
	const bool bStrapInHand = InHand && InHand->Kind() == UDICargoComponent::StrapKind;
	const bool bEmpty = K->HandsEmpty();
	if (!bStrapInHand && !bEmpty) return;
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIStrapLook), false, Me);
	if (InHand) Q.AddIgnoredActor(InHand);
	FHitResult Hit;
	if (!FDILoadSpace::LookThrough(GetWorld(), Eye, Eye + Look.Vector() * Reach, ECC_Visibility, Q, Hit)) return;
	if (LocalWheel(K, Hit, bStrapInHand, bEmpty)) return;
	AActor* A = Hit.GetActor();
	ADITruck* T = FDILoadSpace::RidesOn(A);
	UDICargoComponent* C = UDICargoComponent::Of(T);
	if (!A || !C) return;
	const bool bStrapped = C->IsStrapped(A);
	if (bStrapInHand && !bStrapped && C->CanStrap(A))
	{
		Thing = A;
		Cargo = C;
		// (A hair nearer than the load itself, so the hands that would pick it up yield.)
		K->ClaimAim(FMath::Max(0.f, Hit.Distance - 1.f), By);
		K->SetPrompt(FString::Printf(TEXT("%s: strap the %s down with the ratchet strap"), *FDIPrompts::Key(EDIKey::Work), *NameOf(this, A)));
		if (DI_PRESSED(Work))
		{
			K->TakeWorkPress(By);
			ServerStrap(C, A);
		}
		return;
	}
	if (bEmpty && bStrapped)
	{
		Thing = A;
		Cargo = C;
		K->ClaimAim(FMath::Max(0.f, Hit.Distance - 1.f), By);
		K->SetPrompt(FString::Printf(TEXT("%s: undo the ratchet strap over the %s"), *FDIPrompts::Key(EDIKey::Work), *NameOf(this, A)));
		if (DI_PRESSED(Work))
		{
			K->TakeWorkPress(By);
			ServerUnstrap(C, A);
		}
	}
}

bool UDIStrapHands::LocalWheel(UDIKitComponent* K, const FHitResult& Hit, bool bStrapInHand, bool bEmpty)
{
	ADITruck* T = Cast<ADITruck>(Hit.GetActor());
	const UDITruckRamps* R = T ? UDITruckRamps::Carrying(this, T) : nullptr;
	if (!R || !R->HasLashRings()) return false;
	// The wheel whose tyre the look lands on (within its radius and a little of its hub).
	int32 Best = -1;
	double BestD = 1e9;
	const TArray<FDIDrawnWheel>& W = T->Wheels();
	for (int32 i = 0; i < W.Num(); i++)
	{
		const double D = FVector::Dist(Hit.ImpactPoint, W[i].Hub);
		if (D < W[i].Radius * 100.0 + 15.0 && D < BestD)
		{
			BestD = D;
			Best = i;
		}
	}
	if (Best < 0) return false;
	const bool bStrapped = R->WheelStrapped(Best);
	if (!(bStrapInHand && !bStrapped) && !(bEmpty && bStrapped)) return false;
	WheelTruck = T;
	WheelAim = Best;
	K->ClaimAim(FMath::Max(0.f, Hit.Distance - 1.f), By);
	K->SetPrompt(bStrapped ? FString::Printf(TEXT("%s: undo the ratchet strap over this wheel"), *FDIPrompts::Key(EDIKey::Work))
	                       : FString::Printf(TEXT("%s: strap this wheel down to the bed's rings with the ratchet strap"), *FDIPrompts::Key(EDIKey::Work)));
	if (DI_PRESSED(Work))
	{
		K->TakeWorkPress(By);
		ServerStrapWheel(T, Best, !bStrapped);
	}
	return true;
}

FString UDIStrapHands::HostStrapWheel(ADITruck* Truck, int32 Wheel, bool bOn)
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIKitComponent* K = UDIKitComponent::Of(Who);
	UDIHaulSubsystem* Haul = UDIHaulSubsystem::Get(this);
	if (!Who || !K || !Haul || !IsValid(Truck)) return TEXT("Nothing to strap");
	const TArray<FDIDrawnWheel>& W = Truck->Wheels();
	if (W.IsValidIndex(Wheel) && FVector::Dist(Who->GetActorLocation(), W[Wheel].Hub) > 400.f) return TEXT("Too far away to reach that wheel");
	if (bOn)
	{
		if (!K->HostUsePacked(UDICargoComponent::StrapKind)) return TEXT("You need a ratchet strap (the Shed Shop sells them)");
		const FString Why = Haul->HostStrap(Truck, Wheel, true);
		if (!Why.IsEmpty()) K->HostAddPacked(UDICargoComponent::StrapKind);
		return Why;
	}
	const FString Why = Haul->HostStrap(Truck, Wheel, false);
	if (!Why.IsEmpty()) return Why;
	FString Full;
	if (!K->HostAddPacked(UDICargoComponent::StrapKind, &Full))
		ADIKitItem::SpawnKind(GetWorld(), UDICargoComponent::StrapKind, FTransform(Who->GetActorLocation() + Who->GetActorForwardVector() * 40.f - FVector(0, 0, Who->GetSimpleCollisionHalfHeight() - 5.f)));
	return FString();
}

void UDIStrapHands::ServerStrapWheel_Implementation(ADITruck* Truck, int32 Wheel, bool bOn)
{
	const FString Why = HostStrapWheel(Truck, Wheel, bOn);
	if (!Why.IsEmpty()) ClientSay(Why);
}

void UDIStrapHands::ServerStrap_Implementation(UDICargoComponent* On, AActor* Load)
{
	APawn* Who = Cast<APawn>(GetOwner());
	if (!On || !Load || !Who) return;
	const FString Why = On->HostStrap(Who, Load);
	if (!Why.IsEmpty()) ClientSay(Why);
}

void UDIStrapHands::ServerUnstrap_Implementation(UDICargoComponent* On, AActor* Load)
{
	APawn* Who = Cast<APawn>(GetOwner());
	if (!On || !Load || !Who) return;
	if (FVector::Dist(Who->GetActorLocation(), Load->GetActorLocation()) > 400.f) return ClientSay(TEXT("Too far away to undo the strap"));
	const FString Why = On->HostUnstrap(Who, Load);
	if (!Why.IsEmpty()) ClientSay(Why);
}

void UDIStrapHands::ClientSay_Implementation(const FString& S)
{
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S);
}
