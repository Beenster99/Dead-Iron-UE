#include "Gear/DICarryHands.h"
#include "Game/DICharacter.h"
#include "Lie/DICreeper.h"

#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/DIKeys.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Gear/DIGearSubsystem.h"
#include "Gear/Gear.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "UI/DIPrompts.h"

const FName UDICarryHands::Claim(TEXT("gear"));

namespace DICarryHandsDetail
{
// Areas whose look means left mouse is theirs, not a put-down (they use what you carry there).
bool OthersUseTheClick(FName By) { return By == TEXT("fix") || By == TEXT("repair") || By == TEXT("recovery"); }
FString WorkKey() { return FDIPrompts::Key(EDIKey::Work); }
} // namespace DICarryHandsDetail
using namespace DICarryHandsDetail;

UDICarryHands::UDICarryHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Last: every other area's hands have had the look and the click this frame (the hoist's remote into
	// its cradle, the booster on her terminals, a part fitted), so what's left of the click is a put-down.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	SetIsReplicatedByDefault(true);
}

void UDICarryHands::BeginPlay()
{
	Super::BeginPlay();
	HudHandle = AHUD::OnHUDPostRender.AddUObject(this, &UDICarryHands::DrawHud);
}

void UDICarryHands::EndPlay(const EEndPlayReason::Type Reason)
{
	AHUD::OnHUDPostRender.Remove(HudHandle);
	if (GetOwner() && GetOwner()->HasAuthority())
		if (UDIGearSubsystem* G = UDIGearSubsystem::Get(this)) G->HostLetGo(Pawn());
	Super::EndPlay(Reason);
}

APawn* UDICarryHands::Pawn() const { return Cast<APawn>(GetOwner()); }

APlayerController* UDICarryHands::LocalPC() const
{
	const APawn* P = Pawn();
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

void UDICarryHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Holding = EHolding::None;
	if (LocalPC()) Local();
	if (Holding != EHolding::Kit && Holding != EHolding::Gear) Place.Hide();
}

AActor* UDICarryHands::LookedAt(const FVector& Eye, const FVector& Dir, float& Dist) const
{
	UWorld* W = GetWorld();
	const UDIGearSubsystem* G = UDIGearSubsystem::Get(this);
	if (!W || !G) return nullptr;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DICarryLook), false, GetOwner());
	FHitResult Hit;
	if (W->LineTraceSingleByChannel(Hit, Eye, Eye + Dir * Reach, ECC_Visibility, Q))
		if (AActor* A = Hit.GetActor())
			if (G->KindOf(A))
			{
				Dist = float(Hit.Distance);
				return A;
			}
	// Or the nearest whose middle is nearly where you look (an axle stand's thin legs are easy to look past).
	AActor* Best = nullptr;
	float BestD = Reach;
	for (AActor* A : G->All())
	{
		if (!G->KindOf(A)) continue;
		FVector Mid, Half;
		A->GetActorBounds(false, Mid, Half);
		const FVector To = Mid - Eye;
		const float D = float(To.Size());
		if (D >= BestD || D < 1.f || FVector::DotProduct(To / D, Dir) < 0.95f) continue;
		if (W->LineTraceSingleByChannel(Hit, Eye, Mid, ECC_Visibility, Q) && Hit.GetActor() != A) continue;
		BestD = D;
		Best = A;
	}
	if (Best) Dist = BestD;
	return Best;
}

