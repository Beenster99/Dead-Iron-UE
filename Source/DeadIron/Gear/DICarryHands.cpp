#include "Gear/DICarryHands.h"
#include "Game/DICharacter.h"
#include "Lie/DICreeper.h"
#include "Sim/Lie/Lie.h"

#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/DIKeys.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Gear/DIGearSubsystem.h"
#include "Gear/DILoadSpace.h"
#include "Gear/Gear.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "UI/DIPrompts.h"
#include "EngineUtils.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DITeardownComponent.h"

const FName UDICarryHands::Claim(TEXT("gear"));

namespace DICarryHandsDetail
{
// Areas whose look means left mouse is theirs, not a put-down (they use what you carry there).
bool OthersUseTheClick(FName By) { return By == TEXT("fix") || By == TEXT("repair") || By == TEXT("recovery") || By == TEXT("weld"); }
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
	// (Through a truck's body box to what rides on her floor: Gear/DILoadSpace.)
	if (FDILoadSpace::LookThrough(W, Eye, Eye + Dir * Reach, ECC_Visibility, Q, Hit))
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
		// (An axle stand under a truck is seen past her: you look under her for it.)
		if (W->LineTraceSingleByChannel(Hit, Eye, Mid, ECC_Visibility, Q) && Hit.GetActor() != A && !(G->IsStand(A) && Cast<ADITruck>(Hit.GetActor()))
			&& !(Cast<ADITruck>(Hit.GetActor()) && G->TruckOf(A) == Hit.GetActor()))
			continue;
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
	// (Not the click that took it a moment ago: a press can read as just pressed on two frames, and the second
	// let a pushed piece go again at once: 0.11.0 build 23's gear:push.)
	const double Now = GetWorld()->GetRealTimeSeconds();
	const bool bClickFree = bWorkJust && !(K && K->WorkPressTaken()) && Now - TookAt > 0.25;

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
		Place.Update(P, PC, I, Box, I->GetActorScale3D(), 0.f, bOthers || I->OwnsCarryPrompt() ? 0 : Wheel, {I});
		// (On a truck's floor or roof: where it goes, or why not.)
		if (!bOthers && Place.bShown && Place.Truck.IsValid() && !I->OwnsCarryPrompt())
			K->SetPrompt(Place.bOk ? FString::Printf(TEXT("%s: %s   {Drop}: let it go"), *WorkKey(), *Place.PutWords()) : Place.Note);
		if (bDropJust || (bClickFree && !bOthers))
		{
			K->TakeWorkPress(Claim);
			if (Place.bShown && Place.bOk && Place.Truck.IsValid()) ServerLayKitOn(Place.ActorAt.GetLocation(), Place.Yaw, Place.Truck.Get(), Place.bRoof);
			else if (Place.bShown && Place.bOk) ServerLayKit(Place.ActorAt.GetLocation(), Place.Yaw);
			else if (bDropJust) ServerDropKit();
			else K->Say(!Place.Note.IsEmpty() ? Place.Note : TEXT("No room there: move the square (mouse wheel, or look at the floor or a shelf)"));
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
			// Looking at a truck's floor or roof: the square there, and a click lifts it in (the person,
			// 2026-12-01: everything portable goes in the back of the Scout).
			Place.UpdateLoadOnly(P, PC, Held, G->BoxOf(Held), Held->GetActorScale3D(), G->KeepYawOf(Held));
			const bool bLift = Place.bShown && Place.Truck.IsValid();
			if (bLift) Holding = EHolding::Gear;
			// (One click took hold of it; the next lets go, as every thing you take: the person, 2026-11-30.)
			if (K)
			{
				if (bLift)
					K->SetPrompt(Place.bOk ? FString::Printf(TEXT("Pushing the %s   %s: lift it in, %s   {Drop}: let go"), *Name, *WorkKey(), *Place.PutWords())
										   : FString::Printf(TEXT("Pushing the %s   %s"), *Name, *Place.Note));
				else
					K->SetPrompt(FString::Printf(TEXT("Pushing the %s   %s or {Drop}: let go, it stays here   Wheel: push it further / nearer   (look into a truck to lift it in)"),
						*Name, *WorkKey()));
			}
			if (Wheel != 0) ServerPushReach(Wheel);
			if (bClickFree && bLift)
			{
				if (K) K->TakeWorkPress(Claim);
				if (Place.bOk) ServerPutGear(Place.ActorAt.GetLocation(), Place.Yaw);
				else if (K) K->Say(Place.Note);
			}
			else if (bClickFree || bDropJust)
			{
				if (K) K->TakeWorkPress(Claim);
				ServerLetGo();
			}
			return;
		}
		Holding = EHolding::Gear;
		Place.Update(P, PC, Held, G->BoxOf(Held), Held->GetActorScale3D(), G->KeepYawOf(Held), Wheel);
		// An axle stand taken under a truck: the square goes under the jacking point looked at.
		const FString Under = G->IsStand(Held) ? SnapStand(P, PC, Held) : FString();
		if (K)
		{
			if (!Under.IsEmpty()) K->SetPrompt(Under);
			else if (Place.bShown && Place.Truck.IsValid() && !Place.bOk) K->SetPrompt(FString::Printf(TEXT("Carrying the %s   %s"), *Name, *Place.Note));
			else K->SetPrompt(FString::Printf(TEXT("Carrying the %s   %s or {Drop}: %s   Wheel: further / nearer"), *Name, *WorkKey(), *Place.PutWords()));
		}
		if (bDropJust || bClickFree)
		{
			if (K) K->TakeWorkPress(Claim);
			if (Place.bShown && Place.bOk) ServerPutGear(Place.ActorAt.GetLocation(), Place.Yaw);
			else if (bDropJust) ServerLetGo();
			else if (K) K->Say(!Under.IsEmpty() ? Under : !Place.Note.IsEmpty() ? Place.Note : FString(TEXT("No room there: move the square (mouse wheel, or look at the floor)")));
		}
		return;
	}

	// Looking at equipment. Lying on your back (Docs/Lie.md) you can't pick things up (get up first), but the
	// wheel still winds an axle stand you look at under a truck: the creeper never takes the wheel from it.
	const ADICharacter* Me = Cast<ADICharacter>(P);
	const bool bLyingDown = Me && Me->IsLying();
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	float Dist = Reach;
	AActor* A = LookedAt(Eye, Look.Vector(), Dist);
	if (!A || !G) return;
	if (bLyingDown && !G->IsStand(A)) return;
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
		if (K) K->SetPrompt(FString::Printf(TEXT("The %s: %s"), *Name, G->RiderOf(A) ? TEXT("someone is lying on it") : TEXT("someone has hold of it")));
		return;
	}
	const bool bFree = !K || K->HandsEmpty();
	// An axle stand: the wheel winds its pin up or down (the person, 2026-11-30: "adjustable heights").
	const bool bStand = G->IsStand(A);
	const FString Wind = bStand
		? FString::Printf(TEXT("   Wheel: wind it up / down (head at %.0f cm)"), G->StandLowest(A) + G->RaiseOf(A))
		: FString();
	// A creeper: a click on its pad lies you on it, on its frame picks it up (as a work light's head and
	// stand; Lie/DICreeper, Docs/Lie.md). The lie key lies you on it too, wherever you look at it.
	bool bClickLies = false;
	if (FDICreeper::Is(A))
	{
		FVector Mid, Ext;
		A->GetActorBounds(false, Mid, Ext);
		const FVector Hit = Eye + Look.Vector() * Dist;
		bClickLies = DeadIronLie::ClickLiesOn(Hit.Z - (Mid.Z - Ext.Z));
	}
	const FString LieOn = FDICreeper::Is(A) ? FString::Printf(TEXT("   %s: lie down on it"), *FDIPrompts::Key(EDIKey::Lie)) : FString();
	if (K)
	{
		if (bLyingDown) K->SetPrompt(FString::Printf(TEXT("The %s%s"), *Name, *Wind));
		else if (bClickLies && bFree) K->SetPrompt(FString::Printf(TEXT("%s or %s: lie down on the %s   (its frame: pick it up)"), *WorkKey(), *FDIPrompts::Key(EDIKey::Lie), *Name));
		else if (!bFree) K->SetPrompt(FString::Printf(TEXT("The %s: 1 empties your hands to move it%s"), *Name, *LieOn));
		else if (bPushes) K->SetPrompt(FString::Printf(TEXT("%s: take hold of the %s to push it%s"), *WorkKey(), *Name, *LieOn));
		else K->SetPrompt(FString::Printf(TEXT("%s: pick up the %s%s%s"), *WorkKey(), *Name, *Wind, *LieOn));
	}
	if (bStand && bFree && Wheel != 0) ServerRaise(A, Wheel);
	if (bClickFree && bFree && !bLyingDown && bClickLies)
	{
		if (K) K->TakeWorkPress(Claim);
		if (ADICharacter* Who = Cast<ADICharacter>(P)) Who->ToggleLie(false);
		return;
	}
	if (bClickFree && bFree && !bLyingDown)
	{
		if (K) K->TakeWorkPress(Claim);
		TookAt = Now;
		ServerTake(A);
	}
}

