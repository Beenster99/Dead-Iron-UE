#include "Lights/DIWorkLightHands.h"
#include "UI/DIPrompts.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "Game/DICharacter.h"
#include "EngineUtils.h"
#include "Game/DIKeys.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Gear/DICarryHands.h"
#include "Gear/DIGearSubsystem.h"
#include "Gear/DILoadSpace.h"
#include "Gear/Gear.h"
#include "GameFramework/HUD.h"
#include "Kit/DIKitItem.h"
#include "Lights/DIWorkLight.h"
#include "Lights/DIWorkPower.h"
#include "Vehicle/DITruck.h"
#include "Washer/DIPressureWasher.h"
#include "Weld/DIWelder.h"
#include "Lights/WorkLights.h"
#include "Lights/Power.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"

const FName UDIWorkLightHands::Claim(TEXT("worklight"));


UDIWorkLightHands::UDIWorkLightHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (After the kit's own tick, which clears the line other areas add to its prompt; as the noticeboard.)
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

void UDIWorkLightHands::BeginPlay()
{
	Super::BeginPlay();
	HudHandle = AHUD::OnHUDPostRender.AddUObject(this, &UDIWorkLightHands::DrawHud);
}

void UDIWorkLightHands::EndPlay(const EEndPlayReason::Type Reason)
{
	AHUD::OnHUDPostRender.Remove(HudHandle);
	StopAiming();
	Super::EndPlay(Reason);
}

void UDIWorkLightHands::DrawHud(AHUD* Hud, UCanvas* Canvas)
{
	const APawn* P = Cast<APawn>(GetOwner());
	if (!Hud || !Canvas || !P || Hud->GetOwningPawn() != P || !LocalPC()) return;
	Place.Draw(Canvas);
}

FBox UDIWorkLightHands::BoxOf(const ADIWorkLight* L)
{
	FBox B(ForceInit);
	if (!L) return B;
	const FTransform ToLocal = FTransform(L->GetActorQuat(), L->GetActorLocation()).Inverse();
	// (A folded one is its body alone: the rest is put away.)
	for (const UStaticMeshComponent* C : {L->BodyMesh(), L->HeadMesh(), L->LensMesh(), L->MastMesh()})
		if (C && C->GetStaticMesh() && C->IsVisible()) B += C->CalcBounds(C->GetComponentTransform() * ToLocal).GetBox();
	if (!B.IsValid) B = FBox(FVector(-20.0, -20.0, 0.0), FVector(20.0, 20.0, 60.0));
	return B;
}

APlayerController* UDIWorkLightHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

ADIWorkLight* UDIWorkLightHands::Pushing() const
{
	const AActor* Me = GetOwner();
	UWorld* W = GetWorld();
	if (!Me || !W) return nullptr;
	for (TActorIterator<ADIWorkLight> It(W); It; ++It)
		if (It->Pusher() == Me) return *It;
	return nullptr;
}

void UDIWorkLightHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// Host: key 1 with the hands on a light lets go of it (the kit's busy hands, Kit/DIKitComponent.h).
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
		if (K && !bBound)
		{
			bBound = true;
			K->BusyLetGo.AddWeakLambda(this, [this](FName By) {
				if (By == ADIWorkLight::BusyName) ServerLetGo_Implementation();
				if (By == ADIWorkLight::PlugBusyName)
					if (ADIWorkLight* L = PlugInHand()) L->HostCoil();
			});
		}
	}
	if (LocalPC()) Local();
}

ADIWorkLight* UDIWorkLightHands::LookedAt(const FVector& Eye, const FVector& Dir, float& Dist) const
{
	UWorld* W = GetWorld();
	if (!W) return nullptr;
	// What the eye's line hits first (its body or its head), within reach (through a truck's body box to one
	// riding on her floor: Gear/DILoadSpace).
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkLightLook), false, GetOwner());
	FHitResult Hit;
	if (FDILoadSpace::LookThrough(W, Eye, Eye + Dir * Reach, ECC_Visibility, Q, Hit))
		if (ADIWorkLight* L = Cast<ADIWorkLight>(Hit.GetActor()))
		{
			Dist = float(Hit.Distance);
			return L;
		}
	// Or the nearest whose middle is nearly where you look (a thin tripod's legs are easy to look past).
	ADIWorkLight* Best = nullptr;
	float BestD = Reach;
	for (TActorIterator<ADIWorkLight> It(W); It; ++It)
	{
		FVector Mid, Half;
		It->GetActorBounds(false, Mid, Half);
		const FVector To = Mid - Eye;
		const float D = float(To.Size());
		if (D >= BestD || D < 1.f || FVector::DotProduct(To / D, Dir) < 0.94f) continue;
		// (Not through a wall.)
		if (W->LineTraceSingleByChannel(Hit, Eye, Mid, ECC_Visibility, Q) && Hit.GetActor() != *It && !(It->RidesOn() && Hit.GetActor() == It->RidesOn())) continue;
		BestD = D;
		Best = *It;
	}
	if (Best) Dist = BestD;
	return Best;
}

bool UDIWorkLightHands::OnHead(const ADIWorkLight* L, const FVector& Eye, const FVector& Dir, float Dist)
{
	// The lamp head (its head and lens meshes; the lamp itself, if they aren't imported), a few cm grown:
	// does the eye's line reach it before it has gone past the light?
	if (!L || L->IsPacked()) return false;
	FBox Box(ForceInit);
	for (const UStaticMeshComponent* C : {L->HeadMesh(), L->LensMesh()})
		if (C && C->GetStaticMesh()) Box += C->Bounds.GetBox();
	if (!Box.IsValid && L->Lamp()) Box = FBox::BuildAABB(L->Lamp()->GetComponentLocation(), FVector(15.f));
	if (!Box.IsValid) return false;
	Box = Box.ExpandBy(4.f);
	const FVector End = Eye + Dir * (Dist + 40.f);
	return FMath::LineBoxIntersection(Box, Eye, End, End - Eye);
}