void UDICarryHands::Local()
{
	Aim = nullptr;
	APlayerController* PC = LocalPC();
	APawn* P = Pawn();
	UDIKitComponent* K = UDIKitComponent::Of(P);
	UDIGearSubsystem* G = UDIGearSubsystem::Get(this);
	if (!PC || !P || PC->bShowMouseCursor || (K && K->PanelOpen())) return;
	const int32 Wheel = FDICarryPlace::Wheel(PC);
	const bool bWorkJust = FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work);
	const bool bDropJust = FDIKeys::Just(PC, EDIKey::Drop) || FDIKeys::PadJust(PC, EDIKey::Drop);
	const bool bClickFree = bWorkJust && !(K && K->WorkPressTaken());

	// A thing of the kit in your hands (a jerry can, the hoist's remote...): the square, and the put-down.
	if (K && K->Carrying())
	{
		ADIKitItem* I = K->Carrying();
		const bool bOthers = OthersUseTheClick(K->ClaimedBy());
		Holding = EHolding::Kit;
		// Its mesh's own box (held, it may be drawn in the hand instead of where it is).
		const UStaticMeshComponent* M = I->MeshComponent();
		const FBox Box = M && M->GetStaticMesh()
			? M->GetStaticMesh()->GetBoundingBox().TransformBy(FTransform(M->GetRelativeRotation(), M->GetRelativeLocation(), M->GetRelativeScale3D()))
			: FDICarryPlace::LocalBox(I);
		Place.Update(P, PC, I, Box, I->GetActorScale3D(), 0.f, bOthers ? 0 : Wheel, {I});
		if (bDropJust || (bClickFree && !bOthers))
		{
			K->TakeWorkPress(Claim);
			if (Place.bShown && Place.bOk) ServerLayKit(Place.ActorAt.GetLocation(), Place.Yaw);
			else if (bDropJust) ServerDropKit();
			else K->Say(TEXT("No room there: move the square (mouse wheel, or look at the floor)"));
		}
		return;
	}

	// Equipment in your hands.
	bool bPush = false;
	if (AActor* Held = G ? G->HeldBy(P, &bPush) : nullptr)
	{
		if (K) K->ClaimAim(0.f, Claim);
		const FString Name = G->Label(Held);
		if (bPush)
		{
			Holding = EHolding::Push;
			// (One click took hold of it; the next lets go, as every thing you take: the person, 2026-11-30.)
			if (K)
				K->SetPrompt(FString::Printf(TEXT("Pushing the %s   %s or {Drop}: let go, it stays here   Wheel: push it further / nearer"), *Name, *WorkKey()));
			if (Wheel != 0) ServerPushReach(Wheel);
			if (bClickFree || bDropJust)
			{
				if (K) K->TakeWorkPress(Claim);
				ServerLetGo();
			}
			return;
		}
		Holding = EHolding::Gear;
		Place.Update(P, PC, Held, G->BoxOf(Held), Held->GetActorScale3D(), G->KeepYawOf(Held), Wheel);
		if (K)
			K->SetPrompt(FString::Printf(TEXT("Carrying the %s   %s or {Drop}: put it down at the square   Wheel: further / nearer"), *Name, *WorkKey()));
		if (bDropJust || bClickFree)
		{
			if (K) K->TakeWorkPress(Claim);
			if (Place.bShown && Place.bOk) ServerPutGear(Place.ActorAt.GetLocation(), Place.Yaw);
			else if (bDropJust) ServerLetGo();
			else if (K) K->Say(TEXT("No room there: move the square (mouse wheel, or look at the floor)"));
		}
		return;
	}

	// Looking at equipment (not lying on your back: get up to pick things up).
	if (const ADICharacter* Me = Cast<ADICharacter>(P))
		if (Me->IsLying()) return;
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	float Dist = Reach;
	AActor* A = LookedAt(Eye, Look.Vector(), Dist);
	if (!A || !G) return;
	if (K)
	{
		K->ClaimAim(Dist, Claim);
		if (K->ClaimedBy() != Claim) return;
	}
	Aim = A;
	const DeadIronGear::Kind* Kd = G->KindOf(A);
	const bool bPushes = Kd && Kd->Move == DeadIronGear::EMove::Push;
	const FString Name = G->Label(A);
	if (G->HolderOf(A) || G->RiderOf(A))
	{
		if (K) K->SetPrompt(FString::Printf(G->RiderOf(A) ? TEXT("The %s: someone is lying on it") : TEXT("The %s: someone has hold of it"), *Name));
		return;
	}
	const bool bFree = !K || K->HandsEmpty();
	// (A creeper is also lain on: Lie/DICreeper, Docs/Lie.md.)
	const FString LieOn = FDICreeper::Is(A) ? FString::Printf(TEXT("   %s: lie down on it"), *FDIPrompts::Key(EDIKey::Lie)) : FString();
	if (K)
	{
		if (!bFree) K->SetPrompt(FString::Printf(TEXT("The %s: 1 empties your hands to move it%s"), *Name, *LieOn));
		else if (bPushes) K->SetPrompt(FString::Printf(TEXT("%s: take hold of the %s to push it%s"), *WorkKey(), *Name, *LieOn));
		else K->SetPrompt(FString::Printf(TEXT("%s: pick up the %s%s"), *WorkKey(), *Name, *LieOn));
	}
	if (bClickFree && bFree)
	{
		if (K) K->TakeWorkPress(Claim);
		ServerTake(A);
	}
}

void UDICarryHands::DrawHud(AHUD* Hud, UCanvas* Canvas)
{
	const APawn* P = Pawn();
	if (!Hud || !Canvas || !P || Hud->GetOwningPawn() != P || !LocalPC()) return;
	Place.Draw(Canvas);
}

// ---- host ----

void UDICarryHands::ServerTake_Implementation(AActor* Gear)
{
	UDIGearSubsystem* G = UDIGearSubsystem::Get(this);
	FString Why;
	if (G && !G->HostTake(Pawn(), Gear, Why)) ClientSay(Why);
}

void UDICarryHands::ServerPutGear_Implementation(FVector_NetQuantize10 Loc, float Yaw)
{
	UDIGearSubsystem* G = UDIGearSubsystem::Get(this);
	FString Why;
	if (G && !G->HostPutDown(Pawn(), Loc, Yaw, Why)) ClientSay(Why);
}

void UDICarryHands::ServerLetGo_Implementation()
{
	if (UDIGearSubsystem* G = UDIGearSubsystem::Get(this)) G->HostLetGo(Pawn());
}

void UDICarryHands::ServerPushReach_Implementation(int32 Notches)
{
	if (UDIGearSubsystem* G = UDIGearSubsystem::Get(this)) G->HostPushReach(Pawn(), Notches);
}

void UDICarryHands::ServerLayKit_Implementation(FVector_NetQuantize10 Loc, float Yaw)
{
	APawn* P = Pawn();
	UDIKitComponent* K = UDIKitComponent::Of(P);
	ADIKitItem* I = K ? K->Carrying() : nullptr;
	if (!I) return;
	const FVector D = FVector(Loc) - P->GetActorLocation();
	if (!DeadIronGear::HostCanPutDown(D.X, D.Y, D.Z + P->GetSimpleCollisionHalfHeight(), 150.0))
	{
		K->HostDropCarried();
		return;
	}
	K->HostLayCarried(FTransform(FRotator(0.f, Yaw, 0.f), Loc, I->GetActorScale3D()));
}

void UDICarryHands::ServerDropKit_Implementation()
{
	if (UDIKitComponent* K = UDIKitComponent::Of(Pawn())) K->HostDropCarried();
}

void UDICarryHands::ClientSay_Implementation(const FString& S)
{
	if (UDIKitComponent* K = UDIKitComponent::Of(Pawn())) K->Say(S);
}
