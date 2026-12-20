#include "Recovery/DIRecoveryHands.h"
#include "UI/Front/DIStyle.h"
#include "Contracts/DIContractSubsystem.h"
#include "Fix/DIHandLevers.h"
#include "UI/DIPrompts.h"
#include "Game/DIKeys.h"
// [front end] Keys from Settings > Controller > Key bindings (Game/DIKeys.h), either slot.
// (Each key slot, or the action's controller button by Dead Iron's LB rules: Game/DIKeys, Docs/Controller.md.)
#define DI_PRESSED(A) (FDIKeys::Any(EDIKey::A, [this](const FKey& InKey) { return Pressed(InKey); }) || FDIKeys::PadJust(LocalPC(), EDIKey::A))
#define DI_DOWN(A) (FDIKeys::Any(EDIKey::A, [this](const FKey& InKey) { return Down(InKey); }) || FDIKeys::PadDown(LocalPC(), EDIKey::A))


#include "CanvasItem.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Recovery/DIRecoveryPiece.h"
#include "Recovery/DIRecoveryState.h"
#include "Vehicle/DITruck.h"

using DeadIronSim::EHook;
using DeadIronSim::EKit;

namespace DIRecoveryHandsDetail
{
const FName By(TEXT("recovery"));
// How far along the look a hand reaches for a point (cm), and how wide a point is to the look.
constexpr float LookReach = 380.f;
constexpr float LookWidth = 28.f;
// A held hook's rest: how wide it is to the look (cm), and from how far it's ringed (cm, the player from it).
constexpr float RestWidth = 50.f;
constexpr float RestShowFrom = 600.f;
const EKit Kinds[] = {EKit::Plank, EKit::Shovel, EKit::Strap, EKit::Rope};
} // namespace DIRecoveryHandsDetail
using namespace DIRecoveryHandsDetail;

UDIRecoveryHands::UDIRecoveryHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (Before the workshop looks this frame: Docs/Kit.md, ClaimAim.)
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	SetIsReplicatedByDefault(true);
}

void UDIRecoveryHands::BeginPlay()
{
	Super::BeginPlay();
	HudHandle = AHUD::OnHUDPostRender.AddUObject(this, &UDIRecoveryHands::DrawHud);
}

void UDIRecoveryHands::EndPlay(const EEndPlayReason::Type Reason)
{
	AHUD::OnHUDPostRender.Remove(HudHandle);
	Super::EndPlay(Reason);
}

APlayerController* UDIRecoveryHands::PC() const { return Cast<APlayerController>(GetOwner()); }

APlayerController* UDIRecoveryHands::LocalPC() const
{
	APlayerController* P = PC();
	return P && P->IsLocalController() ? P : nullptr;
}

APawn* UDIRecoveryHands::HostPawn() const
{
	const APlayerController* P = PC();
	return P ? P->GetPawn() : nullptr;
}

bool UDIRecoveryHands::Pressed(const FKey& K) const
{
	const APlayerController* P = LocalPC();
	return P && P->WasInputKeyJustPressed(K);
}

bool UDIRecoveryHands::Down(const FKey& K) const
{
	const APlayerController* P = LocalPC();
	return P && P->IsInputKeyDown(K);
}

void UDIRecoveryHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (LocalPC()) Local(DeltaTime);
}

void UDIRecoveryHands::SetLever(ADITruck* T, int32 InDir, int32 Which)
{
	if (LeverTruck.Get() == T && LeverWhich == Which && LeverSent == InDir) return;
	// Let go of the box you were at before taking another (her other winch's is another).
	if (LeverTruck.IsValid() && (LeverTruck.Get() != T || LeverWhich != Which) && LeverSent != 0) ServerLever(LeverTruck.Get(), 0, uint8(LeverWhich));
	LeverTruck = T;
	LeverWhich = Which;
	LeverSent = InDir;
	if (T) ServerLever(T, int8(InDir), uint8(Which));
}

void UDIRecoveryHands::Local(float Dt)
{
	Prompt.Reset();
	bRestShown = bRestAimed = false;
	APlayerController* P = LocalPC();
	APawn* Pawn = P ? P->GetPawn() : nullptr;
	if (!Pawn || !UDIRecoverySubsystem::Get(this)) return;
	if (ADITruck* T = Cast<ADITruck>(Pawn)) Seat(T);
	else Foot(Pawn, Dt);
}

void UDIRecoveryHands::Seat(ADITruck* T)
{
	LetGoBox();
	const UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	const ADIRecoveryState* S = R ? R->State() : nullptr;
	const FDIWinchSnap* W = S ? S->WinchOf(T) : nullptr;
	// (V5) A rear winch: worked from her seat while its hook is out and her front one's is home.
	const FDIWinchSnap* Back = S ? S->WinchOf(T, 1) : nullptr;
	const bool bBack = Back && EHook(Back->Hook) != EHook::Home && (!W || EHook(W->Hook) == EHook::Home);
	if (bBack) W = Back;
	if (!W)
	{
		SetLever(nullptr, 0);
		return;
	}
	// (Or her cab's winch lever, held back or forward with the mouse: Vehicle/DITruck CabWinchLever.)
	const int32 Want = DI_DOWN(WinchIn) ? 1 : (DI_DOWN(WinchOut) ? -1 : T->CabWinchLever());
	SetLever(T, Want, bBack ? 1 : 0);
	if (EHook(W->Hook) != EHook::Home)
	{
		Prompt = TEXT("U: wind in   ·   Y: pay out");
		if (W->bSlipping) Prompt += TEXT("   (the winch is slipping)");
	}
}

