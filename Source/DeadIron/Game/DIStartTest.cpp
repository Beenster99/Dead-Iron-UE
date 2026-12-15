#include "Game/DIStartTest.h"

#include "DeadIron.h"
#include "Engine/OverlapResult.h"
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
#include "Sim/Vehicle/Truck.h"
#include "Vehicle/DITruckLamps.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Workshop/DITeardownComponent.h"
#include "Gear/DICarryHands.h"
#include "Gear/DIGearSubsystem.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Upgrades/Upgrades.h"
#include "Components/CapsuleComponent.h"

ADIStartTest::ADIStartTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIStartTest::StartIfAsked(UWorld* World, bool bTitle)
{
	const bool bStand = FParse::Param(FCommandLine::Get(), TEXT("DIStandTest"));
	if (!World || (!bStand && !FParse::Param(FCommandLine::Get(), TEXT("DIStartTest")))) return;
	for (TActorIterator<ADIStartTest> It(World); It; ++It) return;
	ADIStartTest* T = World->SpawnActor<ADIStartTest>();
	if (!T) return;
	T->bTitle = bTitle;
	T->bStandMode = bStand;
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
	if (bAll) Pass(bStandMode ? TEXT("stand") : TEXT("start"));
	else { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: see the lines above"), bStandMode ? TEXT("stand") : TEXT("start")); }
	UKismetSystemLibrary::QuitGame(this, PC(), EQuitPreference::Quit, false);
}

APlayerController* ADIStartTest::PC() const { return GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr; }

UDIFixComponent* ADIStartTest::Fix() const { return Her.IsValid() ? Her->FindComponentByClass<UDIFixComponent>() : nullptr; }

void ADIStartTest::Go(EStep Next)
{
	Step = Next;
	StepAge = 0.0;
	Done = 0;
}

bool ADIStartTest::Once(int32 Mark)
{
	if (Done >= Mark) return false;
	Done = Mark;
	return true;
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

bool ADIStartTest::FloorUnder(const FVector& At) const
{
	// The floor under a stand's foot there: its middle and four corners 18 cm out all meet something within 70 cm
	// below the point (a pit's edge or the pit itself is not that).
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIStartTestFloor), false);
	for (TActorIterator<ADITruck> It(GetWorld()); It; ++It) Q.AddIgnoredActor(*It);
	for (const FVector2D O : {FVector2D(0, 0), FVector2D(18, 18), FVector2D(-18, 18), FVector2D(18, -18), FVector2D(-18, -18)})
	{
		FHitResult Hit;
		const FVector From = At + FVector(O.X, O.Y, 10.0);
		if (!GetWorld()->LineTraceSingleByChannel(Hit, From, From - FVector(0, 0, 300), ECC_Visibility, Q) || Hit.ImpactPoint.Z < At.Z - 70.0) return false;
	}
	return true;
}

UDITeardownComponent* ADIStartTest::Teardown() const { return Her.IsValid() ? Her->FindComponentByClass<UDITeardownComponent>() : nullptr; }