DeadIronLights::EZone UDIWorkLightHands::ZoneOf(const ADIWorkLight* L, const FVector& Eye, const FVector& Dir, float Dist)
{
	const DeadIronLights::Kind* K = L ? L->Info() : nullptr;
	if (!K) return DeadIronLights::EZone::Stand;
	// How near the look's line passes to a point in front of the eye.
	const auto Passes = [&](const FVector& P) {
		const double Along = FVector::DotProduct(P - Eye, Dir);
		return Along > 0.0 ? FVector::Dist(Eye + Dir * Along, P) : 1.0e6;
	};
	const double Up = (Eye + Dir * Dist).Z - L->GetActorLocation().Z;
	return DeadIronLights::ZoneAt(*K, OnHead(L, Eye, Dir, Dist), Passes(L->SwitchAt()), Passes(L->KnobAt()), Up);
}

void UDIWorkLightHands::StopAiming()
{
	if (!bAiming) return;
	bAiming = false;
	Aiming = nullptr;
	if (ADICharacter* Ch = Cast<ADICharacter>(GetOwner())) Ch->HoldLook(false);
}

ADIWorkLight* UDIWorkLightHands::PlugInHand() const
{
	const AActor* Me = GetOwner();
	UWorld* W = GetWorld();
	if (!Me || !W) return nullptr;
	for (TActorIterator<ADIWorkLight> It(W); It; ++It)
		if (It->PlugHolder() == Me && It->PlugAt() == uint8(DeadIronLights::EPlugAt::Hand)) return *It;
	return nullptr;
}

ADIWorkLight* UDIWorkLightHands::LookedAtPlug(const FVector& Eye, const FVector& Dir, float& Dist) const
{
	UWorld* W = GetWorld();
	if (!W) return nullptr;
	ADIWorkLight* Best = nullptr;
	float BestD = Reach;
	for (TActorIterator<ADIWorkLight> It(W); It; ++It)
	{
		if (It->PlugAt() == uint8(DeadIronLights::EPlugAt::Hand) || It->RidesOn() || It->IsPacked()) continue;
		// (Kept on its mast, it is right by the light's stand: only a look straight at it takes it.)
		const bool bHung = It->PlugAt() == uint8(DeadIronLights::EPlugAt::Coiled) && It->Info() && It->Info()->bSwitchBox;
		FVector At;
		FRotator Rot;
		It->PlugPlace(At, Rot);
		// The plug is small and lies on the floor: anywhere within PlugGrab of it counts (0.6.0's few cm were hard
		// to hit), the nearest along the look.
		const float Along = float(FVector::DotProduct(At - Eye, Dir));
		if (Along <= 0.f || Along > Reach) continue;
		if (FVector::Dist(Eye + Dir * Along, At) > (bHung ? HungPlugGrab : PlugGrab)) continue;
		const float D = float(FVector::Dist(Eye, At));
		if (D >= BestD) continue;
		BestD = D;
		Best = *It;
	}
	if (Best) Dist = BestD;
	return Best;
}

void UDIWorkLightHands::HoldingPlug(ADIWorkLight* L, APlayerController* PC, bool bWorkJust, bool bLetGoJust)
{
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	const ADIWorkPower* Pw = ADIWorkPower::Find(this);
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	float SD = Reach, GD = Reach;
	const int32 S = Pw ? Pw->SocketLookedAt(Eye, Look.Vector(), Reach, SD) : -1;
	AActor* Gen = LookedAtGenerator(Eye, Look.Vector(), GD);
	const bool bGen = Gen && (S < 0 || GD < SD);
	const float Out = float(FVector::Dist(L->LeadOut(), GetOwner()->GetActorLocation())) / 100.f;
	const float Lead = float(ADIWorkPower::Rules().CableCm) / 100.f;
	if (K)
	{
		K->ClaimAim(0.f, Claim);
		FString What = bGen ? FString::Printf(TEXT("%s: plug it into the generator"), *FDIPrompts::Key(EDIKey::Work))
			: S >= 0 ? FString::Printf(TEXT("%s: plug it into the socket"), *FDIPrompts::Key(EDIKey::Work))
			: TEXT("Look at a wall socket or the generator to plug it in");
		K->SetPrompt(FString::Printf(TEXT("The %s's plug in your hand (%.0f of its %.0f m lead out)   %s   Left mouse anywhere else: let it go"), *L->Label(), Out, Lead, *What));
	}
	if (bWorkJust && !(K && K->WorkPressTaken()))
	{
		if (K) K->TakeWorkPress(Claim);
		if (bGen) ServerPlug(L, -1, Gen);
		else if (S >= 0) ServerPlug(L, S, nullptr);
		else ServerCoil(L);
	}
	else if (bLetGoJust) ServerCoil(L);
}