void UDIRecoveryHands::Offer(FAim& Best, EAim What, const FVector& At) const
{
	const FVector To = At - Eye;
	const float Along = float(FVector::DotProduct(To, Dir));
	if (Along < 0.f || Along > LookReach) return;
	const float Off = float((To - Dir * Along).Size());
	// (Further off, a point may be a little further from the look.)
	const float Width = LookWidth + Along * 0.05f;
	if (Off > Width) return;
	const float Score = Off / Width + Along / LookReach * 0.3f;
	if (Score >= Best.Score) return;
	Best.What = What;
	Best.At = At;
	Best.Dist = Along;
	Best.Score = Score;
}

void UDIRecoveryHands::OfferWild(FAim& Best, APawn* P) const
{
	const UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	if (!R || !P) return;
	TArray<FDIWildSpot> Near;
	R->WildNear(P->GetActorLocation(), LookReach + 150.f, Near);
	for (const FDIWildSpot& W : Near)
	{
		// Up its trunk (or its side) from a little above its foot to a little over where the strap goes; the
		// point on that nearest the look.
		const FVector Hook = W.At();
		const FVector Lo = Hook - FVector(0, 0, W.Kind == EDIWildKind::Tree ? 40.f : 15.f);
		const FVector Hi = Hook + FVector(0, 0, W.Kind == EDIWildKind::Tree ? 160.f : 20.f);
		const FVector Seg = Hi - Lo;
		const FVector W0 = Eye - Lo;
		const double A = FVector::DotProduct(Seg, Seg), B = FVector::DotProduct(Seg, Dir), E = FVector::DotProduct(Dir, W0), C = FVector::DotProduct(Seg, W0);
		const double Den = A - B * B;
		const double T = Den > 1e-6 ? FMath::Clamp((C - B * E) / Den, 0.0, 1.0) : 0.0;
		const float Was = Best.Score;
		Offer(Best, EAim::Point, Lo + Seg * T);
		if (Best.Score != Was)
		{
			Best.Truck = nullptr;
			Best.Target = FDIHookTarget();
			Best.Piece = -1;
			Best.Wild = W;
		}
	}
}

bool UDIRecoveryHands::GroundAt(APawn* P, FVector& Out) const
{
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIRecoveryGround), false);
	Q.AddIgnoredActor(P);
	if (const UDIKitComponent* K = UDIKitComponent::Of(P))
		if (K->Carrying()) Q.AddIgnoredActor(K->Carrying());
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Dir * 450.f, ECC_Visibility, Q)) return false;
	Out = Hit.ImpactPoint;
	return Hit.ImpactNormal.Z > 0.5f;
}

