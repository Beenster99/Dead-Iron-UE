#include "Game/DIStartTest.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIFixComponent.h"
#include "Game/DICharacter.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "InputKeyEventArgs.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/DISession.h"
#include "Shed/DIShedSubsystem.h"
#include "UI/DIInputDevice.h"
#include "UI/DIPrompts.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckLamps.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Workshop/DITeardownComponent.h"

ADIStartTest::ADIStartTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIStartTest::StartIfAsked(UWorld* World, bool bTitle)
{
	if (!World || !FParse::Param(FCommandLine::Get(), TEXT("DIStartTest"))) return;
	for (TActorIterator<ADIStartTest> It(World); It; ++It) return;
	ADIStartTest* T = World->SpawnActor<ADIStartTest>();
	if (!T) return;
	T->bTitle = bTitle;
	if (!bTitle) T->Step = EStep::Arrive;
	UE_LOG(LogDeadIron, Log, TEXT("DI TEST start: start and drive on %s (%s)"), *World->GetMapName(), bTitle ? TEXT("from the title") : TEXT("playing"));
}

void ADIStartTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *S); }

void ADIStartTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s (on screen: %s)"), *S, *Why, *Hints());
	Quit();
}

void ADIStartTest::Quit()
{
	if (bDone) return;
	bDone = true;
	// (Nothing left held down.)
	if (bStarterHeld) Key(EDIKey::Starter, false);
	if (bThrottleHeld) Key(EDIKey::Throttle, false);
	Key(EDIKey::Work, false);
	Key(EDIKey::AltWork, false);
	if (bAll) Pass(TEXT("start"));
	else { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED start: see the lines above")); }
	UKismetSystemLibrary::QuitGame(this, PC(), EQuitPreference::Quit, false);
}

APlayerController* ADIStartTest::PC() const { return GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr; }

UDIFixComponent* ADIStartTest::Fix() const { return Her.IsValid() ? Her->FindComponentByClass<UDIFixComponent>() : nullptr; }

void ADIStartTest::Go(EStep Next)
{
	Step = Next;
	StepAge = 0.0;
}

void ADIStartTest::Key(EDIKey K, bool bDown)
{
	APlayerController* P = PC();
	const FKey Bound = FDIKeys::Get(K, 0);
	if (!P || !Bound.IsValid()) return;
	// As the keyboard sends it: the player input sees it, and the mapped actions with it.
	P->InputKey(FInputKeyEventArgs::CreateSimulated(Bound, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	if (K == EDIKey::Starter) bStarterHeld = bDown;
	if (K == EDIKey::Throttle) bThrottleHeld = bDown;
}

void ADIStartTest::Tap(EDIKey K)
{
	Key(K, true);
	Taps.Add(TPair<EDIKey, int32>(K, 4));
}

FString ADIStartTest::Hints() const
{
	return FString::Join(FDIPrompts::LastDrawn(), TEXT(" | "));
}

bool ADIStartTest::HintSays(const FString& Part) const
{
	for (const FString& L : FDIPrompts::LastDrawn())
		if (L.Contains(Part)) return true;
	return false;
}

ADITruck* ADIStartTest::OrderTruck(APawn* Me)
{
	// The shed's noticeboard orders her, as a player does (once; then she's the nearest truck).
	if (!bOrdered && UDIShedSubsystem::HasBoard(GetWorld()))
	{
		bOrdered = true;
		FString Why;
		if (ADITruck* T = UDIShedSubsystem::HostOrder(this, TEXT("ranger"), Me, &Why)) return T;
		UE_LOG(LogDeadIron, Warning, TEXT("start: the noticeboard couldn't order the Ranger: %s"), *Why);
	}
	ADITruck* Best = nullptr;
	double BestD = FMath::Square(10000.0);
	for (TActorIterator<ADITruck> It(GetWorld()); It; ++It)
	{
		if (It->IsTrailer()) continue;
		const double D = FVector::DistSquared(It->GetActorLocation(), Me->GetActorLocation());
		if (D < BestD)
		{
			BestD = D;
			Best = *It;
		}
	}
	return Best;
}

UDITeardownComponent* ADIStartTest::Teardown() const { return Her.IsValid() ? Her->FindComponentByClass<UDITeardownComponent>() : nullptr; }

bool ADIStartTest::StandAndLook(APawn* Me, const FVector& Look, const FVector& From)
{
	FVector At = From;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIStartTestStand), false);
	Q.AddIgnoredActor(Me);
	if (Her.IsValid()) Q.AddIgnoredActor(Her.Get());
	if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 300), At - FVector(0, 0, 1000), ECC_WorldStatic, Q)) At = Hit.ImpactPoint + FVector(0, 0, 95);
	const bool bMoved = Me->TeleportTo(At, FRotator(0.f, (Look - At).Rotation().Yaw, 0.f)) || Me->TeleportTo(At, FRotator::ZeroRotator, false, true);
	// The eyes on the point.
	if (AController* C = Me->GetController())
	{
		const FVector Eye = Me->GetPawnViewLocation();
		C->SetControlRotation((Look - Eye).Rotation());
	}
	return bMoved;
}