FString UDICarryHands::SnapStand(APawn* P, APlayerController* PC, AActor* Stand)
{
	UWorld* W = GetWorld();
	UDIGearSubsystem* G = UDIGearSubsystem::Get(this);
	if (!W || !G || !Stand) return FString();
	// The jacking point looked at (within 15 degrees, 3 m), else the one nearest the square (90 cm).
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const FVector Dir = Look.Vector();
	UDITeardownComponent* TD = nullptr;
	int32 At = -1;
	FVector Point;
	double BestDot = FMath::Cos(FMath::DegreesToRadians(15.0));
	for (TActorIterator<ADITruck> It(W); It; ++It)
	{
		if (FVector::DistSquared(It->GetActorLocation(), Eye) > FMath::Square(1000.0)) continue;
		UDITeardownComponent* T = It->FindComponentByClass<UDITeardownComponent>();
		for (int32 p = 0; T && p < T->JackPlaceCount(); p++)
		{
			FVector Pt, Along;
			if (!T->JackPlaceAt(p, Pt, Along)) continue;
			const FVector To = Pt - Eye;
			const double D = To.Size();
			if (D < 1.0 || D > 300.0) continue;
			const double Dot = FVector::DotProduct(To / D, Dir);
			if (Dot <= BestDot) continue;
			BestDot = Dot;
			TD = T;
			At = p;
			Point = Pt;
		}
	}
	if (!TD) TD = UDITeardownComponent::PlaceNear(W, Place.Foot, 90.f, At, Point);
	if (!TD || At < 0) return FString();
	// The floor under the point (not her: the line starts under her).
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIStandFloor), false, P);
	Q.AddIgnoredActor(Stand);
	Q.AddIgnoredActor(TD->GetOwner());
	FHitResult Hit;
	if (!W->LineTraceSingleByChannel(Hit, Point - FVector(0, 0, 3), Point - FVector(0, 0, 300), ECC_Visibility, Q)) return FString();
	const double Floor = Hit.ImpactPoint.Z;
	const double Lowest = G->StandLowest(Stand);
	const double Raise = DeadIronGear::StandRaiseUnder(Point.Z - (Floor + Lowest));
	const FString Where = TD->JackPlaceName(At);
	// The square under the point, turned square to her.
	const FVector Scale = Stand->GetActorScale3D();
	const FBox Raw = G->BoxOf(Stand);
	FBox B(Raw.Min * Scale, Raw.Max * Scale);
	B = FBox(B.Min.ComponentMin(B.Max), B.Min.ComponentMax(B.Max));
	const float Yaw = float(TD->GetOwner()->GetActorRotation().Yaw);
	const FQuat Turn = FRotator(0.f, Yaw, 0.f).Quaternion();
	const FVector Foot(Point.X, Point.Y, Floor);
	Place.Foot = Foot;
	Place.Yaw = Yaw;
	Place.ActorAt = FTransform(Turn, Foot - Turn.RotateVector(FVector(B.GetCenter().X, B.GetCenter().Y, B.Min.Z)) + FVector(0, 0, 0.2), Scale);
	Place.bShown = true;
	Place.bOk = false;
	if (TD->HasJack(At)) return FString::Printf(TEXT("The jack is under %s: put the stand under another of her jacking points"), *Where);
	if (TD->HasStand(At)) return FString::Printf(TEXT("There's a stand under %s already"), *Where);
	if (Raise < 0.0)
		return FString::Printf(TEXT("No room for the stand under %s: jack her up %.0f cm more"), *Where, FMath::Max(1.0, Floor + Lowest + 0.5 - Point.Z));
	Place.bOk = true;
	return FString::Printf(TEXT("%s: set the stand under %s (wound up to %.0f cm)   {Drop}: put it down here"), *WorkKey(), *Where, Lowest + Raise);
}