UDIRecoveryHands::FAim UDIRecoveryHands::LookFor(APawn* P, bool bHook, int32 Carry)
{
	FAim Best;
	UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	const ADIRecoveryState* S = R ? R->State() : nullptr;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!R || !S || !Trucks) return Best;
	const bool bEmpty = !bHook && Carry < 0;
	auto Mark = [&Best](EAim What, ADITruck* T, int32 Piece, int32 End, int32 Anchor, int32 Point, const FAim& Was) {
		if (Best.What != What || Best.Score == Was.Score) return;
		Best.Truck = T;
		Best.Piece = Piece;
		Best.End = End;
		Best.Target.Anchor = Anchor;
		Best.Target.Truck = Anchor >= 0 ? nullptr : T;
		Best.Target.Point = Point;
	};
	// Posts and trees: for the hook, the strap; a strap rigged on one, to take off; its block, to reeve.
	const TArray<FDIAnchor>& Anchors = R->Anchors();
	for (int32 a = 0; a < Anchors.Num(); a++)
	{
		const FDIStrapSnap* Strap = S->StrapOn(a);
		const FAim Was = Best;
		if (bHook && Strap)
		{
			Offer(Best, EAim::Block, Anchors[a].At);
			Mark(EAim::Block, nullptr, Strap->Piece, 0, a, -1, Was);
		}
		const FAim Was2 = Best;
		if (bHook || (Carry == int32(EKit::Strap) && !Strap && !S->PullerOn(a)))
		{
			Offer(Best, EAim::Point, Anchors[a].At + FVector(0, 0, bHook && Strap ? -15.f : 0.f));
			Mark(EAim::Point, nullptr, -1, 0, a, -1, Was2);
		}
		const FAim Was3 = Best;
		if (bEmpty && Strap)
		{
			Offer(Best, EAim::Strap, Anchors[a].At);
			Mark(EAim::Strap, nullptr, Strap->Piece, 0, a, -1, Was3);
		}
	}
	for (ADITruck* T : Trucks->All())
	{
		if (!IsValid(T)) continue;
		const DeadIronSim::RecoverySpec* Spec = R->SpecFor(T);
		if (!Spec) continue;
		// Her hooks (her own, and a rear winch's: End says which): on its rest, lying, or on something (to take it off).
		if (bEmpty)
			for (int32 Which = 0; Which < 2; Which++)
				if (const FDIWinchSnap* W = S->WinchOf(T, Which))
				{
					FVector H;
					const bool bAt = EHook(W->Hook) == EHook::Home ? R->HookRest(T, H, Which) : (EHook(W->Hook) != EHook::Held && S->HookDrawnAt(*W, H));
					const FAim Was = Best;
					if (bAt) Offer(Best, EAim::Hook, H);
					Mark(EAim::Hook, T, -1, Which, -1, -1, Was);
				}
		// Her tow points: for the hook or a rope's end.
		if (bHook || Carry == int32(EKit::Rope))
			for (int32 p = 0; p < int32(Spec->TowPoints.size()); p++)
			{
				FVector At;
				if (!R->TowPoint(T, p, At)) continue;
				const FAim Was = Best;
				Offer(Best, EAim::Point, At);
				Mark(EAim::Point, T, -1, 0, -1, p, Was);
			}
		// Her kit at her tail: to take a piece, or put one back.
		if (bEmpty || Carry >= 0)
		{
			FVector Box;
			if (R->KitBox(T, Box))
			{
				const FAim Was = Best;
				Offer(Best, EAim::KitBox, Box);
				Mark(EAim::KitBox, T, -1, 0, -1, -1, Was);
			}
		}
	}
	// A rope's end on a tow hook, to take off.
	if (bEmpty)
		for (const FDIRopeSnap& Rp : S->Ropes)
		{
			if (!IsValid(Rp.TruckB)) continue;
			for (int32 e = 0; e < 2; e++)
			{
				FVector At;
				if (!R->TowPoint(e ? Rp.TruckB : Rp.TruckA, e ? Rp.PointB : Rp.PointA, At)) continue;
				const FAim Was = Best;
				Offer(Best, EAim::RopeEnd, At);
				Mark(EAim::RopeEnd, e ? Rp.TruckB.Get() : Rp.TruckA.Get(), Rp.Piece, e, -1, -1, Was);
			}
		}
	// The hand winches: a rigged one's casing at its tree (anyone works its levers); your own's hook on a truck, to take
	// off; your own lying broken, to pick up.
	if (bEmpty)
		for (const FDIPullerSnap& W : S->Pullers)
		{
			FVector Body, HookAt;
			if (!S->PullerDrawnAt(W, Body, HookAt)) continue;
			const DeadIronSim::EKitPlace Place = DeadIronSim::EKitPlace(W.Place);
			const FAim Was = Best;
			if (Place == DeadIronSim::EKitPlace::Rigged)
			{
				Offer(Best, EAim::WinchBody, Body);
				Mark(EAim::WinchBody, nullptr, W.Piece, 0, -1, -1, Was);
				const FAim Was2 = Best;
				if (W.Owner == P)
				{
					Offer(Best, EAim::WinchHook, HookAt);
					Mark(EAim::WinchHook, W.OnTruck, W.Piece, 0, -1, -1, Was2);
				}
			}
			else if (Place == DeadIronSim::EKitPlace::Laid && W.Owner == P)
			{
				Offer(Best, EAim::WinchLaid, Body);
				Mark(EAim::WinchLaid, nullptr, W.Piece, 0, -1, -1, Was);
			}
		}
	// Any other solid tree, stump, rock or fence post: for the hook or the strap.
	if (bHook || Carry == int32(EKit::Strap)) OfferWild(Best, P);
	// The ground, for the shovel and a plank (only if nothing nearer is pointed at).
	if (Best.What == EAim::None && (Carry == int32(EKit::Shovel) || Carry == int32(EKit::Plank)))
	{
		FVector G;
		if (GroundAt(P, G))
		{
			Best.What = EAim::Ground;
			Best.At = G;
			Best.Dist = float(FVector::Dist(Eye, G));
		}
	}
	return Best;
}

ADITruck* UDIRecoveryHands::BoxAimed(APawn* P, FVector& Knob, float& Along) const
{
	(void)P;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!Trucks) return nullptr;
	ADITruck* Best = nullptr;
	float BestOff = 1e9f;
	for (ADITruck* T : Trucks->All())
	{
		const UDIHandLevers* L = IsValid(T) ? T->FindComponentByClass<UDIHandLevers>() : nullptr;
		FVector At;
		if (!L || !L->WinchKnob(At)) continue;
		const FVector To = At - Eye;
		const float A = float(FVector::DotProduct(To, Dir));
		if (A < 0.f || A > LookReach) continue;
		const float Off = float((To - Dir * A).Size());
		// (A small thing: the look must be on it, give or take a hand's width.)
		if (Off > 10.f + A * 0.03f || Off >= BestOff) continue;
		BestOff = Off;
		Best = T;
		Knob = At;
		Along = A;
	}
	return Best;
}

ADITruck* UDIRecoveryHands::WinchBoxHeld() const { return BoxHeld.Get(); }

void UDIRecoveryHands::LetGoBox()
{
	if (ADITruck* T = BoxHeld.Get())
		if (UDIHandLevers* L = T->FindComponentByClass<UDIHandLevers>()) L->SetLocalWinch(false, 0);
	if (BoxHeld.IsValid()) BoxNote += TEXT(", then let go");
	BoxHeld = nullptr;
	BoxDir = 0;
}