AActor* UDIWorkLightHands::LookedAtGenerator(const FVector& Eye, const FVector& Dir, float& Dist) const
{
	UWorld* W = GetWorld();
	const ADIWorkPower* Pw = ADIWorkPower::Find(this);
	if (!W || !Pw) return nullptr;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkGenLook), false, GetOwner());
	FHitResult Hit;
	AActor* Best = nullptr;
	float BestD = Reach;
	const UDIGearSubsystem* Gear = UDIGearSubsystem::Get(this);
	for (AActor* G : Pw->Generators())
	{
		if (Gear && Gear->HolderOf(G)) continue;   // (in someone's arms)
		FVector Mid, Half;
		G->GetActorBounds(false, Mid, Half);
		const FVector To = Mid - Eye;
		const float D = float(To.Size());
		if (D >= BestD + Half.Size() * 0.5f || D < 1.f || FVector::DotProduct(To / D, Dir) < 0.9f) continue;
		if (W->LineTraceSingleByChannel(Hit, Eye, Mid, ECC_Visibility, Q) && Hit.GetActor() != G) continue;
		BestD = D;
		Best = G;
	}
	if (Best) Dist = BestD;
	return Best;
}

void UDIWorkLightHands::AtGenerator(AActor* Gen, float Dist, bool bInteractJust, bool bWorkJust, bool bWorkDown)
{
	// The carry hands (Gear/) own its pick-up (left mouse on its body); these add its controls, as a real one's
	// (the person, 2026-12-03): left mouse on its engine switch turns it on or off, on its start button turns it
	// over; left mouse held with a can of petrol or engine oil in your hands fills its tank or its sump. A trailer
	// fit-out's generator has no model of its own: left mouse anywhere starts or stops it. A nearer thing someone
	// else claims (a part of a truck) has the look.
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	const ADIWorkPower* Pw = ADIWorkPower::Find(this);
	APlayerController* PC = LocalPC();
	if (!Pw || !PC) return;
	if (K && K->ClaimedAim() < Dist - 10.f && K->ClaimedBy() != UDICarryHands::Claim) return;
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const EDIGenPart Part = ADIWorkPower::PartLookedAt(Gen, Eye, Look.Vector());
	const FDIGenerator* G = Pw->StateOf(Gen);
	const bool bRunning = G && (G->bRunning || G->Starting > 0.f);
	const bool bOn = G && G->bSwitchOn;
	ADIKitItem* Can = K ? K->Carrying() : nullptr;
	const FName CanKind = Can ? Can->Kind() : NAME_None;
	const DeadIronLights::Power& R = ADIWorkPower::Rules();
	const bool bPetrol = CanKind == FName(UTF8_TO_TCHAR(R.Fuel.c_str()));
	const bool bOil = CanKind == FName(UTF8_TO_TCHAR(R.OilKind.c_str()));
	const bool bDiesel = CanKind == FName(TEXT("jerry"));
	const bool bPoints = ADIWorkPower::HasPoints(Gen);
	const FString Work = FDIPrompts::Key(EDIKey::Work);
	if (K)
	{
		FString Line;
		if (Part == EDIGenPart::Switch) Line = FString::Printf(TEXT("Engine switch: %s   %s: turn it %s"), bOn ? TEXT("ON") : TEXT("OFF"), *Work, bOn ? TEXT("off") : TEXT("on"));
		else if (Part == EDIGenPart::Start)
			Line = bRunning ? FString(TEXT("Start button (it's running)"))
				: bOn ? FString::Printf(TEXT("Start button   %s: turn it over"), *Work) : FString(TEXT("Start button (turn its engine switch on first)"));
		else Line = Pw->Describe(Gen);
		const bool bFuelOff = ADIWorkPower::CapOff(G, true), bOilOff = ADIWorkPower::CapOff(G, false);
		if (bPoints && (bPetrol || bDiesel) && !bFuelOff) Line += TEXT("   (its petrol cap is on: put the can down and take the cap off first)");
		else if (bPoints && bOil && !bOilOff) Line += TEXT("   (its oil filler cap is on: put the can down and take the cap off first)");
		else if (bPetrol || bDiesel) Line += FString::Printf(TEXT("   Hold %s: fill its tank%s"), *Work, bDiesel ? TEXT(" (it runs on petrol)") : TEXT(""));
		else if (bOil) Line += FString::Printf(TEXT("   Hold %s: fill its sump"), *Work);
		else if (!bPoints) Line += FString::Printf(TEXT("   %s: %s it"), *Work, bRunning ? TEXT("stop") : TEXT("start"));
		else if (Part == EDIGenPart::None)
		{
			// (Stopped and not ready: what it wants. Its body is otherwise the carry hands' to pick up.)
			const bool bNoOil = !G || G->OilL < float(R.Kind(ADIWorkPower::KindOf(Gen)).OilMinL);
			const bool bNoFuel = !G || G->FuelL <= 0.01f;
			if (!bRunning && (bNoOil || bNoFuel))
				Line += bNoOil && bNoFuel ? TEXT("   It needs engine oil and petrol") : bNoOil ? TEXT("   It needs engine oil") : TEXT("   It needs petrol");
			Line += FString::Printf(TEXT("   %s: pick it up"), *Work);
		}
		else if (Part == EDIGenPart::Fuel)
			Line += bFuelOff ? FString::Printf(TEXT("   Petrol cap off: bring a can of petrol   %s: put the cap back on"), *Work)
							 : FString::Printf(TEXT("   %s: take the petrol cap off"), *Work);
		else if (Part == EDIGenPart::Oil)
			Line += bOilOff ? FString::Printf(TEXT("   Oil filler cap off: bring a can of engine oil   %s: put the cap back on"), *Work)
							: FString::Printf(TEXT("   %s: take the oil filler cap off"), *Work);
		K->SetPrompt(Line);
	}
	const double Now = GetWorld()->GetRealTimeSeconds();
	// With a can: left mouse held pours (and isn't a put-down), wherever it is looked at but its switch and button.
	if ((bPetrol || bOil || bDiesel) && Part != EDIGenPart::Switch && Part != EDIGenPart::Start)
	{
		if (bWorkJust && K) K->TakeWorkPress(Claim);
		if (bWorkDown && Now - LastPour >= PourEvery)
		{
			ServerPour(Gen, float(FMath::Min(Now - LastPour, 2.0 * PourEvery)));
			LastPour = Now;
		}
		if (!bWorkDown) LastPour = Now;
		return;
	}
	if (!bWorkJust || (K && K->WorkPressTaken())) return;
	if ((Part == EDIGenPart::Fuel || Part == EDIGenPart::Oil) && bPoints && !Can)
	{
		if (K) K->TakeWorkPress(Claim);
		ServerGenCap(Gen, Part == EDIGenPart::Fuel);
		return;
	}
	if (Part == EDIGenPart::Switch || Part == EDIGenPart::Start)
	{
		if (K) K->TakeWorkPress(Claim);
		if (Part == EDIGenPart::Switch) ServerGenSwitch(Gen);
		else ServerGenStart(Gen);
		return;
	}
	if (!bPoints)
	{
		if (K) K->TakeWorkPress(Claim);
		ServerGenerator(Gen);
	}
	// (Its body: the carry hands pick it up.)
}