void UDICarryHands::ServerRaise_Implementation(AActor* Stand, int32 Notches)
{
	UDIGearSubsystem* G = UDIGearSubsystem::Get(this);
	FString Why;
	if (G && !G->HostRaise(Pawn(), Stand, FMath::Clamp(Notches, -4, 4), Why) && !Why.IsEmpty()) ClientSay(Why);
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

void UDICarryHands::ServerLayKitOn_Implementation(FVector_NetQuantize10 Loc, float Yaw, ADITruck* Truck, bool bRoof)
{
	APawn* P = Pawn();
	UDIKitComponent* K = UDIKitComponent::Of(P);
	ADIKitItem* I = K ? K->Carrying() : nullptr;
	FDILoadSpace Space;
	if (!I || !Truck || !FDILoadSpace::Find(Truck, bRoof, Space)) return;
	// Its foot on her space (the box it was put down by), and they can reach it there.
	const UStaticMeshComponent* M = I->MeshComponent();
	const FBox Box = M && M->GetStaticMesh()
		? M->GetStaticMesh()->GetBoundingBox().TransformBy(FTransform(M->GetRelativeRotation(), M->GetRelativeLocation(), M->GetRelativeScale3D()))
		: FDICarryPlace::LocalBox(I);
	const FQuat Turn = FRotator(0.f, Yaw, 0.f).Quaternion();
	const FVector S = I->GetActorScale3D();
	const FVector Foot = FVector(Loc) + Turn.RotateVector(FVector(Box.GetCenter().X * S.X, Box.GetCenter().Y * S.Y, Box.Min.Z * S.Z));
	const FVector L = Space.Frame().InverseTransformPosition(Foot);
	FString Why;
	if (!DeadIronGear::OnRect(Space.Rect, L.X, L.Y, L.Z, 30.0, 40.0) || !Space.CanReach(P, Why, 60.f))
	{
		ClientSay(Why.IsEmpty() ? FString(TEXT("Too far away to put it there")) : Why);
		return;
	}
	// Fitted to her where it was put: it rides with her, held there while she drives.
	K->HostReleaseCarried();
	I->HostFit(Truck, Space.Spot(), FTransform(Turn, Loc, I->GetActorScale3D()));
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] carry: %s put the %s %s of %s"), *P->GetName(), *I->Label(), *Space.OnWords(), *Truck->GetName());
}

void UDICarryHands::ServerDropKit_Implementation()
{
	if (UDIKitComponent* K = UDIKitComponent::Of(Pawn())) K->HostDropCarried();
}

void UDICarryHands::ClientSay_Implementation(const FString& S)
{
	if (UDIKitComponent* K = UDIKitComponent::Of(Pawn())) K->Say(S);
}