void UDIRecoveryHands::Foot(APawn* P, float Dt)
{
	(void)Dt;
	UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	const ADIRecoveryState* S = R ? R->State() : nullptr;
	UDIKitComponent* K = UDIKitComponent::Of(P);
	if (!S || !K || K->PanelOpen())
	{
		if (BoxHeld.IsValid()) BoxNote += !S ? TEXT(" (no recovery state)") : !K ? TEXT(" (no kit)") : TEXT(" (a panel opened)");
		LetGoBox();
		SetLever(nullptr, 0);
		return;
	}
	// After the kit's own look this frame (it clears the line other areas write to).
	if (TickAfter.Get() != K)
	{
		AddTickPrerequisiteComponent(K);
		TickAfter = K;
	}
	FRotator Rot;
	LocalPC()->GetPlayerViewPoint(Eye, Rot);
	Dir = Rot.Vector();
	// The hand winch in hand, or its hook: its own hands have the frame.
	if (WinchHands(P, K))
	{
		LetGoBox();
		SetLever(nullptr, 0);
		return;
	}
	// What is in the hands.
	const FDIWinchSnap* Held = nullptr;
	for (const FDIWinchSnap& W : S->Winches)
		if (EHook(W.Hook) == EHook::Held && W.Holder == P) Held = &W;
	const ADIRecoveryPiece* Piece = Cast<ADIRecoveryPiece>(K->Carrying());
	EKit CarryKind = EKit::Plank;
	const int32 Carry = Piece && UDIRecoverySubsystem::KindOfItem(Piece->Kind(), CarryKind) ? int32(CarryKind) : -1;
	const bool bOther = !Held && Carry < 0 && !K->HandsEmpty(); // a tool or another thing: nothing here for them
	Aim = bOther ? FAim() : LookFor(P, Held != nullptr, Carry);
	// A held hook's rest on her bumper: ringed while you're near it, and taken over a point near it when you look
	// at it (her own tow eyes beside it took the click, and the hand had to be within 1.2 m of it: hit or miss).
	bRestShown = bRestAimed = false;
	if (Held && IsValid(Held->Truck) && R->HookRest(Held->Truck, RestAt, Held->Which) && FVector::Dist(P->GetActorLocation(), RestAt) < RestShowFrom)
	{
		bRestShown = true;
		const FVector To = RestAt - Eye;
		const float Along = float(FVector::DotProduct(To, Dir));
		const float Off = float((To - Dir * Along).Size());
		const bool bStands = FVector::Dist(P->GetActorLocation(), RestAt) < UDIRecoverySubsystem::RestReach;
		const bool bHandAt = FVector::Dist(UDIRecoverySubsystem::HandOf(P), RestAt) < 120.f;
		if (bStands && ((Along > 0.f && Along < LookReach && Off < RestWidth && (Aim.What == EAim::None || Off / RestWidth < Aim.Score)) || (bHandAt && Aim.What == EAim::None)))
			bRestAimed = true;
	}

	// The control box: beside any truck's fairlead (her front winch's, or a rear winch's at her tail).
	ADITruck* Box = nullptr;
	int32 BoxWhich = 0;
	if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
	{
		float BestD = 450.f;
		for (ADITruck* T : Trucks->All())
			for (int32 Which = 0; Which < 2; Which++)
			{
				FVector F;
				if (!IsValid(T) || !S->WinchOf(T, Which) || !R->Fairlead(T, F, Which)) continue;
				const float D = float(FVector::Dist(P->GetActorLocation(), F));
				if (D < BestD) BestD = D, Box = T, BoxWhich = Which;
			}
	}
	// Her winch box's lever, taken in the hand: one click takes it, the wheel pushes it back (wind in) or
	// forward (pay out), the next click lets go and it springs upright (0.5.0, the person: "the levers that I
	// click on should move ... and the front of the winch"). Drawn turning by Fix/DIHandLevers.
	FVector Knob = FVector::ZeroVector;
	float KnobAlong = 0.f;
	ADITruck* BoxLook = (Held || Carry >= 0 || bOther) ? nullptr : BoxAimed(P, Knob, KnobAlong);
	if (BoxHeld.IsValid())
	{
		FVector HeldKnob;
		const UDIHandLevers* L = BoxHeld->FindComponentByClass<UDIHandLevers>();
		if (!L || !L->WinchKnob(HeldKnob) || FVector::Dist(Eye, HeldKnob) > 260.f || !S->WinchOf(BoxHeld.Get()))
		{
			BoxNote += !L || !L->WinchKnob(HeldKnob) ? TEXT(" (its knob went)") : !S->WinchOf(BoxHeld.Get()) ? TEXT(" (her winch went)")
				: *FString::Printf(TEXT(" (%.0f cm from the eye)"), float(FVector::Dist(Eye, HeldKnob)));
			LetGoBox();
		}
	}
	// (The look must be right on its knob, so it wins over a hook or point a little nearer.)
	const bool bBoxLook = BoxLook && (Aim.What == EAim::None || KnobAlong <= Aim.Dist + 40.f);
	if (bBoxLook || BoxHeld.IsValid()) Aim = FAim();
	// (Claimed a little nearer than it is, as the fix hands and the ramps' box claim theirs: a small knob
	// right on the look wins over a kit thing or a part's skin a few centimetres in front of it.)
	if (bBoxLook) K->ClaimAim(FMath::Max(1.f, KnobAlong - 40.f), By);
	if (BoxHeld.IsValid())
	{
		const int32 Step = DI_PRESSED(AdjustUp) ? 1 : (DI_PRESSED(AdjustDown) ? -1 : 0);
		BoxDir = FMath::Clamp(BoxDir + Step, -1, 1);
		if (DI_PRESSED(Work) && !K->WorkPressTaken())
		{
			K->TakeWorkPress(By);
			{
				const APlayerController* PCk = LocalPC();
				const bool bPad = FDIKeys::PadJust(PCk, EDIKey::Work);
				BoxNote = FString::Printf(TEXT("clicked again (by the %s, %.2f s after it was taken, frame %llu)"), bPad ? TEXT("pad") : TEXT("left button"),
					GetWorld() ? GetWorld()->GetRealTimeSeconds() - BoxTakenAt : -1.0, (unsigned long long)GFrameCounter);
			}
			LetGoBox();
		}
		else K->ClaimAim(0.f, By);
	}
	else if (bBoxLook && DI_PRESSED(Work) && !K->WorkPressTaken())
	{
		K->TakeWorkPress(By);
		BoxHeld = BoxLook;
		BoxDir = 0;
		BoxNote = FString::Printf(TEXT("taken (frame %llu)"), (unsigned long long)GFrameCounter);
		BoxTakenAt = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
	}
	else if (DI_PRESSED(Work) && (bBoxLook || BoxLook))
		BoxNote = K->WorkPressTaken() ? FString::Printf(TEXT("the press was taken first by the %s hands"), *K->WorkPressTakenBy().ToString())
			: FString::Printf(TEXT("clicked with the look %.0f cm along to its knob, but a %s %.0f cm along had it"), KnobAlong, Aim.What == EAim::None ? TEXT("nothing") : TEXT("hook or point"), Aim.Dist);
	if (ADITruck* BH = BoxHeld.Get())
	{
		if (UDIHandLevers* L = BH->FindComponentByClass<UDIHandLevers>()) L->SetLocalWinch(true, BoxDir);
		SetLever(BH, BoxDir);
	}
	else SetLever(Box, Box ? (DI_DOWN(WinchIn) ? 1 : (DI_DOWN(WinchOut) ? -1 : 0)) : 0, BoxWhich);

	TArray<FString> Lines;
	// Left mouse (the Work key) at what you look at, as everything else is used (the person, 0.5.0: "why do
	// i have to hit H to use the hook, please make that LM Click"); H still does it. Taken, so what is
	// carried isn't also put down by the same click (Gear/DICarryHands).
	const bool bClick = DI_PRESSED(Work) && !K->WorkPressTaken() && (Aim.What != EAim::None || Held);
	const bool bH = DI_PRESSED(Hook) || bClick;
	if (bClick) K->TakeWorkPress(By);
	const FString Use = FDIPrompts::Key(EDIKey::Work);
	FString Why;
	if (bRestAimed)
	{
		Lines.Add(Use + TEXT(": hook back on its rest"));
		if (bH) ServerHomeHook();
	}
	else switch (Aim.What)
	{
	case EAim::Hook:
		Lines.Add(Use + (!Aim.End ? TEXT(": take her hook") : R->SecondAtFront(Aim.Truck) ? TEXT(": take her bumper winch's hook") : TEXT(": take her rear winch's hook")));
		if (bH) ServerTakeHook(Aim.Truck, uint8(Aim.End));
		break;
	case EAim::Point:
		if (Held)
		{
			Lines.Add(FString::Printf(TEXT("%s: put the hook on %s"), *Use, Aim.Wild.IsSet() ? *UDIRecoverySubsystem::WildName(Aim.Wild) : *R->TargetName(Aim.Target)));
			if (bH && Aim.Wild.IsSet()) ServerWild(Aim.Wild, 0);
			else if (bH) ServerAttachHook(Aim.Target);
		}
		else if (Carry == int32(EKit::Strap))
		{
			Lines.Add(FString::Printf(TEXT("%s: the strap round %s"), *Use, Aim.Wild.IsSet() ? *UDIRecoverySubsystem::WildName(Aim.Wild) : *R->TargetName(Aim.Target)));
			if (bH && Aim.Wild.IsSet()) ServerWild(Aim.Wild, 1);
			else if (bH) ServerRigStrap(Aim.Target.Anchor);
		}
		else if (Carry == int32(EKit::Rope))
		{
			Lines.Add(FString::Printf(TEXT("%s: the rope's end on %s"), *Use, *R->TargetName(Aim.Target)));
			if (bH) ServerHookRope(Aim.Truck, Aim.Target.Point);
		}
		break;
	case EAim::Block:
		Lines.Add(Use + TEXT(": run the cable through the block"));
		if (bH) ServerReeve(Aim.Piece);
		break;
	case EAim::Strap:
		Lines.Add(Use + TEXT(": take the strap off"));
		if (bH) ServerTakeStrap(Aim.Piece);
		break;
	case EAim::RopeEnd:
		Lines.Add(Use + TEXT(": take the rope's end off"));
		if (bH) ServerTakeRopeEnd(Aim.Piece, Aim.End);
		break;
	case EAim::KitBox:
		if (Carry >= 0)
		{
			Lines.Add(Use + TEXT(": put it back on her"));
			if (bH) ServerStow(Aim.Truck);
		}
		else
		{
			// What she carries: the wheel chooses among what is left on her.
			int32 Have[4];
			int32 Total = 0;
			for (int32 k = 0; k < 4; k++) Total += (Have[k] = S->StowedOn(Aim.Truck, k));
			if (Total == 0)
			{
				Lines.Add(TEXT("Her kit's all out"));
				break;
			}
			const int32 Step = DI_PRESSED(AdjustUp) ? -1 : (DI_PRESSED(AdjustDown) ? 1 : 0);
			for (int32 n = 0; n < 4 && (Have[Choice] == 0 || (Step != 0 && n == 0)); n++) Choice = (Choice + (Step < 0 ? 3 : 1)) % 4;
			for (int32 n = 0; n < 4 && Have[Choice] == 0; n++) Choice = (Choice + 1) % 4;
			Lines.Add(FString::Printf(TEXT("%s: take the %s (%d on her)   ·   wheel: choose"), *Use, *UDIRecoverySubsystem::KitName(Kinds[Choice]).ToLower(), Have[Choice]));
			if (bH) ServerTakeKit(Aim.Truck, uint8(Choice));
		}
		break;
	case EAim::Ground:
		if (Carry == int32(EKit::Shovel))
		{
			Lines.Add(Use + TEXT(": dig here, then ") + Use + TEXT(" again where it's to be thrown"));
			if (bH) ServerShovel(Aim.At);
		}
		else
		{
			Lines.Add(Use + TEXT(": lay the plank here, along the way you face"));
			if (bH) ServerLayPlank(Aim.At, float(Rot.Yaw));
		}
		break;
	case EAim::WinchBody:
	{
		// Its levers: held, a swing every DeskStroke (Dead Iron's desktop rule); the left button (or U) draws in, the
		// right (or Y) lets out.
		const FDIPullerSnap* W = nullptr;
		for (const FDIPullerSnap& X : S->Pullers)
			if (X.Piece == Aim.Piece) W = &X;
		const float Rated = float(R->KitTuning().Puller.Rated);
		Lines.Add(FString::Printf(TEXT("Hold %s: wind the hand winch in   ·   Hold %s: let it out"), *Use, *FDIPrompts::Key(EDIKey::AltWork)));
		if (W) Lines.Add(FString::Printf(TEXT("The wire pulls %.1f t (it's rated %.1f t; past that its shear pin goes)"), W->Load / 9806.65f, Rated / 9806.65f));
		const int32 Want = (DI_DOWN(Work) || DI_DOWN(WinchIn)) ? 1 : ((DI_DOWN(AltWork) || DI_DOWN(WinchOut)) ? -1 : 0);
		const double Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
		if (Want != 0 && Now - LastHaul >= R->KitTuning().Puller.DeskStroke)
		{
			LastHaul = Now;
			ServerHaulWinch(Aim.Piece, int8(Want));
		}
		if (Want != 0) K->ClaimAim(0.f, By);
		break;
	}
	case EAim::WinchHook:
		Lines.Add(Use + TEXT(": take the hand winch's hook off"));
		if (bH) ServerUnhookWinch();
		break;
	case EAim::WinchLaid:
		Lines.Add(Use + TEXT(": pick up the hand winch (its shear pin broke: a spare is in its handle)"));
		if (bH) ServerPackWinch(true);
		break;
	default:
		if (Held)
		{
			// (Back on its rest is the ring's: bRestAimed, above.)
			Lines.Add(Use + (bRestShown ? TEXT(": put the hook down (look at the orange ring to put it back)   ·   1: let go") : TEXT(": put the hook down   ·   1: let go")));
			if (bH) ServerDropHook();
		}
		break;
	}
	if (BoxHeld.IsValid())
	{
		const TCHAR* Now = BoxDir > 0 ? TEXT("winding in") : (BoxDir < 0 ? TEXT("paying out") : TEXT("in the middle"));
		Lines.Add(FString::Printf(TEXT("The winch lever, %s   ·   wheel: wind in or pay out   ·   %s: let go"), Now, *Use));
	}
	else if (bBoxLook) Lines.Add(Use + TEXT(": take the winch lever"));
	else if (Box && S->WinchOf(Box, BoxWhich) && EHook(S->WinchOf(Box, BoxWhich)->Hook) != EHook::Home) Lines.Add(TEXT("U: wind in   ·   Y: pay out"));
	Prompt = FString::Join(Lines, TEXT("\n"));
	if (Aim.What != EAim::None) K->ClaimAim(Aim.Dist, By);
	if (!Prompt.IsEmpty()) K->SetPrompt(Prompt);
}