void UDIWorkLightHands::Local()
{
	Aim = nullptr;
	Place.Hide();
	APlayerController* PC = LocalPC();
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	if (!PC || PC->bShowMouseCursor || (K && K->PanelOpen()))
	{
		StopAiming();
		return;
	}
	// (The welder's plug or torch in hand: the weld hands have the look and the click, Weld/; the pressure
	// washer's plug or gun: the washer hands, Washer/.)
	if (K && (K->HandsBusyWith() == ADIWelder::PlugBusyName || K->HandsBusyWith() == ADIWelder::TorchBusyName || K->HandsBusyWith() == ADIPressureWasher::PlugBusyName ||
				 K->HandsBusyWith() == ADIPressureWasher::GunBusyName))
		return;
	const bool bInteractJust = FDIKeys::Just(PC, EDIKey::Interact) || FDIKeys::PadJust(PC, EDIKey::Interact);
	const bool bWorkJust = FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work);
	const bool bWorkDown = FDIKeys::Down(PC, EDIKey::Work) || FDIKeys::PadDown(PC, EDIKey::Work);
	// E on its own switches the light looked at or pushed (left mouse is both Work and Interact: a click on
	// the lamp head switches it, on its stand takes it).
	const bool bSwitchJust = bInteractJust && !bWorkJust;
	// The wheel, or the pad's D-pad right/left (the AdjustUp/AdjustDown pad rows).
	const bool bUp = FDIKeys::Just(PC, EDIKey::AdjustUp) || FDIKeys::PadJust(PC, EDIKey::AdjustUp);
	const bool bDown = FDIKeys::Just(PC, EDIKey::AdjustDown) || FDIKeys::PadJust(PC, EDIKey::AdjustDown);
	const int32 Wheel = (bUp ? 1 : 0) - (bDown ? 1 : 0);
	const bool bLetGoJust = FDIKeys::Just(PC, EDIKey::Drop) || FDIKeys::PadJust(PC, EDIKey::Drop);
	// A mast light's lamps being aimed: left mouse held on them, the mouse turns and tilts them (the person,
	// 0.11.0: "left click hold and move mouse to change the directions of the lamps"); the view stays still.
	if (bAiming)
	{
		ADIWorkLight* AL = Aiming.Get();
		ADICharacter* Ch = Cast<ADICharacter>(GetOwner());
		if (!AL || !bWorkDown || !Ch || AL->IsPacked() || AL->Pusher())
			StopAiming();
		else
		{
			const FVector2D Moved = Ch->TakeHeldLook();
			if (!Moved.IsNearlyZero(0.01)) ServerAim(AL, float(Moved.X), float(Moved.Y));
			if (K)
			{
				K->ClaimAim(0.f, Claim);
				K->SetPrompt(FString::Printf(TEXT("Aiming the %s's lamps: look left, right, up or down to turn them   Let go of %s when they shine where you want"), *AL->Label(), *FDIPrompts::Key(EDIKey::Work)));
			}
			Aim = AL;
			return;
		}
	}
	// A light's plug in hand: plug it in where you look, or let it go.
	if (ADIWorkLight* PL = PlugInHand())
	{
		HoldingPlug(PL, PC, bWorkJust, bLetGoJust);
		return;
	}
	// Pushing one (left mouse held): say how to leave it and what the wheel does; nothing else is looked at.
	if (ADIWorkLight* Held = Pushing())
	{
		// Up against a truck's bed or deck: Pack (Q, the pad's B; or J, as a loose part) lifts it on to ride with her.
		ADITruck* OnTo = nullptr;
		FVector OnAt;
		FString Why;
		APawn* Me = Cast<APawn>(GetOwner());
		// Looking into a truck (her floor, the boot, her roof): the orange square there; a click lifts it on
		// (the person, 2026-12-01: "so that I can put it in the back of the scout").
		const float KeepYaw = float(DeadIronGear::Wrap(Held->GetActorRotation().Yaw - PC->GetControlRotation().Yaw));
		Place.UpdateLoadOnly(Me, PC, Held, BoxOf(Held), FVector::OneVector, KeepYaw);
		const bool bSquare = Place.bShown && Place.Truck.IsValid();
		const bool bCanLoad = !bSquare && Me && Held->LoadSpot(Me->GetActorLocation(), OnTo, OnAt, Why);
		const bool bFolded = Held->IsPacked();
		if (K)
		{
			K->ClaimAim(0.f, Claim);
			if (bFolded && !bSquare)
				K->SetPrompt(FString::Printf(TEXT("Carrying the folded %s   %s: put it down here   %s: stand it up here   (look into a truck or a car's boot to put it in)"),
					*Held->Label(), *FDIPrompts::Key(EDIKey::Work), *FDIPrompts::Key(EDIKey::Interact)));
			else if (bSquare)
				K->SetPrompt(Place.bOk ? FString::Printf(TEXT("Holding the %s   %s: lift it on, %s"), *Held->Label(), *FDIPrompts::Key(EDIKey::Work), *Place.PutWords())
									   : FString::Printf(TEXT("Holding the %s   %s"), *Held->Label(), *Place.Note));
			else
				K->SetPrompt(FString::Printf(TEXT("Holding the %s   %s: let go, it stays here   Wheel / D-pad left-right: push it further or nearer (%.1f m)   (look into a truck to put it in)%s"),
					*Held->Label(), *FDIPrompts::Key(EDIKey::Work), Held->ReachCm() / 100.f,
					bCanLoad ? *FString::Printf(TEXT("\n%s: lift it onto the truck, to take it out"), *FDIPrompts::Key(EDIKey::Pack)) : TEXT("")));
		}
		const bool bLoad = FDIKeys::Just(PC, EDIKey::Pack) || FDIKeys::PadJust(PC, EDIKey::Pack) || PC->WasInputKeyJustPressed(EKeys::J);
		const bool bClick = bWorkJust && !(K && K->WorkPressTaken());
		if (bSquare && (bClick || bLoad))
		{
			if (K) K->TakeWorkPress(Claim);
			if (Place.bOk) ServerLoadAt(Held, Place.Truck.Get(), Place.bRoof, Place.ActorAt.GetLocation(), Place.Yaw);
			else if (K) K->Say(Place.Note);
		}
		else if (bLoad)
		{
			if (bCanLoad) ServerLoad(Held);
			else if (K) K->Say(Why);
		}
		// (One click took hold of it; the next lets go, as every thing you take: the person, 2026-11-30.)
		else if (bClick || FDIKeys::Just(PC, EDIKey::Drop) || FDIKeys::PadJust(PC, EDIKey::Drop))
		{
			if (K) K->TakeWorkPress(Claim);
			LetGo();
		}
		else if (bSwitchJust && bFolded) ServerPack(Held, false);
		else if (bSwitchJust) Switch(Held);
		else if (Wheel != 0) Adjust(Held, Wheel);
		return;
	}
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	float Dist = Reach;
	ADIWorkLight* L = LookedAt(Eye, Look.Vector(), Dist);
	// The generator, if it is nearer than any light looked at.
	float GenDist = Reach;
	AActor* Gen = LookedAtGenerator(Eye, Look.Vector(), GenDist);
	// A light's plug (by its foot, or in a socket or the generator), if it is nearer than either.
	float PlugDist = Reach;
	ADIWorkLight* PlugOf = LookedAtPlug(Eye, Look.Vector(), PlugDist);
	if (PlugOf && (!L || PlugDist < Dist + 40.f) && (!Gen || PlugDist < GenDist + 15.f))
	{
		if (K)
		{
			K->ClaimAim(PlugDist, Claim);
			if (K->ClaimedBy() != Claim) return;
			const bool bIn = PlugOf->PlugAt() != uint8(DeadIronLights::EPlugAt::Coiled);
			const bool bFree = K->HandsEmpty();
			K->SetPrompt(!bFree ? FString::Printf(TEXT("The %s's plug (empty your hands with 1 to take it)"), *PlugOf->Label())
				: bIn ? FString::Printf(TEXT("The %s's plug%s   %s: pull it out"), *PlugOf->Label(), PlugOf->HasPower() ? TEXT(" (it has power)") : TEXT(""), *FDIPrompts::Key(EDIKey::Work))
				: FString::Printf(TEXT("The %s's plug   %s: take it, to plug it into a wall socket or the generator"), *PlugOf->Label(), *FDIPrompts::Key(EDIKey::Work)));
		}
		if (bWorkJust && !(K && K->WorkPressTaken()))
		{
			if (K) K->TakeWorkPress(Claim);
			if (!K || K->HandsEmpty()) ServerTakePlug(PlugOf);
			else K->Say(TEXT("Empty your hands first (1) to take the plug"));
		}
		return;
	}
	if (Gen && (!L || GenDist < Dist))
	{
		AtGenerator(Gen, GenDist, bInteractJust, bWorkJust, bWorkDown);
		return;
	}
	GenPressed = nullptr;
	if (!L) return;
	if (K)
	{
		K->ClaimAim(Dist, Claim);
		if (K->ClaimedBy() != Claim) return;
	}
	Aim = L;
	const bool bFree = !K || K->HandsEmpty();
	// One rule for every thing you take (the person, 2026-11-30): a left mouse click takes hold of it, the
	// next lets go. On a work light the click goes where you aim (their pick, 2026-11-30): the lamp head
	// switches it, the stand or base takes hold of it.
	// The lamp head switches it only when there is power to switch (unplugged, a click anywhere on it takes
	// hold: the power never stands in the way of moving it), and the under light is all lamp: a click anywhere
	// takes it, E switches it (the person, 2026-12-01: "this light need to be able to be picked up").
	// A folded one: a click picks it up (to carry, or put in a truck), E stands it up again where it lies.
	if (L->IsPacked())
	{
		if (K)
			K->SetPrompt(!bFree ? FString::Printf(TEXT("The folded %s (empty your hands with 1 to carry it)"), *L->Label())
				: L->RidesOn() ? FString::Printf(TEXT("%s: pick up the folded %s"), *FDIPrompts::Key(EDIKey::Work), *L->Label())
				: FString::Printf(TEXT("%s: pick up the folded %s   %s: stand it up"), *FDIPrompts::Key(EDIKey::Work), *L->Label(), *FDIPrompts::Key(EDIKey::Interact)));
		if (bSwitchJust) ServerPack(L, false);
		else if (bWorkJust && !(K && K->WorkPressTaken()))
		{
			if (K) K->TakeWorkPress(Claim);
			if (bFree) Push(L);
			else if (K) K->Say(TEXT("Empty your hands first (1) to carry it"));
		}
		return;
	}
	// A mast light (the tall tripod; the person, 0.11.0): what the click and the wheel do goes by where you look.
	// Its red switch switches it (not its lamps); left mouse held on the lamps and the mouse moved aims them; the
	// wheel on its column winds them up and down; the clamp knob folds it; anywhere else picks it up.
	if (L->Info() && L->Info()->HasMast())
	{
		const DeadIronLights::EZone Zone = ZoneOf(L, Eye, Look.Vector(), Dist);
		const bool bClick = bWorkJust && !(K && K->WorkPressTaken());
		const FString WorkKey = FDIPrompts::Key(EDIKey::Work);
		const FString Take = bFree ? FString::Printf(TEXT("%s: pick up the %s"), *WorkKey, *L->Label()) : FString::Printf(TEXT("The %s (empty your hands with 1 to move it)"), *L->Label());
		FString Line;
		switch (Zone)
		{
		case DeadIronLights::EZone::Lamps:
			Line = FString::Printf(TEXT("Hold %s on the lamps and look about: aim them   (its red switch switches it)"), *WorkKey);
			if (bClick)
			{
				if (K) K->TakeWorkPress(Claim);
				if (ADICharacter* Ch = Cast<ADICharacter>(GetOwner()))
				{
					Aiming = L;
					bAiming = true;
					Ch->HoldLook(true);
				}
			}
			// (A pad has no mouse to hold: its D-pad left and right tilt them, as before.)
			else if (const int32 Pad = (FDIKeys::PadJust(PC, EDIKey::AdjustUp) ? 1 : 0) - (FDIKeys::PadJust(PC, EDIKey::AdjustDown) ? 1 : 0)) Adjust(L, Pad);
			break;
		case DeadIronLights::EZone::Switch:
			Line = L->HasPower() ? FString::Printf(TEXT("%s on the red switch: switch it %s"), *WorkKey, L->IsOn() ? TEXT("off") : TEXT("on"))
								 : FString(TEXT("Its switch: no power. Take its plug off the mast, below, and plug it into a wall socket or the generator"));
			if (bClick)
			{
				if (K) K->TakeWorkPress(Claim);
				Switch(L);
			}
			break;
		case DeadIronLights::EZone::Knob:
			Line = FString::Printf(TEXT("%s on the clamp knob: fold the %s up, to carry it or put it in a truck"), *WorkKey, *L->Label());
			if (bClick)
			{
				if (K) K->TakeWorkPress(Claim);
				ServerPack(L, true);
			}
			break;
		case DeadIronLights::EZone::Mast:
			Line = FString::Printf(TEXT("Wheel on the column: raise or lower the lamps (%+.0f cm)   %s"), L->MastCm(), *Take);
			if (Wheel != 0) ServerMast(L, Wheel);
			break;
		default:
			Line = FString::Printf(TEXT("%s   (red switch: on and off   lamps: hold %s to aim   column: wheel for height   clamp knob: fold it up)"), *Take, *WorkKey);
			break;
		}
		if (K) K->SetPrompt(Line);
		if (bClick && (Zone == DeadIronLights::EZone::Mast || Zone == DeadIronLights::EZone::Stand))
		{
			if (K) K->TakeWorkPress(Claim);
			if (bFree) Push(L);
			else if (K) K->Say(TEXT("Empty your hands first (1) to move it"));
		}
		// (E on its own still switches it from anywhere on it, as it does every light.)
		else if (bSwitchJust) Switch(L);
		return;
	}
	const bool bHead = L->Info() && DeadIronLights::ClickSwitches(*L->Info(), L->HasPower(), OnHead(L, Eye, Look.Vector(), Dist));
	if (K)
	{
		const FString Take = bFree ? FString::Printf(TEXT("%s: pick up the %s"), *FDIPrompts::Key(EDIKey::Work), *L->Label())
								   : FString::Printf(TEXT("The %s (empty your hands with 1 to move it)"), *L->Label());
		// (No power, no switching: its plug is what to see to. One line, said once.)
		const bool bAllLamp = L->Info() && L->Info()->bUnderTrucks;
		const FString Power = L->HasPower() ? (bAllLamp ? FString::Printf(TEXT("   %s: switch it %s"), *FDIPrompts::Key(EDIKey::Interact), L->IsOn() ? TEXT("off") : TEXT("on"))
														   : FString(TEXT("   (aim at the lamp to switch it)")))
											: FString(TEXT("   No power: plug it in to switch it (its plug is by its foot)"));   // (the under light: a mast light's is on its mast, above)
		K->SetPrompt(bHead ? FString::Printf(TEXT("%s on the lamp: switch it %s   Wheel: tilt the lamp   (aim at its stand to pick it up)"),
								 *FDIPrompts::Key(EDIKey::Work), L->IsOn() ? TEXT("off") : TEXT("on"))
						   : FString::Printf(TEXT("%s%s   Wheel: tilt the lamp"), *Take, *Power));
	}
	if (bSwitchJust) Switch(L);
	else if (bWorkJust && !(K && K->WorkPressTaken()))
	{
		if (K) K->TakeWorkPress(Claim);
		if (bHead) Switch(L);
		else if (bFree) Push(L);
		else if (K) K->Say(TEXT("Empty your hands first (1) to move it"));
	}
	if (Wheel != 0) Adjust(L, Wheel);
}