bool ADIStartTest::OnScreen(const UPrimitiveComponent* C) const
{
	APlayerController* P = PC();
	if (!P || !C || !C->IsVisible()) return false;
	// Most of it in the frame: its middle and the four corners of its bounds' middle slice.
	int32 X = 0, Y = 0;
	P->GetViewportSize(X, Y);
	const FBoxSphereBounds B = C->Bounds;
	int32 In = 0;
	for (const FVector& O : {FVector::ZeroVector, FVector(B.BoxExtent.X, 0, 0), FVector(-B.BoxExtent.X, 0, 0), FVector(0, B.BoxExtent.Y, 0), FVector(0, -B.BoxExtent.Y, 0)})
	{
		FVector2D S;
		if (P->ProjectWorldLocationToScreen(B.Origin + O * 0.7, S, false) && S.X >= 0 && S.Y >= 0 && S.X <= X && S.Y <= Y) In++;
	}
	return In >= 3;
}

FString ADIStartTest::TyreClash(const UStaticMeshComponent* Jack) const
{
	UDITeardownComponent* TD = Teardown();
	if (!TD || !Jack || !Her.IsValid()) return TEXT("no jack drawn");
	// Each mesh's own box, turned into her frame (the jack lies along her, the tyres turn in it), a few
	// centimetres in. (Boxes along the world's axes grow when she stands at an angle, as on the Estate:
	// build 8 failed here on world boxes.)
	const FTransform Frame = Her->GetActorTransform();
	auto InHer = [&Frame](const UStaticMeshComponent* C, double In) {
		FBox Out(ForceInit);
		const FBox L = C->GetStaticMesh() ? C->GetStaticMesh()->GetBoundingBox() : FBox(ForceInit);
		if (!L.IsValid) return Out;
		const FTransform& X = C->GetComponentTransform();
		for (int32 c = 0; c < 8; c++)
			Out += Frame.InverseTransformPosition(X.TransformPosition(FVector(c & 1 ? L.Max.X : L.Min.X, c & 2 ? L.Max.Y : L.Min.Y, c & 4 ? L.Max.Z : L.Min.Z)));
		return Out.IsValid ? Out.ExpandBy(-In) : Out;
	};
	const FBox J = InHer(Jack, 2.0);
	if (!J.IsValid) return TEXT("the jack has no model");
	for (int32 w = 0; w < 8; w++)
		if (const UStaticMeshComponent* M = TD->MeshOf(FName(*FString::Printf(TEXT("wheel%d"), w))))
			if (M->IsVisible())
			{
				const FBox Tyre = InHer(M, 3.0);
				if (Tyre.IsValid && Tyre.Intersect(J))
					return FString::Printf(TEXT("the jack runs into wheel%d (in her frame, jack %s, tyre %s; she faces %s)"), w, *J.ToString(), *Tyre.ToString(), *Frame.Rotator().ToString());
			}
	return FString();
}

bool ADIStartTest::StandAtDoor(APawn* Me, ADITruck* T)
{
	// Her left, beside the cab (her right is her actor's +X, her nose -Y): the first spot that is at her door.
	const FTransform Frame(FRotator(0.f, T->GetActorRotation().Yaw, 0.f), T->GetActorLocation());
	for (float Y = -300.f; Y <= 300.f; Y += 20.f)
		for (float X = -150.f; X >= -400.f; X -= 20.f)
		{
			FVector At = Frame.TransformPosition(FVector(X, Y, 0.f));
			FHitResult Hit;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIStartTestDoor), false);
			Q.AddIgnoredActor(T);
			Q.AddIgnoredActor(Me);
			if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 300), At - FVector(0, 0, 1000), ECC_WorldStatic, Q)) At = Hit.ImpactPoint + FVector(0, 0, 95);
			if (!T->NearDoor(At)) continue;
			const FRotator Face = (T->GetActorLocation() - At).GetSafeNormal2D().Rotation();
			const bool bMoved = Me->TeleportTo(At, Face) || Me->TeleportTo(At, Face, false, true);
			if (AController* C = Me->GetController()) C->SetControlRotation(Face);
			UE_LOG(LogDeadIron, Log, TEXT("start: at her door, %s (%s)"), *At.ToString(), bMoved ? TEXT("moved") : TEXT("NOT moved"));
			return bMoved;
		}
	return false;
}

void ADIStartTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	StepAge += DeltaSeconds;
	for (int32 i = Taps.Num() - 1; i >= 0; i--)
		if (--Taps[i].Value <= 0)
		{
			Key(Taps[i].Key, false);
			Taps.RemoveAt(i);
		}
	if (Age > Timeout)
	{
		Fail(TEXT("start:time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), Timeout, int32(Step)));
		return;
	}
	APlayerController* P = PC();
	APawn* Me = P ? P->GetPawn() : nullptr;
	ADITruck* T = Her.Get();
	switch (Step)
	{
	case EStep::Title:
		// (The title's own pawn, its camera over the yard, is not a player: only a character counts.)
		if (Cast<ADICharacter>(Me))
		{
			Go(EStep::Arrive);
			return;
		}
		if (bPressedPlay || Age < 3.0) return;
		if (UDISession* S = UDISession::Get(this))
		{
			bPressedPlay = true;
			S->StartMap = UWorld::RemovePIEPrefix(GetWorld()->GetOutermost()->GetName());
			UE_LOG(LogDeadIron, Log, TEXT("start: Start Solo from the title, on %s"), *S->StartMap);
			S->PlaySolo();
		}
		else Fail(TEXT("start:play"), TEXT("no session to play with"));
		return;
	case EStep::Arrive:
		if (!Cast<ADICharacter>(Me))
		{
			if (StepAge > 60.0) Fail(TEXT("start:play"), TEXT("no character after Start Solo"));
			return;
		}
		if (StepAge < 4.0) return;   // (the world settled: the truck stood, fitted out)
		Pass(TEXT("start:play"));
		Go(EStep::Truck);
		return;
	case EStep::Truck:
		Her = T = OrderTruck(Me);
		if (!T)
		{
			if (StepAge > 15.0) Fail(TEXT("start:truck"), TEXT("no truck within 100 m of the player to drive"));
			return;
		}
		if (!Fix() || StepAge < 2.0) return;
		UE_LOG(LogDeadIron, Log, TEXT("start: %s (%s) at %s"), *T->GetName(), *T->Kind.ToString(), *T->GetActorLocation().ToString());
		Pass(TEXT("start:truck"));
		if (Fix()->HostFaults().Num() == 0) Pass(TEXT("start:healthy"));
		else
		{
			Fail(TEXT("start:healthy"), TEXT("she was found with ") + FString::Join(Fix()->HostFaults(), TEXT(", ")));
			return;
		}
		// The trolley jack first, on foot: in hand, under her sill, up and down (the person, 0.2.0).
		if (UDIKitComponent* K = UDIKitComponent::Of(Me)) K->ServerSetTool(TEXT("jack"));
		Go(EStep::JackHand);
		return;
	case EStep::JackHand:
	{
		UDITeardownComponent* TD = Teardown();
		if (StepAge < 1.5) return;
		const UDIKitComponent* K = UDIKitComponent::Of(Me);
		if (K && K->InHand() == TEXT("jack") && OnScreen(K->InHandMesh()))
			Pass(FString::Printf(TEXT("start:jack-in-hand (%s)"), K->InHandMesh()->GetStaticMesh() ? *K->InHandMesh()->GetStaticMesh()->GetName() : TEXT("no mesh")));
		else
		{
			Fail(TEXT("start:jack-in-hand"), K && K->InHand() == TEXT("jack") ? TEXT("the jack in hand is off the screen")
				: FString::Printf(TEXT("the jack didn't come to hand (the player is %s; %s)"), Me ? *Me->GetClass()->GetName() : TEXT("nobody"),
					!K ? TEXT("no kit on them") : *FString::Printf(TEXT("in hand: %s, hands busy with: %s, carrying: %s"),
						K->InHand().IsNone() ? TEXT("nothing") : *K->InHand().ToString(), K->HandsBusyWith().IsNone() ? TEXT("nothing") : *K->HandsBusyWith().ToString(),
						K->Carrying() ? *K->Carrying()->GetName() : TEXT("nothing"))));
			return;
		}
		for (int32 i = 0; TD && i < TD->JackPlaceCount(); i++)
			if (TD->JackPlaceName(i).Contains(TEXT("left sill, behind"))) JackPlace = i;
		FVector At, Along;
		if (!TD || JackPlace < 0 || !TD->JackPlaceAt(JackPlace, At, Along))
		{
			Fail(TEXT("start:jack-set"), TEXT("no jacking point at her left sill"));
			return;
		}
		UE_LOG(LogDeadIron, Log, TEXT("start: %d jacking places on her; %s at %s"), TD->JackPlaceCount(), *TD->JackPlaceName(JackPlace), *At.ToString());
		// Crouched by her side, 1.6 m out, looking at the point.
		StandAndLook(Me, At, At - Along * 160.f);
		Go(EStep::JackSet);
		return;
	}
	case EStep::JackSet:
	{
		UDITeardownComponent* TD = Teardown();
		if (StepAge < 1.0) return;
		if (StepAge < 1.1)
		{
			if (!HintSays(TEXT("left sill")))
			{
				Fail(TEXT("start:jack-set"), TEXT("looking at her left sill with the jack, nothing says so"));
				return;
			}
			Tap(EDIKey::Interact);
			return;
		}
		if (TD->HasJack(JackPlace))
		{
			Pass(TEXT("start:jack-set (") + Hints() + TEXT(")"));
			Key(EDIKey::Work, true);
			DriveFrom = T->GetActorLocation();
			Go(EStep::JackUp);
		}
		else if (StepAge > 4.0) Fail(TEXT("start:jack-set"), FString::Printf(TEXT("%s didn't set the jack"), *FDIKeys::Text(EDIKey::Interact)));
		return;
	}
	case EStep::JackUp:
	{
		UDITeardownComponent* TD = Teardown();
		if (StepAge < 5.0) return;
		Key(EDIKey::Work, false);
		const float Lift = TD->JackLift(JackPlace);
		const UStaticMeshComponent* J = TD->JackMeshAt(JackPlace);
		const UStaticMesh* Model = ADIKitItem::ModelOf(TEXT("jack"));
		const FString Clash = TyreClash(J);
		if (Lift < 0.1f) Fail(TEXT("start:jack-up"), FString::Printf(TEXT("5 s pumping lifted it %.0f cm"), Lift * 100.f));
		else if (!Model || !J || J->GetStaticMesh() != Model) Fail(TEXT("start:jack-up"), TEXT("the jack under her is drawn as a box, not its model"));
		else if (!Clash.IsEmpty()) Fail(TEXT("start:jack-up"), Clash);
		else
		{
			Pass(FString::Printf(TEXT("start:jack-up %.0f cm, she rose %.0f cm"), Lift * 100.f, float(T->GetActorLocation().Z - DriveFrom.Z)));
			Key(EDIKey::AltWork, true);
			Go(EStep::JackDown);
		}
		return;
	}
	case EStep::JackDown:
	{
		UDITeardownComponent* TD = Teardown();
		if (TD->JackLift(JackPlace) <= 0.005f)
		{
			Key(EDIKey::AltWork, false);
			Tap(EDIKey::Interact);
			Go(EStep::JackAway);
		}
		else if (StepAge > 10.0)
		{
			Key(EDIKey::AltWork, false);
			Fail(TEXT("start:jack-down"), TEXT("10 s and she wasn't let down"));
		}
		return;
	}
	case EStep::JackAway:
	{
		UDITeardownComponent* TD = Teardown();
		if (StepAge < 0.5) return;
		if (!TD->HasJack(JackPlace))
		{
			Pass(TEXT("start:jack-down"));
			if (UDIKitComponent* K = UDIKitComponent::Of(Me)) K->ServerEmptyHands();
			if (!StandAtDoor(Me, T)) Fail(TEXT("start:door"), TEXT("couldn't stand at her driver's door"));
			else Go(EStep::Door);
		}
		else if (StepAge > 3.0) Fail(TEXT("start:jack-down"), TEXT("let down, E didn't take the jack away"));
		return;
	}
	case EStep::Door:
		if (StepAge < 1.0) return;
		if (PadPhase == 0)
		{
			if (HintSays(FDIKeys::Text(EDIKey::Board) + TEXT(": get in"))) Pass(TEXT("start:door-hint"));
			else
			{
				Fail(TEXT("start:door-hint"), TEXT("at her door nothing says how to get in"));
				return;
			}
			// What she is, first in the box, as the player looks at her (Look/DILookDescriber; the person, 30 Nov
			// 2026: "when i roll my mouse over an object its should be described to me in the tooltip section").
			{
				const FString Said = FDIPrompts::Described();
				const bool bFirst = FDIPrompts::LastDrawn().Num() > 0 && FDIPrompts::LastDrawn()[0] == FDIPrompts::Resolve(Said);
				if (Said.Contains(TEXT("Ranger")) && bFirst) Pass(TEXT("start:look-said (") + Said + TEXT(")"));
				else
				{
					Fail(TEXT("start:look-said"), FString::Printf(TEXT("looking at her door, the box's first line isn't what she is (described: \"%s\"; box: %s)"), *Said, *Hints()));
					return;
				}
			}
			// The same hint as a pad shows it: the PlayStation's name for Y, then Xbox's (Docs/Prompts.md).
			FDIInputDevice::SetForTest(DeadIronPrompts::EDevice::PlayStation);
			PadPhase = 1;
			PadAt = StepAge;
			return;
		}
		if (StepAge - PadAt < 0.4) return;
		if (PadPhase == 1)
		{
			const FString Want = FDIPrompts::Resolve(FDIPrompts::Key(EDIKey::Board)) + TEXT(": get in");
			FDIInputDevice::SetForTest(DeadIronPrompts::EDevice::Xbox);
			PadPhase = 2;
			PadAt = StepAge;
			if (HintSays(Want) && !Want.StartsWith(FDIKeys::Text(EDIKey::Board) + TEXT(":"))) Pass(TEXT("start:door-hint-playstation (") + Hints() + TEXT(")"));
			else
			{
				FDIInputDevice::SetForTest(TOptional<DeadIronPrompts::EDevice>());
				Fail(TEXT("start:door-hint-playstation"), FString::Printf(TEXT("with a PlayStation pad the door's hint didn't say %s (it said: %s)"), *Want, *Hints()));
			}
			return;
		}
		{
			const FString Want = FDIPrompts::Resolve(FDIPrompts::Key(EDIKey::Board)) + TEXT(": get in");
			const bool bSays = HintSays(Want);
			const FString Said = Hints();
			FDIInputDevice::SetForTest(TOptional<DeadIronPrompts::EDevice>());
			if (bSays) Pass(TEXT("start:door-hint-xbox (") + Said + TEXT(")"));
			else
			{
				Fail(TEXT("start:door-hint-xbox"), FString::Printf(TEXT("with an Xbox pad the door's hint didn't say %s (it said: %s)"), *Want, *Said));
				return;
			}
		}
		Tap(EDIKey::Board);
		Go(EStep::Board);
		return;
	case EStep::Board:
		if (Me == T)
		{
			Pass(TEXT("start:got-in"));
			Go(EStep::Master);
		}
		else if (StepAge > 5.0) Fail(TEXT("start:got-in"), FString::Printf(TEXT("%s at her door didn't put the player in her seat"), *FDIKeys::Text(EDIKey::Board)));
		return;
	case EStep::Master:
		if (StepAge < 1.0) return;
		if (StepAge < 1.1)
		{
			if (HintSays(FDIKeys::Text(EDIKey::Master))) Pass(TEXT("start:hint (") + Hints() + TEXT(")"));
			else
			{
				Fail(TEXT("start:hint"), TEXT("in her seat nothing says to turn the master switch on"));
				return;
			}
			if (!T->ShownControls().bMaster) Tap(EDIKey::Master);
			return;
		}
		if (T->ShownControls().bMaster)
		{
			Pass(TEXT("start:master"));
			Tap(EDIKey::Lights);
			Go(EStep::Lamps);
		}
		else if (StepAge > 5.0) Fail(TEXT("start:master"), FString::Printf(TEXT("%s didn't turn the master switch on"), *FDIKeys::Text(EDIKey::Master)));
		return;
	case EStep::Lamps:
	{
		// Her headlamps on with the Lights key (L), as a player does at dusk.
		if (StepAge < 1.0) return;
		const UDITruckLamps* Lamps = T->FindComponentByClass<UDITruckLamps>();
		if (!T->ShownControls().bLights)
		{
			Fail(TEXT("start:lamps"), FString::Printf(TEXT("%s didn't switch her headlamps on"), *FDIKeys::Text(EDIKey::Lights)));
			return;
		}
		if (!Lamps || !Lamps->HeadLit() || (Lamps->Beams() > 0 && Lamps->HeadGlow() <= 0.f) || !Lamps->TailLit())
		{
			Fail(TEXT("start:lamps"), Lamps ? FString::Printf(TEXT("switched on, but drawn dark (%d beams, %d glasses, head glass %.2f)"), Lamps->Beams(), Lamps->Glasses(), Lamps->HeadGlow()) : FString(TEXT("she has no lamps")));
			return;
		}
		Pass(FString::Printf(TEXT("start:lamps (%d beams, %d glasses)"), Lamps->Beams(), Lamps->Glasses()));
		Go(EStep::Stop);
		return;
	}
	case EStep::Stop:
		if (StepAge < 0.5) return;
		if (T->ShownControls().bStop && StepAge < 0.6) Tap(EDIKey::Stop);
		if (!T->ShownControls().bStop)
		{
			Key(EDIKey::Starter, true);
			Go(EStep::Crank);
		}
		else if (StepAge > 4.0) Fail(TEXT("start:stop"), TEXT("the stop knob stayed out"));
		return;
	case EStep::Crank:
		if (T->ShownRunning())
		{
			Key(EDIKey::Starter, false);
			Pass(FString::Printf(TEXT("start:runs (%.1f s on the starter)"), StepAge));
			Go(EStep::Settle);
		}
		else if (StepAge > 12.0)
		{
			Key(EDIKey::Starter, false);
			Fail(TEXT("start:runs"), FString::Printf(TEXT("12 s on the starter and she never ran (cranking: %s, %.0f rpm)"), T->ShownCranking() ? TEXT("yes") : TEXT("no"), T->ShownRpm()));
		}
		return;
	case EStep::Settle:
		if (StepAge < 3.0) return;
		if (!T->ShownRunning())
		{
			Fail(TEXT("start:keeps-running"), TEXT("she stalled after starting"));
			return;
		}
		Pass(TEXT("start:keeps-running (") + Hints() + TEXT(")"));
		if (T->ShownControls().bHandbrake) Tap(EDIKey::Handbrake);
		Go(EStep::Off);
		return;
	case EStep::Off:
		if (StepAge < 0.5) return;
		if (T->ShownControls().bHandbrake)
		{
			if (StepAge > 3.0) Fail(TEXT("start:drove"), FString::Printf(TEXT("%s didn't let the handbrake off"), *FDIKeys::Text(EDIKey::Handbrake)));
			return;
		}
		Tap(EDIKey::GearUp);
		Go(EStep::Gear);
		return;
	case EStep::Gear:
		if (StepAge < 0.5) return;
		if (T->ShownControls().Gear < 1)
		{
			if (StepAge > 3.0) Fail(TEXT("start:drove"), FString::Printf(TEXT("%s didn't put her in first gear"), *FDIKeys::Text(EDIKey::GearUp)));
			return;
		}
		DriveFrom = T->GetActorLocation();
		Key(EDIKey::Throttle, true);
		Go(EStep::Drive);
		return;
	case EStep::Drive:
	{
		const float Went = float(FVector::Dist2D(T->GetActorLocation(), DriveFrom));
		if (Went >= DriveCm)
		{
			Key(EDIKey::Throttle, false);
			Pass(FString::Printf(TEXT("start:drove %.1f m in %.1f s"), Went / 100.f, StepAge));
			Key(EDIKey::Brake, true);
			Go(EStep::Brake);
		}
		else if (StepAge > 20.0)
		{
			Key(EDIKey::Throttle, false);
			Fail(TEXT("start:drove"), FString::Printf(TEXT("%s held 20 s and she went %.1f m (running: %s)"), *FDIKeys::Text(EDIKey::Throttle), Went / 100.f, T->ShownRunning() ? TEXT("yes") : TEXT("stalled")));
		}
		return;
	}
	case EStep::Brake:
		if (StepAge < 2.0) return;
		if (const UDITruckLamps* Lamps = T->FindComponentByClass<UDITruckLamps>(); !Lamps || !Lamps->BrakeLit())
		{
			Key(EDIKey::Brake, false);
			Fail(TEXT("start:brake-lamps"), FString::Printf(TEXT("%s held 2 s and her brake lamps stayed dark"), *FDIKeys::Text(EDIKey::Brake)));
			return;
		}
		Pass(TEXT("start:brake-lamps"));
		Key(EDIKey::Brake, false);
		Go(EStep::Done);
		Quit();
		return;
	default:
		return;
	}
}