// ---- the hand winch: the tool in hand, or its hook ----

bool UDIRecoveryHands::WinchHands(APawn* P, UDIKitComponent* K)
{
	UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	const ADIRecoveryState* S = R ? R->State() : nullptr;
	if (!R || !S || !K) return false;
	const FDIPullerSnap* Mine = S->PullerOf(P);
	const bool bHookInHand = Mine && DeadIronSim::EKitPlace(Mine->Place) == DeadIronSim::EKitPlace::Held && K->HandsBusyWith() == FName(TEXT("handWinch"));
	const bool bTool = !bHookInHand && K->InHand() == UDIRecoverySubsystem::HandWinchItem;
	if (!bTool && !bHookInHand) return false;
	Aim = FAim();
	FAim& Best = Aim;
	const FString Use = FDIPrompts::Key(EDIKey::Work);
	TArray<FString> Lines;
	if (bTool)
	{
		// A post or tree with nothing round it.
		const TArray<FDIAnchor>& Anchors = R->Anchors();
		for (int32 a = 0; a < Anchors.Num(); a++)
		{
			if (S->StrapOn(a) || S->PullerOn(a)) continue;
			const float Was = Best.Score;
			Offer(Best, EAim::Point, Anchors[a].At);
			if (Best.Score != Was) Best.Target = FDIHookTarget(), Best.Target.Anchor = a;
		}
		// (Any solid tree, stump, rock or fence post: 0.20.2, the person couldn't sling it round a tree or a stump.)
		OfferWild(Best, P);
		if (Aim.What == EAim::Point)
		{
			Lines.Add(FString::Printf(TEXT("%s: sling the hand winch round %s"), *Use, Aim.Wild.IsSet() ? *UDIRecoverySubsystem::WildName(Aim.Wild) : *R->TargetName(Aim.Target)));
			if (DI_PRESSED(Work) && !K->WorkPressTaken())
			{
				K->TakeWorkPress(By);
				if (Aim.Wild.IsSet()) ServerWild(Aim.Wild, 2);
				else ServerSlingWinch(Aim.Target.Anchor);
			}
		}
		else Lines.Add(TEXT("Hand winch: look at a tree, a stump, a rock or a post to sling it round"));
	}
	else
	{
		// Its hook in hand: on a truck's tow point within its wire, or back to its casing to unsling it.
		FVector Body = FVector::ZeroVector, HookAt;
		S->PullerDrawnAt(*Mine, Body, HookAt);
		if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
			for (ADITruck* T : Trucks->All())
			{
				const DeadIronSim::RecoverySpec* Spec = IsValid(T) ? R->SpecFor(T) : nullptr;
				if (!Spec) continue;
				for (int32 p = 0; p < int32(Spec->TowPoints.size()); p++)
				{
					FVector At;
					if (!R->TowPoint(T, p, At)) continue;
					const float Was = Best.Score;
					Offer(Best, EAim::Point, At);
					if (Best.Score != Was)
					{
						Best.Truck = T;
						Best.Target = FDIHookTarget();
						Best.Target.Truck = T;
						Best.Target.Point = p;
					}
				}
			}
		const float WasBody = Best.Score;
		Offer(Best, EAim::WinchBody, Body);
		const bool bBody = Best.Score != WasBody && Best.What == EAim::WinchBody;
		const bool bPress = DI_PRESSED(Work) && !K->WorkPressTaken();
		if (bBody)
		{
			Lines.Add(Use + TEXT(": unsling the hand winch and take it"));
			if (bPress)
			{
				K->TakeWorkPress(By);
				ServerPackWinch(true);
			}
		}
		else if (Aim.What == EAim::Point)
		{
			const float Wire = float(R->KitTuning().Puller.Cable * 100.0);
			if (FVector::Dist(Body, Aim.At) > Wire + 30.f) Lines.Add(FString::Printf(TEXT("Too far from its tree: the wire is %.0f m"), Wire / 100.f));
			else
			{
				Lines.Add(FString::Printf(TEXT("%s: hook the hand winch on %s"), *Use, *R->TargetName(Aim.Target).Replace(TEXT("her "), TEXT("its "))));
				if (bPress)
				{
					K->TakeWorkPress(By);
					ServerHookWinch(Aim.Truck, Aim.Target.Point);
				}
			}
		}
		else Lines.Add(TEXT("The hand winch's hook in hand: put it on a truck's tow hook or rail"));
		Lines.Add(FString::Printf(TEXT("%s: put the winch away"), *FDIPrompts::Key(EDIKey::Hot1)));
	}
	if (Aim.What != EAim::None) K->ClaimAim(Aim.Dist, By);
	Prompt = FString::Join(Lines, TEXT("\n"));
	K->SetPrompt(Prompt);
	return true;
}