void UDIWorkLightHands::Switch(ADIWorkLight* L) { ServerSwitch(L); }
void UDIWorkLightHands::Push(ADIWorkLight* L) { ServerPush(L); }
void UDIWorkLightHands::LetGo() { ServerLetGo(); }
void UDIWorkLightHands::Adjust(ADIWorkLight* L, int32 Notches) { ServerAdjust(L, Notches); }

bool UDIWorkLightHands::HostNearTo(const ADIWorkLight* L) const
{
	const AActor* Me = GetOwner();
	if (!Me || !L) return false;
	const float D = float(FVector::Dist(Me->GetActorLocation(), L->GetActorLocation()));
	if (D > HostNear)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] work lights: %s too far from %s (%.0f cm)"), *Me->GetName(), *L->GetName(), D);
		return false;
	}
	return true;
}

void UDIWorkLightHands::ServerSwitch_Implementation(ADIWorkLight* L)
{
	if (!HostNearTo(L)) return;
	if (!L->HostSwitch(!L->IsOn()))
		ClientSay(FString::Printf(TEXT("The %s has no power: plug it into a wall socket or a running generator"), *L->Label()));
}

void UDIWorkLightHands::ServerTakePlug_Implementation(ADIWorkLight* L)
{
	APawn* Who = Cast<APawn>(GetOwner());
	if (!Who || !L) return;
	FVector At;
	FRotator Rot;
	L->PlugPlace(At, Rot);
	if (FVector::Dist(Who->GetActorLocation(), At) > HostNear) return;
	UDIKitComponent* K = UDIKitComponent::Of(Who);
	if (K && !K->HandsEmpty())
	{
		ClientSay(TEXT("Empty your hands first (1) to take the plug"));
		return;
	}
	if (L->PlugAt() == uint8(DeadIronLights::EPlugAt::Hand)) return;
	if (ADIWorkLight* Had = PlugInHand()) Had->HostCoil();
	L->HostTakePlug(Who);
}