bool ADIStartTest::LookAtThing(APawn* Me, AActor* A, float Dist, FString* Why)
{
	if (!Me || !A) return false;
	UWorld* W = GetWorld();
	FVector Mid, Half;
	A->GetActorBounds(false, Mid, Half);
	const ACharacter* C = Cast<ACharacter>(Me);
	const float HalfH = C && C->GetCapsuleComponent() ? C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	// From wherever round it there is room to stand and it can be seen: sixteen ways round, the way to her
	// first, then further off (the axle stands stand together, close to the shed's other things), always
	// within a hand's reach of it (UDICarryHands::Reach, 260 cm).
	const FVector Toward = Her.IsValid() ? (Her->GetActorLocation() - Mid).GetSafeNormal2D() : FVector(1, 0, 0);
	const float Yaw0 = Toward.IsNearlyZero() ? 0.f : float(Toward.Rotation().Yaw);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIStartTestBeside), false, Me);
	FString Blocked, Unseen;
	for (const float Extra : {0.f, 40.f, 90.f, 140.f})
		for (int32 i = 0; i < 16; i++)
		{
			// (0, +1, -1, +2, -2 ... steps of 22.5 degrees from the way to her.)
			const int32 Turn = (i + 1) / 2 * (i % 2 ? 1 : -1);
			const FVector Dir = FRotator(0.f, Yaw0 + Turn * 22.5f, 0.f).Vector();
			FVector Stand = FVector(Mid.X, Mid.Y, Mid.Z - Half.Z) + Dir * (Dist + Extra + FMath::Max(Half.X, Half.Y));
			// (Its floor there: the shed's floor, not the foot of the stand.)
			FHitResult Floor;
			if (W->LineTraceSingleByChannel(Floor, Stand + FVector(0, 0, 150), Stand - FVector(0, 0, 150), ECC_WorldStatic, Q)) Stand.Z = Floor.ImpactPoint.Z;
			Stand.Z += HalfH + 2.f;
			const FVector Eye = Stand + FVector(0, 0, HalfH * 0.8f);
			if (FVector::Dist(Eye, Mid) > 240.f) continue;
			TArray<FOverlapResult> Ins;
			if (W->OverlapMultiByChannel(Ins, Stand, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(40.f, HalfH - 5.f), Q))
			{
				if (Blocked.IsEmpty() && Ins.Num() && Ins[0].GetActor()) Blocked = Ins[0].GetActor()->GetName();
				continue;
			}
			FHitResult Sight;
			if (W->LineTraceSingleByChannel(Sight, Eye, Mid, ECC_Visibility, Q) && Sight.GetActor() != A)
			{
				if (Unseen.IsEmpty() && Sight.GetActor()) Unseen = Sight.GetActor()->GetName();
				continue;
			}
			Me->SetActorLocationAndRotation(Stand, FRotator(0.f, (Mid - Eye).Rotation().Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
			// (Aimed from the player's own eyes there, not the guess at them: the hands look from those.)
			const FVector Real = Me->GetPawnViewLocation();
			if (AController* Ctl = Me->GetController()) Ctl->SetControlRotation((Mid - Real).Rotation());
			return true;
		}
	if (Why) *Why = FString::Printf(TEXT("no room beside it (first in the way: %s), or it can't be seen from there (first in the way: %s)"), Blocked.IsEmpty() ? TEXT("none") : *Blocked, Unseen.IsEmpty() ? TEXT("none") : *Unseen);
	return false;
}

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

void ADIStartTest::LookAtJack(APawn* Me, const UDITeardownComponent* TD) const
{
	const UStaticMeshComponent* J = TD ? TD->JackMeshAt(JackPlace) : nullptr;
	AController* C = Me ? Me->GetController() : nullptr;
	if (!J || !C) return;
	const FVector At = J->Bounds.Origin + FVector(0, 0, J->Bounds.BoxExtent.Z * 0.3);
	C->SetControlRotation((At - Me->GetPawnViewLocation()).Rotation());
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
		if (bStandMode && TD)
		{
			// The stand's axle end: the first with the floor under it, and the jack under that side's sill.
			bool bFound = false;
			for (const TCHAR* S : {TEXT("left"), TEXT("right")})
				for (const TCHAR* E : {TEXT("front"), TEXT("back")})
					for (int32 i = 0; !bFound && i < TD->JackPlaceCount(); i++)
					{
						FVector JP, A;
						if (TD->JackPlaceName(i) == FString::Printf(TEXT("her %s axle's %s end"), E, S) && TD->JackPlaceAt(i, JP, A) && FloorUnder(JP))
						{
							Side = S, End = E;
							bFound = true;
						}
					}
			UE_LOG(LogDeadIron, Log, TEXT("stand: under her %s axle's %s end%s"), *End, *Side, bFound ? TEXT("") : TEXT(" (no end has the floor under it)"));
		}
		for (int32 i = 0; TD && i < TD->JackPlaceCount(); i++)
			if (TD->JackPlaceName(i).Contains(Side + TEXT(" sill, behind"))) JackPlace = i;
		FVector At, Along;
		if (!TD || JackPlace < 0 || !TD->JackPlaceAt(JackPlace, At, Along))
		{
			Fail(TEXT("start:jack-set"), TEXT("no jacking point at her ") + Side + TEXT(" sill"));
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
			// (Once: every frame of the window would be another press.)
			if (!Once(1)) return;
			if (!HintSays(Side + TEXT(" sill")))
			{
				Fail(TEXT("start:jack-set"), TEXT("looking at her ") + Side + TEXT(" sill with the jack, nothing says so"));
				return;
			}
			// With the jack in hand the box says only what the jack does: no hint for where the player stands
			// (her door, the CB set), and she is "it" (the person, 1 Dec 2026: "they should only show the buttons
			// for the tool in hand"; Sim/Prompts/PromptPick).
			{
				FString Off;
				for (const FString& L : FDIPrompts::LastDrawn())
				{
					if (L.Contains(TEXT("driving seat")) || L.Contains(TEXT("driver's door")) || L.Contains(TEXT("CB set"))) Off = L;
					for (const TCHAR* W : {TEXT(" she "), TEXT(" her "), TEXT("She "), TEXT("Her "), TEXT(" her:"), TEXT(" she's ")})
						if ((TEXT(" ") + L + TEXT(" ")).Contains(W, ESearchCase::CaseSensitive)) Off = L;
				}
				if (Off.IsEmpty()) Pass(TEXT("start:prompts-for-tool (") + Hints() + TEXT(")"));
				else
				{
					Fail(TEXT("start:prompts-for-tool"), FString::Printf(TEXT("with the jack in hand the box said \"%s\" (%s)"), *Off, *Hints()));
					return;
				}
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
			if (bStandMode)
			{
				// The axle stands: the shed's shown (every upgrade the team could own), hands emptied.
				if (UDIUpgradeSubsystem* U = UDIUpgradeSubsystem::Get(this))
					for (int32 Pass2 = 0; Pass2 < 3; ++Pass2)
						for (const DeadIronUpgrades::FUpgrade& Up : UDIUpgradeSubsystem::Catalogue().All())
						{
							FString Say;
							U->HostGrant(UTF8_TO_TCHAR(Up.Id.c_str()), Say);
						}
				if (UDIKitComponent* K = UDIKitComponent::Of(Me)) K->ServerEmptyHands();
				Go(EStep::StandFetch);
				return;
			}
			// Let down and taken away with empty hands, looking at the jack itself (the person, 2026-12-15: a jack
			// set under the Scout couldn't be let down or picked up at all, with the jack in hand or none).
			if (UDIKitComponent* K = UDIKitComponent::Of(Me)) K->ServerEmptyHands();
			bLowering = false;
			Go(EStep::JackDown);
		}
		return;
	}
	case EStep::JackDown:
	{
		UDITeardownComponent* TD = Teardown();
		LookAtJack(Me, TD);
		if (!bLowering)
		{
			if (StepAge < 1.0) return;
			if (HintSays(TEXT("The jack under")) && HintSays(TEXT("let it down")))
			{
				Key(EDIKey::AltWork, true);
				bLowering = true;
			}
			else if (StepAge > 4.0) Fail(TEXT("start:jack-down"), TEXT("empty-handed at the jack, nothing says Right mouse lets it down (") + Hints() + TEXT(")"));
			return;
		}
		if (TD->JackLift(JackPlace) <= 0.005f)
		{
			Key(EDIKey::AltWork, false);
			bLowering = false;
			Go(EStep::JackAway);
		}
		else if (StepAge > 12.0)
		{
			Key(EDIKey::AltWork, false);
			Fail(TEXT("start:jack-down"), FString::Printf(TEXT("empty-handed, Right mouse held 10 s left it up %.0f cm"), TD->JackLift(JackPlace) * 100.f));
		}
		return;
	}
	case EStep::JackAway:
	{
		UDITeardownComponent* TD = Teardown();
		LookAtJack(Me, TD);
		if (StepAge < 0.5) return;
		if (StepAge < 0.6)
		{
			// (Once: every frame of the window would be another press.)
			if (!Once(1)) return;
			if (!HintSays(TEXT("take it away")))
			{
				Fail(TEXT("start:jack-away"), TEXT("empty-handed at the jack let down, nothing says Left mouse takes it away (") + Hints() + TEXT(")"));
				return;
			}
			Tap(EDIKey::Work);
			return;
		}
		if (!TD->HasJack(JackPlace))
		{
			Pass(TEXT("start:jack-down"));
			Pass(TEXT("start:jack-away (empty hands)"));
			if (UDIKitComponent* K = UDIKitComponent::Of(Me)) K->ServerEmptyHands();
			if (!StandAtDoor(Me, T)) Fail(TEXT("start:door"), TEXT("couldn't stand at her driver's door"));
			else Go(EStep::Door);
		}
		else if (StepAge > 3.0) Fail(TEXT("start:jack-away"), TEXT("empty-handed, Left mouse at the jack let down didn't take it away (") + Hints() + TEXT(")"));
		return;
	}
	case EStep::StandFetch:
	{
		// The axle stand nearest her, shown now its upgrade is the team's; the player beside it, looking at it.
		const UDIGearSubsystem* G = UDIGearSubsystem::Get(this);
		if (StepAge < 1.0 || !G) return;
		// (Nearest her first; the next if there's no room to stand by it.)
		TArray<AActor*> Stands;
		for (AActor* A : G->All())
			if (A && !A->IsHidden() && G->IsStand(A) && !G->HolderOf(A)) Stands.Add(A);
		if (Stands.IsEmpty())
		{
			if (StepAge > 6.0) Fail(TEXT("stand:fetch"), TEXT("no axle stand to be seen, with the Axle stands upgrade granted"));
			return;
		}
		const FVector HerAt = T->GetActorLocation();
		Stands.Sort([&HerAt](const AActor& L, const AActor& R) { return FVector::DistSquared(L.GetActorLocation(), HerAt) < FVector::DistSquared(R.GetActorLocation(), HerAt); });
		AActor* Best = nullptr;
		FString Why;
		for (AActor* A : Stands)
			if (LookAtThing(Me, A, 50.f, Why.IsEmpty() ? &Why : nullptr))
			{
				Best = A;
				break;
			}
		if (!Best)
		{
			Fail(TEXT("stand:fetch"), FString::Printf(TEXT("nowhere to stand beside any of the %d axle stands; by %s, %s"), Stands.Num(), *Stands[0]->GetName(), *Why));
			return;
		}
		const double BestD = FVector::DistSquared(Best->GetActorLocation(), HerAt);
		StandActor = Best;
		Pass(FString::Printf(TEXT("stand:fetch (%s, %.0f m from her)"), *Best->GetName(), FMath::Sqrt(BestD) / 100.0));
		StandRaiseWas = G->RaiseOf(Best);
		Go(EStep::StandWind);
		return;
	}
	case EStep::StandTake:
	{
		const UDIGearSubsystem* G = UDIGearSubsystem::Get(this);
		AActor* S = StandActor.Get();
		UDITeardownComponent* TD = Teardown();
		if (StepAge < 1.0 || !G || !S || !TD) return;
		if (StepAge < 1.1)
		{
			// (Once: every frame of the window would be another press.)
			if (!Once(1)) return;
			if (!HintSays(TEXT("pick up the axle stand")))
			{
				Fail(TEXT("stand:pickup"), TEXT("looking at the axle stand, nothing says it can be picked up"));
				return;
			}
			Tap(EDIKey::Work);
			return;
		}
		if (G->HeldBy(Me) != S)
		{
			if (StepAge > 4.0) Fail(TEXT("stand:pickup"), FString::Printf(TEXT("%s didn't pick the axle stand up"), *FDIKeys::Text(EDIKey::Work)));
			return;
		}
		Pass(TEXT("stand:pickup"));
		// Under her front axle's left end (her front left wheel off the floor on the sill's jack), from her left side.
		for (int32 i = 0; i < TD->JackPlaceCount(); i++)
			if (TD->JackPlaceName(i).Contains(End + TEXT(" axle's ") + Side + TEXT(" end"))) StandPlace = i;
		FVector At, Along;
		if (StandPlace < 0 || !TD->JackPlaceAt(StandPlace, At, Along))
		{
			Fail(TEXT("stand:set"), TEXT("no jacking point at her ") + End + TEXT(" axle's ") + Side + TEXT(" end"));
			return;
		}
		// (Her right is her actor's +X: her left side, 1.5 m out from the point.)
		const FVector Left = -FRotator(0.f, T->GetActorRotation().Yaw, 0.f).Vector() * (Side == TEXT("left") ? 1.f : -1.f);
		StandAndLook(Me, At, At + Left * 150.f);
		Go(EStep::StandSet);
		return;
	}
	case EStep::StandSet:
	{
		const UDIGearSubsystem* G = UDIGearSubsystem::Get(this);
		UDITeardownComponent* TD = Teardown();
		AActor* S = StandActor.Get();
		if (StepAge < 1.0 || !G || !TD || !S) return;
		if (StepAge < 1.1)
		{
			// (Once: every frame of the window would be another press.)
			if (!Once(1)) return;
			if (!HintSays(TEXT("set the stand under its ") + End + TEXT(" axle's ") + Side + TEXT(" end")))
			{
				Fail(TEXT("stand:set"), TEXT("carrying the stand under her ") + End + TEXT(" axle's ") + Side + TEXT(" end, nothing says it goes there"));
				return;
			}
			Tap(EDIKey::Work);
			return;
		}
		float Head = 0.f;
		if (G->HeldBy(Me) || !TD->HasStand(StandPlace, &Head))
		{
			if (StepAge > 4.0)
				Fail(TEXT("stand:set"), FString::Printf(TEXT("%s didn't set it under her (%s)"), *FDIKeys::Text(EDIKey::Work), G->HeldBy(Me) ? TEXT("still carried") : TEXT("put down, not under the point")));
			return;
		}
		FVector At, Along;
		TD->JackPlaceAt(StandPlace, At, Along);
		StandRaiseWas = G->RaiseOf(S);
		Pass(FString::Printf(TEXT("stand:set (wound up %.1f cm; its head %.1f cm under the point)"), G->RaiseOf(S), float(At.Z) - Head));
		// The jack in hand again, at her sill: let her down onto the stand.
		if (UDIKitComponent* K = UDIKitComponent::Of(Me)) K->ServerSetTool(TEXT("jack"));
		TD->JackPlaceAt(JackPlace, At, Along);
		StandAndLook(Me, At, At - Along * 160.f);
		Go(EStep::StandLower);
		return;
	}
	case EStep::StandWind:
	{
		const UDIGearSubsystem* G = UDIGearSubsystem::Get(this);
		AActor* S = StandActor.Get();
		if (StepAge < 1.0 || !G || !S) return;
		if (StepAge < 1.1)
		{
			// (Once: every frame of the window would be another press.)
			if (!Once(1)) return;
			// The wheel winds the stand the hands see: that one, if they see another of the stands.
			const UDICarryHands* H = Me ? Me->FindComponentByClass<UDICarryHands>() : nullptr;
			AActor* Seen = H ? H->At() : nullptr;
			if (Seen != S)
			{
				if (!Seen || !G->IsStand(Seen))
				{
					Fail(TEXT("stand:wind"), FString::Printf(TEXT("looking at %s, the hands see %s"), *S->GetName(), Seen ? *Seen->GetName() : TEXT("nothing")));
					return;
				}
				UE_LOG(LogDeadIron, Log, TEXT("stand: the hands see %s, not %s: winding that one"), *Seen->GetName(), *S->GetName());
				StandActor = S = Seen;
				StandRaiseWas = G->RaiseOf(S);
			}
			if (!HintSays(TEXT("wind it up / down")))
			{
				Fail(TEXT("stand:wind"), TEXT("looking at the stand, nothing says the wheel winds it"));
				return;
			}
			Tap(EDIKey::AdjustUp);
			return;
		}
		if (StepAge < 2.0) return;
		if (StepAge < 2.1)
		{
			// (Once: every frame of the window would be another press.)
			if (!Once(2)) return;
			const float Up = G->RaiseOf(S);
			if (Up < StandRaiseWas + 1.f)
			{
				// (What the game itself says to a notch up on it from here: the wheel or the winding at fault.)
				FString Why;
				UDIGearSubsystem* GW = UDIGearSubsystem::Get(this);
				const bool bWound = GW && GW->HostRaise(Me, S, 1, Why);
				Fail(TEXT("stand:wind"), FString::Printf(TEXT("a notch of the wheel up left %s at %.1f cm (from %.1f, %.0f cm from the player); winding it a notch directly %s, now %.1f cm"),
					*S->GetName(), Up, StandRaiseWas, Me ? FVector::Dist2D(Me->GetActorLocation(), S->GetActorLocation()) : -1.f,
					bWound ? TEXT("worked") : *FString::Printf(TEXT("was refused (\"%s\")"), *Why), GW ? GW->RaiseOf(S) : -1.f));
				return;
			}
			Tap(EDIKey::AdjustDown);
			return;
		}
		if (StepAge < 3.0) return;
		if (FMath::Abs(G->RaiseOf(S) - StandRaiseWas) > 0.5f)
		{
			Fail(TEXT("stand:wind"), FString::Printf(TEXT("up a notch and down a notch, it is at %.1f cm, not %.1f"), G->RaiseOf(S), StandRaiseWas));
			return;
		}
		Pass(TEXT("stand:wind"));
		Go(EStep::StandTake);
		return;
	}
	case EStep::StandLower:
	{
		UDITeardownComponent* TD = Teardown();
		if (StepAge < 1.0) return;
		// (b26 and b27: the hands offered her far sill here, so Right mouse let nothing down. The look goes to the
		// jack's own head until the prompt is the jack's; then the button.)
		// (b28: the look was set once, so as the jack came down the look slid off it onto her far sill, and Right
		// mouse held there let nothing more down: 6 cm left. The look follows the jack's head all the way down.)
		const UStaticMeshComponent* J = TD->JackMeshAt(JackPlace);
		if (J && Me)
		{
			const FVector Head = J->Bounds.Origin + FVector(0, 0, J->Bounds.BoxExtent.Z * 0.8);
			if (AController* C = Me->GetController()) C->SetControlRotation((Head - Me->GetPawnViewLocation()).Rotation());
		}
		if (!bLowering)
		{
			if (HintSays(TEXT("The jack under")))
			{
				Key(EDIKey::AltWork, true);
				bLowering = true;
				StepAge = 1.1;
				return;
			}
			if (StepAge > 3.0)
				Fail(TEXT("stand:holds"), FString::Printf(TEXT("looking at the jack under her %s sill, the prompt is not the jack's (%s; the jack %s, %.0f cm from the eye)"), *Side, *Hints(),
					J ? TEXT("drawn") : TEXT("not drawn"), J && Me ? float(FVector::Dist(J->Bounds.Origin, Me->GetPawnViewLocation())) : -1.f));
			return;
		}
		if (TD->JackLift(JackPlace) <= 0.005f)
		{
			Key(EDIKey::AltWork, false);
			Go(EStep::StandHolds);
		}
		else if (StepAge > 14.0)
		{
			Key(EDIKey::AltWork, false);
			Fail(TEXT("stand:holds"), FString::Printf(TEXT("13 s of %s and the jack is still up %.0f cm"), *FDIKeys::Text(EDIKey::AltWork), TD->JackLift(JackPlace) * 100.f));
		}
		return;
	}
	case EStep::StandHolds:
	{
		UDITeardownComponent* TD = Teardown();
		if (StepAge < 3.0) return;
		float Head = 0.f;
		FVector At, Along;
		const int32 Wheel = TD->JackPlaceWheel(StandPlace);
		const DeadIronSim::TruckState* S = T->SimState();
		const double Load = S && Wheel >= 0 && Wheel < int32(S->Wheels.size()) ? S->Wheels[size_t(Wheel)].Load : 1e9;
		if (!TD->HasStand(StandPlace, &Head) || !TD->JackPlaceAt(StandPlace, At, Along))
			Fail(TEXT("stand:holds"), TEXT("let down, there's no stand under her ") + End + TEXT(" axle's ") + Side + TEXT(" end"));
		else if (FMath::Abs(At.Z - Head) > 3.0)
			Fail(TEXT("stand:holds"), FString::Printf(TEXT("let down, her point is %.1f cm from the stand's head (she %s)"), float(At.Z - Head), At.Z > Head ? TEXT("didn't come down on it") : TEXT("went through it")));
		else if (Load > 200.0)
			Fail(TEXT("stand:holds"), FString::Printf(TEXT("let down onto the stand, her %s %s wheel carries %.0f N"), *End, *Side, Load));
		else
		{
			Pass(FString::Printf(TEXT("stand:holds (her point %.1f cm over its head, her wheel %.0f N)"), float(At.Z - Head), Load));
			Quit();
		}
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
			// What it is, named at the pointer as the player looks at it, not in the box (Look/DILookDescriber; the
			// person, 1 Dec 2026: "The mouse over should have text (at the pointer location) to describe the thing
			// you are looking at").
			{
				const FString Said = FDIPrompts::Described();
				const FString Hover = FDIPrompts::LastHover();
				const bool bInBox = !Said.IsEmpty() && FDIPrompts::LastDrawn().Contains(FDIPrompts::Resolve(Said));
				if (Said.Contains(TEXT("Ranger")) && Hover.Contains(TEXT("Ranger")) && !bInBox) Pass(TEXT("start:look-said (") + Hover + TEXT(")"));
				else
				{
					Fail(TEXT("start:look-said"), FString::Printf(TEXT("looking at her door, the pointer doesn't name her, or the box still does (described: \"%s\"; pointer: \"%s\"; box: %s)"),
						*Said, *Hover, *Hints()));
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
			// (Once: every frame of the window would be another press.)
			if (!Once(1)) return;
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