// ---- the HUD: the seat's prompt, and the jobs ----

void UDIRecoveryHands::DrawHud(AHUD* Hud, UCanvas* Canvas)
{
	APlayerController* P = LocalPC();
	if (!Hud || !Canvas || !P || Hud->GetOwningPlayerController() != P) return;
	UFont* Font = FDIStyle::Font(EDIFace::Label);
	if (!Font) return;
	auto Line = [Canvas, Font](const FString& L, float X, float Y, const FColor& C) {
		Canvas->SetDrawColor(FColor(0, 0, 0, 200));
		Canvas->DrawText(Font, L, X + 1.f, Y + 1.f);
		Canvas->SetDrawColor(C);
		Canvas->DrawText(Font, L, X, Y);
	};
	// A held hook's rest: an orange ring round it, RestWidth across where it is, bold while you look at it.
	if (bRestShown)
	{
		const FVector C = Canvas->Project(RestAt);
		const FVector Cam = P->PlayerCameraManager ? P->PlayerCameraManager->GetCameraLocation() : Eye;
		const FVector Side = FVector::CrossProduct((RestAt - Cam).GetSafeNormal(), FVector::UpVector).GetSafeNormal();
		const FVector E = Canvas->Project(RestAt + (Side.IsNearlyZero() ? FVector::RightVector : Side) * RestWidth);
		if (C.Z > 0.0 && E.Z > 0.0)
		{
			const float Rad = FMath::Max(14.f, float(FVector2D(E.X - C.X, E.Y - C.Y).Size()));
			const FLinearColor Col = bRestAimed ? FLinearColor(1.f, 0.42f, 0.03f) : FLinearColor(1.f, 0.42f, 0.03f, 0.55f);
			const float Thick = bRestAimed ? 4.f : 2.f;
			constexpr int32 N = 32;
			for (int32 I = 0; I < N; ++I)
			{
				const float A0 = 2.f * PI * I / N, A1 = 2.f * PI * (I + 1) / N;
				Canvas->K2_DrawLine(FVector2D(C.X + Rad * FMath::Cos(A0), C.Y + Rad * FMath::Sin(A0)), FVector2D(C.X + Rad * FMath::Cos(A1), C.Y + Rad * FMath::Sin(A1)), Thick, Col);
			}
			// (A dot at its middle: where the hook hangs.)
			Canvas->K2_DrawLine(FVector2D(C.X - 3.f, C.Y), FVector2D(C.X + 3.f, C.Y), 6.f, Col);
		}
	}
	// In a seat: the winch's line, in the band of prompts at the bottom (UI/DIPrompts.h).
	if (Cast<ADITruck>(P->GetPawn()) && !Prompt.IsEmpty()) FDIPrompts::Add(Prompt);
	const UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	const ADIRecoveryState* S = R ? R->State() : nullptr;
	if (!S || S->Jobs.Num() == 0) return;
	// Where the jobs are contracts (the estate: Contracts/DIContractSubsystem), its list at the top left
	// stands in for this one.
	if (const UDIContractSubsystem* Con = UDIContractSubsystem::Get(this); Con && Con->Contracts().Num() > 0) return;
	float Y = 20.f;
	Line(TEXT("Recovery jobs"), 20.f, Y, FColor(255, 220, 120));
	Y += 22.f;
	for (const FDIJobSnap& J : S->Jobs)
	{
		Line(FString::Printf(TEXT("%s  %s"), J.bDone ? TEXT("[done]") : TEXT("[    ]"), *J.Name), 20.f, Y, J.bDone ? FColor(150, 255, 150) : FColor::White);
		Y += 20.f;
	}
}

