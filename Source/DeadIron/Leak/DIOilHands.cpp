#include "Leak/DIOilHands.h"

#include "Engine/World.h"
#include "Game/DIKeys.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Leak/DILeakSubsystem.h"
#include "Leak/DIOilLook.h"
#include "TruckSound/DITruckSound.h"
#include "UI/DIPrompts.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopSubsystem.h"

const FName UDIOilHands::Claim(TEXT("oil"));

namespace DIOilHandsDetail
{
const FName Rag(TEXT("rag")), Degreaser(TEXT("degreaser"));

// The engine piece of a truck the look meets first, within Reach (her part meshes have no collision:
// each truck's own triangles, as the workshop picks them).
struct FLooked
{
	TWeakObjectPtr<ADITruck> Truck;
	TWeakObjectPtr<UDITeardownComponent> Teardown;
	FName Part;
	float Dist = 0.f;
};

FLooked PieceLooked(const UObject* Ctx, const FVector& Eye, const FVector& Dir, float Reach)
{
	FLooked Out;
	double Best = Reach;
	if (const UDIWorkshopSubsystem* W = UDIWorkshopSubsystem::Get(Ctx))
		for (const TWeakObjectPtr<UDITeardownComponent>& WT : W->All())
		{
			UDITeardownComponent* T = WT.Get();
			ADITruck* Tk = T ? Cast<ADITruck>(T->GetOwner()) : nullptr;
			if (!Tk || FVector::DistSquared(Tk->GetActorLocation(), Eye) > FMath::Square(1500.0)) continue;
			double D = 0;
			const FName P = T->PartAt(Eye, Dir, Best, D);
			if (P.IsNone() || D >= Best) continue;
			// (Whatever is nearer, the bonnet or a wing, hides the engine behind it.)
			Best = D;
			Out = FLooked();
			if (!DIOilLook::PieceAt(Tk, P).IsNone())
			{
				Out.Truck = Tk;
				Out.Teardown = T;
				Out.Part = P;
				Out.Dist = float(D);
			}
		}
	return Out;
}
} // namespace DIOilHandsDetail
using namespace DIOilHandsDetail;

UDIOilHands::UDIOilHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (After the kit's own tick, which clears its prompt line; before the carry hands'.)
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

APlayerController* UDIOilHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

void UDIOilHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (LocalPC()) Local(DeltaTime);
}

void UDIOilHands::Local(float Dt)
{
	APlayerController* PC = LocalPC();
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	const FName Tool = K ? K->InHand() : NAME_None;
	if (!PC || !K || PC->bShowMouseCursor || K->PanelOpen() || (Tool != Rag && Tool != Degreaser))
	{
		Held = 0.f;
		bHeldDone = false;
		return;
	}
	const bool bWorkJust = FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work);
	const bool bWorkDown = FDIKeys::Down(PC, EDIKey::Work) || FDIKeys::PadDown(PC, EDIKey::Work);
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const FLooked L = PieceLooked(this, Eye, Look.Vector(), Reach);
	ADITruck* T = L.Truck.Get();
	if (!T)
	{
		Held = 0.f;
		bHeldDone = false;
		return;
	}
	K->ClaimAim(L.Dist, Claim);
	if (K->ClaimedBy() != Claim) return;
	const FString What = DIPartShapes::Label(T->Kind, L.Part).ToLower();
	const FString Work = FDIPrompts::Key(EDIKey::Work);
	if (Tool == Rag)
	{
		K->SetPrompt(FString::Printf(TEXT("Rag: her %s   %s: wipe it clean"), *What, *Work));
		if (bWorkJust && !K->WorkPressTaken())
		{
			K->TakeWorkPress(Claim);
			ServerWipe(T, L.Part);
		}
		return;
	}
	// The degreaser: held on her engine for a couple of seconds, a hiss as it sprays.
	if (!bWorkDown)
	{
		Held = 0.f;
		bHeldDone = false;
		K->SetPrompt(FString::Printf(TEXT("Engine degreaser: her engine   hold %s: spray it all clean"), *Work));
		return;
	}
	K->TakeWorkPress(Claim);
	Held += Dt;
	SprayFor -= Dt;
	if (SprayFor <= 0.f)
	{
		if (UDITruckSound* S = T->FindComponentByClass<UDITruckSound>()) S->Shot(DeadIronSim::EShot::Spray, 1.3f);
		SprayFor = 0.15f;
	}
	K->SetPrompt(FString::Printf(TEXT("Engine degreaser: spraying her engine (%.0f %%)"), FMath::Min(100.f, 100.f * Held / DegreaseHold)));
	if (!bHeldDone && Held >= DegreaseHold)
	{
		bHeldDone = true;
		ServerDegrease(T);
	}
}

bool UDIOilHands::HostNearTo(const ADITruck* T) const
{
	const AActor* O = GetOwner();
	return O && T && FVector::DistSquared(O->GetActorLocation(), T->GetActorLocation()) <= FMath::Square(HostNear + 400.f);
}

void UDIOilHands::ServerWipe_Implementation(ADITruck* Truck, FName Part)
{
	const UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	UDILeakSubsystem* L = UDILeakSubsystem::Get(this);
	if (!K || K->InHand() != Rag || !L || !HostNearTo(Truck) || DIOilLook::PieceAt(Truck, Part).IsNone()) return;
	const FString What = DIPartShapes::Label(Truck->Kind, Part).ToLower();
	ClientSay(L->HostWipe(Truck, Part) ? FString::Printf(TEXT("Wiped her %s clean: run her a minute and see where fresh oil comes back"), *What)
									   : FString::Printf(TEXT("Her %s is clean already"), *What));
}

void UDIOilHands::ServerDegrease_Implementation(ADITruck* Truck)
{
	const UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	UDILeakSubsystem* L = UDILeakSubsystem::Get(this);
	if (!K || K->InHand() != Degreaser || !L || !HostNearTo(Truck)) return;
	ClientSay(L->HostDegrease(Truck) ? FString(TEXT("Her engine is clean: run her a minute, and the first piece to go wet and shiny is the leak"))
									 : FString(TEXT("Her engine is clean already")));
}

void UDIOilHands::ClientSay_Implementation(const FString& S)
{
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S);
}