void UDIWorkLightHands::ServerPlug_Implementation(ADIWorkLight* L, int32 Socket, AActor* Gen)
{
	APawn* Who = Cast<APawn>(GetOwner());
	ADIWorkPower* Pw = ADIWorkPower::Find(this);
	if (!Who || !L || !Pw || L->PlugHolder() != Who) return;
	FVector At;
	FRotator Rot;
	if (Gen ? !Pw->GenOutlet(Gen, 0, At, Rot) : !Pw->SocketOutlet(Socket, 0, At, Rot)) return;
	if (FVector::Dist(Who->GetActorLocation(), At) > HostNear) return;
	int32 Outlet = 0;
	FString Why;
	if (!Pw->CanPlug(L, Socket, Gen, Outlet, Why))
	{
		ClientSay(Why);
		return;
	}
	if (Gen)
	{
		L->HostPlugGenerator(Gen, Outlet);
		const FDIGenerator* G = Pw->StateOf(Gen);
		ClientSay(G && G->bRunning ? FString::Printf(TEXT("The %s is plugged into the generator: it has power"), *L->Label())
			: FString::Printf(TEXT("The %s is plugged into the generator: switch it on and press its start button for power"), *L->Label()));
	}
	else
	{
		L->HostPlugWall(Socket, Outlet);
		ClientSay(FString::Printf(TEXT("The %s is plugged into the wall: it has power"), *L->Label()));
	}
}