// ---- host ----

void UDIRecoveryHands::Tell(const FString* Why)
{
	if (Why && !Why->IsEmpty()) ClientSay(*Why);
}

void UDIRecoveryHands::ClientSay_Implementation(const FString& S)
{
	const APlayerController* P = PC();
	if (UDIKitComponent* K = P ? UDIKitComponent::Of(P->GetPawn()) : nullptr) K->Say(S);
}

void UDIRecoveryHands::ServerTakeHook_Implementation(ADITruck* Truck, uint8 Which)
{
	FString Why;
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this))
		if (!R->HostTakeHook(HostPawn(), Truck, &Why, Which ? 1 : 0)) Tell(&Why);
}

void UDIRecoveryHands::ServerAttachHook_Implementation(const FDIHookTarget& To)
{
	FString Why;
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this))
		if (!R->HostAttachHook(HostPawn(), To, &Why)) Tell(&Why);
}

void UDIRecoveryHands::ServerDropHook_Implementation()
{
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this)) R->HostDropHook(HostPawn());
}

void UDIRecoveryHands::ServerHomeHook_Implementation()
{
	FString Why;
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this))
		if (!R->HostHomeHook(HostPawn(), &Why)) Tell(&Why);
}

void UDIRecoveryHands::ServerReeve_Implementation(int32 Strap)
{
	FString Why;
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this))
		if (!R->HostReeve(HostPawn(), Strap, &Why)) Tell(&Why);
}

void UDIRecoveryHands::ServerLever_Implementation(ADITruck* Truck, int8 InDir, uint8 Which)
{
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this)) R->HostLever(HostPawn(), Truck, InDir, Which ? 1 : 0);
}

void UDIRecoveryHands::ServerTakeKit_Implementation(ADITruck* Truck, uint8 Kind)
{
	FString Why;
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this))
		if (!R->HostTakeKit(HostPawn(), Truck, Kinds[FMath::Min<uint8>(Kind, 3)], &Why)) Tell(&Why);
}

void UDIRecoveryHands::ServerStow_Implementation(ADITruck* Truck)
{
	FString Why;
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this))
		if (!R->HostStowKit(HostPawn(), Truck, &Why)) Tell(&Why);
}

void UDIRecoveryHands::ServerRigStrap_Implementation(int32 Anchor)
{
	FString Why;
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this))
		if (!R->HostRigStrap(HostPawn(), Anchor, &Why)) Tell(&Why);
}

void UDIRecoveryHands::ServerTakeStrap_Implementation(int32 Piece)
{
	FString Why;
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this))
		if (!R->HostTakeStrap(HostPawn(), Piece, &Why)) Tell(&Why);
}

void UDIRecoveryHands::ServerHookRope_Implementation(ADITruck* Truck, int32 Point)
{
	FString Why;
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this))
		if (!R->HostHookRope(HostPawn(), Truck, Point, &Why)) Tell(&Why);
}

void UDIRecoveryHands::ServerTakeRopeEnd_Implementation(int32 Piece, int32 End)
{
	FString Why;
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this))
		if (!R->HostTakeRopeEnd(HostPawn(), Piece, End, &Why)) Tell(&Why);
}

void UDIRecoveryHands::ServerSlingWinch_Implementation(int32 Anchor)
{
	FString Why;
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this))
		if (!R->HostSlingWinch(HostPawn(), Anchor, &Why)) Tell(&Why);
}

void UDIRecoveryHands::ServerWild_Implementation(const FDIWildSpot& Spot, uint8 What)
{
	FString Why;
	UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	if (!R) return;
	APawn* P = HostPawn();
	if (!P || FVector::Dist(P->GetActorLocation(), Spot.At()) > LookReach + 250.f) return;
	const int32 A = R->HostClaimWild(Spot, &Why);
	bool bOk = A >= 0;
	if (bOk)
	{
		FDIHookTarget To;
		To.Anchor = A;
		if (What == 0) bOk = R->HostAttachHook(P, To, &Why);
		else if (What == 1) bOk = R->HostRigStrap(P, A, &Why);
		else bOk = R->HostSlingWinch(P, A, &Why);
	}
	if (!bOk) Tell(&Why);
}

void UDIRecoveryHands::ServerHookWinch_Implementation(ADITruck* Truck, int32 Point)
{
	FString Why;
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this))
		if (!R->HostHookWinch(HostPawn(), Truck, Point, &Why)) Tell(&Why);
}

void UDIRecoveryHands::ServerUnhookWinch_Implementation()
{
	FString Why;
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this))
		if (!R->HostUnhookWinch(HostPawn(), &Why)) Tell(&Why);
}

void UDIRecoveryHands::ServerPackWinch_Implementation(bool bInHand)
{
	FString Why;
	// (Said whether it was done or not: picked up broken, it says a spare pin went in.)
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this)) R->HostPackWinch(HostPawn(), bInHand, &Why);
	Tell(&Why);
}

void UDIRecoveryHands::ServerHaulWinch_Implementation(int32 Piece, int8 InDir)
{
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this)) R->HostHaulWinch(HostPawn(), Piece, InDir);
}

void UDIRecoveryHands::ServerShovel_Implementation(FVector_NetQuantize10 At)
{
	FString Why;
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this))
		if (!R->HostShovel(HostPawn(), At, &Why)) Tell(&Why);
}

void UDIRecoveryHands::ServerLayPlank_Implementation(FVector_NetQuantize10 At, float YawDeg)
{
	FString Why;
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this))
		if (!R->HostLayPlank(HostPawn(), At, YawDeg, &Why)) Tell(&Why);
}