void UDIWorkLightHands::ServerCoil_Implementation(ADIWorkLight* L)
{
	if (L && L->PlugHolder() == GetOwner()) L->HostCoil();
}

void UDIWorkLightHands::ServerPush_Implementation(ADIWorkLight* L)
{
	APawn* Who = Cast<APawn>(GetOwner());
	if (!Who || !HostNearTo(L)) return;
	UDIKitComponent* K = UDIKitComponent::Of(Who);
	if (K && !K->HandsEmpty())
	{
		ClientSay(TEXT("Empty your hands first (1) to push it"));
		return;
	}
	if (L->Pusher())
	{
		ClientSay(TEXT("Someone else has hold of it"));
		return;
	}
	// One at a time.
	if (ADIWorkLight* Had = Pushing()) Had->HostLetGo();
	L->HostPush(Who);
}

void UDIWorkLightHands::ServerLetGo_Implementation()
{
	if (ADIWorkLight* L = Pushing()) L->HostLetGo();
}

void UDIWorkLightHands::ServerAdjust_Implementation(ADIWorkLight* L, int32 Notches)
{
	if (!HostNearTo(L)) return;
	// (Sliding the under light out is only for the one pushing it.)
	if (L->Pusher() && L->Pusher() != GetOwner()) return;
	L->HostAdjust(FMath::Clamp(Notches, -5, 5));
}

void UDIWorkLightHands::ServerAim_Implementation(ADIWorkLight* L, float Dx, float Dy)
{
	if (!HostNearTo(L) || L->Pusher()) return;
	L->HostAim(FMath::Clamp(Dx, -400.f, 400.f), FMath::Clamp(Dy, -400.f, 400.f));
}

void UDIWorkLightHands::ServerMast_Implementation(ADIWorkLight* L, int32 Notches)
{
	if (!HostNearTo(L)) return;
	L->HostMast(FMath::Clamp(Notches, -5, 5));
}

void UDIWorkLightHands::ServerPack_Implementation(ADIWorkLight* L, bool bFold)
{
	if (!HostNearTo(L)) return;
	if (L->Pusher() && L->Pusher() != GetOwner())
	{
		ClientSay(TEXT("Someone else has hold of it"));
		return;
	}
	if (!bFold && L->RidesOn())
	{
		ClientSay(FString::Printf(TEXT("Lift the %s off the truck first, then stand it up"), *L->Label()));
		return;
	}
	if (L->HostPack(bFold))
		ClientSay(bFold ? FString::Printf(TEXT("The %s is folded up: pick it up and look into a truck or a car's boot to put it in"), *L->Label())
						: FString::Printf(TEXT("The %s is stood up: its plug is on its mast"), *L->Label()));
}

void UDIWorkLightHands::ClientSay_Implementation(const FString& S)
{
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S);
}

void UDIWorkLightHands::ServerGenerator_Implementation(AActor* Gen)
{
	ADIWorkPower* Pw = ADIWorkPower::Find(this);
	const AActor* Me = GetOwner();
	if (!Pw || !Me || !ADIWorkPower::IsGenerator(Gen) || FVector::Dist(Me->GetActorLocation(), Gen->GetActorLocation()) > HostNear) return;
	FString Say;
	Pw->HostToggle(Gen, Say, false);
	if (!Say.IsEmpty()) ClientSay(Say);
}

void UDIWorkLightHands::ServerGenSwitch_Implementation(AActor* Gen)
{
	ADIWorkPower* Pw = ADIWorkPower::Find(this);
	const AActor* Me = GetOwner();
	if (!Pw || !Me || !ADIWorkPower::IsGenerator(Gen) || FVector::Dist(Me->GetActorLocation(), Gen->GetActorLocation()) > HostNear) return;
	FString Say;
	Pw->HostSwitch(Gen, Say);
	if (!Say.IsEmpty()) ClientSay(Say);
}

void UDIWorkLightHands::ServerGenCap_Implementation(AActor* Gen, bool bFuel)
{
	ADIWorkPower* Pw = ADIWorkPower::Find(this);
	const AActor* Me = GetOwner();
	if (!Pw || !Me || !ADIWorkPower::IsGenerator(Gen) || FVector::Dist(Me->GetActorLocation(), Gen->GetActorLocation()) > HostNear) return;
	FString Say;
	Pw->HostCap(Gen, bFuel, Say);
	if (!Say.IsEmpty()) ClientSay(Say);
}

void UDIWorkLightHands::ServerGenStart_Implementation(AActor* Gen)
{
	ADIWorkPower* Pw = ADIWorkPower::Find(this);
	const AActor* Me = GetOwner();
	if (!Pw || !Me || !ADIWorkPower::IsGenerator(Gen) || FVector::Dist(Me->GetActorLocation(), Gen->GetActorLocation()) > HostNear) return;
	FString Say;
	Pw->HostStart(Gen, Say);
	if (!Say.IsEmpty()) ClientSay(Say);
}

void UDIWorkLightHands::ServerPour_Implementation(AActor* Gen, float Seconds)
{
	ADIWorkPower* Pw = ADIWorkPower::Find(this);
	APawn* Me = Cast<APawn>(GetOwner());
	UDIKitComponent* K = UDIKitComponent::Of(Me);
	ADIKitItem* Can = K ? K->Carrying() : nullptr;
	if (!Pw || !Me || !Can || !ADIWorkPower::IsGenerator(Gen)
		|| FVector::Dist(Me->GetActorLocation(), Gen->GetActorLocation()) > HostNear)
		return;
	FString Say;
	Pw->HostPour(Gen, Can, FMath::Clamp(Seconds, 0.f, 2.f * PourEvery), Say);
	if (!Say.IsEmpty()) ClientSay(Say);
}

void UDIWorkLightHands::ServerLoadAt_Implementation(ADIWorkLight* L, ADITruck* Truck, bool bRoof, FVector_NetQuantize10 Loc, float Yaw)
{
	APawn* Me = Cast<APawn>(GetOwner());
	FDILoadSpace Space;
	if (!Me || !L || !Truck || L->Pusher() != Me || !FDILoadSpace::Find(Truck, bRoof, Space)) return;
	const FVector Local = Space.Frame().InverseTransformPosition(FVector(Loc));
	FString Why;
	if (!DeadIronGear::OnRect(Space.Rect, Local.X, Local.Y, Local.Z, 40.0, 80.0) || !Space.CanReach(Me, Why, 60.f))
	{
		ClientSay(Why.IsEmpty() ? FString(TEXT("Too far away to put it there")) : Why);
		return;
	}
	L->HostLoadOn(Truck, FVector(Loc), Yaw);
	ClientSay(FString::Printf(TEXT("The %s is %s: it goes where she goes"), *L->Label(), *Space.OnWords()));
}

void UDIWorkLightHands::ServerLoad_Implementation(ADIWorkLight* L)
{
	APawn* Me = Cast<APawn>(GetOwner());
	if (!Me || !L || L->Pusher() != Me) return;
	ADITruck* T = nullptr;
	FVector At;
	FString Why;
	if (!L->LoadSpot(Me->GetActorLocation(), T, At, Why))
	{
		ClientSay(Why);
		return;
	}
	L->HostLoadOn(T, At, float(L->GetActorRotation().Yaw));
	ClientSay(FString::Printf(TEXT("The %s is on the truck: it goes where she goes"), *L->Label()));
}
