#include "Recovery/DILiftBagTest.h"

#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kit/DIKitComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Recovery/DILiftBag.h"
#include "Recovery/DILiftBagHands.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"

namespace DILiftBagTestDetail
{
const TCHAR* TestTag = TEXT("liftbag");
constexpr double MostSeconds = 360.0;
} // namespace DILiftBagTestDetail
using namespace DILiftBagTestDetail;

ADILiftBagTest::ADILiftBagTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	SetReplicates(false);
}

void ADILiftBagTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DILiftBagTest"))) return;
	for (TActorIterator<ADILiftBagTest> It(World); It; ++It) return;
	if (World->SpawnActor<ADILiftBagTest>())
	{
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: liftbag"));
	}
}

ADICharacter* ADILiftBagTest::Player() const
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
}

void ADILiftBagTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), TestTag, *S); }

void ADILiftBagTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), TestTag, *S, *Why);
	Quit();
}

void ADILiftBagTest::Quit()
{
	if (bDone) return;
	bDone = true;
	for (EDIKey K : Held.Array()) Key(K, false);
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), TestTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADILiftBagTest::Next()
{
	++Step;
	StepAge = 0.0;
	bWorking = false;
}

void ADILiftBagTest::Key(EDIKey K, bool bDown)
{
	if (bDown == Held.Contains(K)) return;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FKey Bound = FDIKeys::Get(K, 0);
	if (!PC || !Bound.IsValid()) return;
	PC->InputKey(FInputKeyEventArgs::CreateSimulated(Bound, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	if (bDown) Held.Add(K);
	else Held.Remove(K);
}

void ADILiftBagTest::Tap(EDIKey K)
{
	Key(K, true);
	Taps.Add(TPair<EDIKey, int32>(K, 3));
}

void ADILiftBagTest::LookAt(const FVector& At, const FVector& From, float Back)
{
	ADICharacter* P = Player();
	if (!P) return;
	FVector Away = (From - At).GetSafeNormal2D();
	if (Away.IsNearlyZero()) Away = FVector(1, 0, 0);
	const float Half = P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	// (A floor the pawn's capsule stands on there, clear of the Scout, near the height it stands at now; else the nearest
	// way round from `From`, or a little further off, that has one. The bag and its hose don't count.)
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DILiftBagTestStand), false, P);
	for (TActorIterator<ADILiftBag> It(GetWorld()); It; ++It) Q.AddIgnoredActor(*It);
	FVector Stand = At + Away * Back;
	Stand.Z = At.Z + Half + 5.f;
	// (Near the floor the player stands on now: the bag's own ground is a guess where no trace finds any.)
	if (P->GetCharacterMovement() && P->GetCharacterMovement()->IsMovingOnGround()) GroundFeetZ = float(P->GetActorLocation().Z) - Half;
	const float FeetZ = GroundFeetZ;
	bool bFound = false;
	for (const float Further : {0.f, 80.f, 160.f})
	for (const float Turn : {0.f, 45.f, -45.f, 90.f, -90.f, 135.f, -135.f, 180.f})
	{
		if (bFound) break;
		FVector Try = At + Away.RotateAngleAxis(Turn, FVector::UpVector) * (Back + Further);
		FHitResult Hit;
		// (Swept with the pawn's own capsule: a visibility trace stood it in the Scout's spare wheel, and pushed out of that it
		// fell through the shed's floor for ever, treading the pump at nothing.)
		const float Radius = P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleRadius() : 40.f;
		if (!GetWorld()->SweepSingleByChannel(Hit, Try + FVector(0, 0, 200), Try - FVector(0, 0, 200), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius, Half), Q)
			|| Hit.bStartPenetrating || Cast<ADITruck>(Hit.GetActor()) || FMath::Abs(Hit.ImpactPoint.Z - FeetZ) > 60.f)
			continue;
		Stand = FVector(Try.X, Try.Y, Hit.Location.Z + 2.f);
		bFound = true;
	}
	if (!bFound)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("DI liftbag: no floor to stand on within %.0f cm of %s"), Back + 160.f, *At.ToString());
	}
	const FVector Eye = Stand + FVector(0, 0, P->BaseEyeHeight);
	const FRotator Face = (At - Eye).Rotation();
	P->SetActorLocationAndRotation(Stand, FRotator(0.f, Face.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	if (UCharacterMovementComponent* M = P->GetCharacterMovement()) M->StopMovementImmediately();
	if (AController* C = P->GetController()) C->SetControlRotation(Face);
}

void ADILiftBagTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	StepAge += DeltaSeconds;
	for (int32 i = Taps.Num() - 1; i >= 0; --i)
		if (--Taps[i].Value <= 0)
		{
			Key(Taps[i].Key, false);
			Taps.RemoveAt(i);
		}
	if (Age > MostSeconds) return Fail(TEXT("time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), MostSeconds, Step));
	ADICharacter* P = Player();
	UDIKitComponent* K = UDIKitComponent::Of(P);
	UDILiftBagSubsystem* Bags = UDILiftBagSubsystem::Get(this);
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	const UDILiftBagHands* Hands = P ? P->FindComponentByClass<UDILiftBagHands>() : nullptr;
	ADITruck* S = Scout.Get();
	ADILiftBag* B = Bags && P ? Bags->BagOf(P) : nullptr;
	switch (Step)
	{
	case 0:   // setup: a Scout of its own on the shed's truck bay, laid on its side
	{
		if (Age < 10.0 || !P || !K || !Bags || !Trucks) return;
		if (!Hands) return Fail(TEXT("setup"), TEXT("the player has no lifting bag hands (UDILiftBagHands)"));
		AActor* Bay = nullptr;
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
			if (It->ActorHasTag(FName(TEXT("DITruckBay")))) Bay = *It;
		if (!Bay) return Fail(TEXT("setup"), TEXT("this map has no truck bay (an actor tagged DITruckBay)"));
		for (ADITruck* T : TArray<ADITruck*>(Trucks->All()))
			if (IsValid(T) && FVector::Dist2D(T->GetActorLocation(), Bay->GetActorLocation()) < 900.f) T->Destroy();
		Scout = S = Trucks->Spawn(TEXT("scout"), Bay->GetActorLocation() + FVector(0, 0, 60), float(Bay->GetActorRotation().Yaw));
		if (!S || !S->SimState()) return Fail(TEXT("setup"), TEXT("couldn't stand a Scout"));
		Next();
		return;
	}
	case 1:
		if (!S) return Fail(TEXT("setup"), TEXT("the Scout went"));
		if (StepAge < 3.0) return;
		if (StepAge < 3.5)
		{
			if (!bWorking) S->LayOver(UE_HALF_PI);
			bWorking = true;
			return;
		}
		if (StepAge < 9.0) return;
		if (!S->IsOver()) return Fail(TEXT("setup"), FString::Printf(TEXT("laid on its side, it didn't stay over (up %.2f)"), S->GetActorUpVector().Z));
		Pass(TEXT("setup (the Scout on its side on the truck bay)"));
		Next();
		return;
	case 2:   // nokey: Backspace near it does nothing
	{
		if (!S) return Fail(TEXT("nokey"), TEXT("the Scout went"));
		if (StepAge < 0.5)
		{
			LookAt(S->GetActorLocation(), S->GetActorLocation() + FVector(400, 0, 0), 350.f);
			return;
		}
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (!bWorking && PC)
		{
			PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::BackSpace, IE_Pressed, 1.f));
			bWorking = true;
			return;
		}
		if (StepAge < 1.0) return;
		if (PC) PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::BackSpace, IE_Released, 0.f));
		if (StepAge < 4.0) return;
		if (!S->IsOver()) return Fail(TEXT("nokey"), TEXT("Backspace stood it up: the old auto-right is still there"));
		Pass(TEXT("nokey (Backspace does nothing)"));
		Next();
		return;
	}
	case 3:   // lay: the bag in hand, a left click at the Scout
	{
		if (!S) return Fail(TEXT("lay"), TEXT("the Scout went"));
		if (StepAge < 0.3)
		{
			K->HostSetTool(ADILiftBag::Item);
			LookAt(S->GetActorLocation(), S->GetActorLocation() + FVector(400, 0, 0), 350.f);
			return;
		}
		if (StepAge < 1.5) return;
		if (!bWorking)
		{
			if (K->InHand() != ADILiftBag::Item) return Fail(TEXT("lay"), TEXT("the lifting bag (liftBag) couldn't be taken in hand: is it in Data/Kit/items.json as a tool?"));
			if (!Hands->PromptNow().Contains(TEXT("lay the lifting bag"))) return Fail(TEXT("lay"), FString::Printf(TEXT("looking at the Scout with the bag, the prompt was \"%s\""), *Hands->PromptNow()));
			Tap(EDIKey::Work);
			bWorking = true;
			return;
		}
		if (StepAge < 3.0) return;
		if (!B) return Fail(TEXT("lay"), TEXT("a left click didn't lay the bag"));
		if (FVector::Dist2D(B->Middle, S->GetActorLocation()) > 250.f) return Fail(TEXT("lay"), FString::Printf(TEXT("laid %.0f cm from the Scout's middle"), FVector::Dist2D(B->Middle, S->GetActorLocation())));
		Pass(FString::Printf(TEXT("lay (%.0f cm from its middle, the bag's in hand no more: %s)"), FVector::Dist2D(B->Middle, S->GetActorLocation()), *K->InHand().ToString()));
		Next();
		return;
	}
	case 4:   // pump: the foot pump, left click held at the bag, until the Scout stands
	{
		if (!S || !B) return Fail(TEXT("pump"), TEXT("the Scout or the bag went"));
		if (StepAge < 0.3)
		{
			K->HostSetTool(FName(TEXT("pump")));
			LookAt(B->Mouth(), B->Mouth() + B->Along() * 200.f, 150.f);
			return;
		}
		if (!bWorking)
		{
			Key(EDIKey::Work, true);
			bWorking = true;
		}
		// (Keep looking at it as the player is moved by nothing: the Scout might roll toward them.)
		if (FMath::Fmod(StepAge, 5.0) < DeltaSeconds)
		{
			LookAt(B->Mouth(), B->Mouth() + B->Along() * 200.f, 150.f);
			// (How it's going, for tuning: the bag's pressure, height and push, and the Scout's lean.)
			UE_LOG(LogDeadIron, Display, TEXT("DI liftbag pump %.0f s: %.2f bar, %.0f cm high, pushing %.2f t, %s; Scout up %.2f, %.0f cm from the bag's middle, her middle %.0f cm over it"), StepAge, B->Pressure / 1e5f, B->LiftCm,
				B->LoadN / 9806.65f, B->Feed == uint8(DeadIronSim::EBagFeed::Pump) ? TEXT("on the pump") : TEXT("NOT on the pump"), S->GetActorUpVector().Z, FVector::Dist2D(B->Middle, S->GetActorLocation()),
				S->GetActorLocation().Z - B->Middle.Z);
		}
		MostLoad = FMath::Max(MostLoad, B->LoadN);
		MostLift = FMath::Max(MostLift, B->LiftCm);
		if (S->IsOver() && StepAge < 180.0) return;
		Key(EDIKey::Work, false);
		if (S->IsOver()) return Fail(TEXT("pump"), FString::Printf(TEXT("three minutes treading and it's still over (the bag rose to %.0f cm, pushed %.1f t at most, %s)"), MostLift, MostLoad / 9806.65f,
			B->Feed == uint8(DeadIronSim::EBagFeed::Pump) ? TEXT("on the pump") : TEXT("NOT on the pump")));
		Pass(FString::Printf(TEXT("pump (stood up after %.0f s; the bag rose to %.0f cm, pushed %.1f t at most)"), StepAge, MostLift, MostLoad / 9806.65f));
		Next();
		return;
	}
	case 5:   // hoseon: empty hands at the hose's end, a left click puts it on the Scout's exhaust (the pump put away, it came off the pump)
	case 6:   // hoseoff: a left click again takes it off; it lets down
	{
		const bool bOn = Step == 5;
		const TCHAR* Name = bOn ? TEXT("hoseon") : TEXT("hoseoff");
		if (!B) return Fail(Name, TEXT("the bag went"));
		if (StepAge < 0.3)
		{
			K->HostSetTool(NAME_None);
			LookAt(B->Mouth(), B->Mouth() + B->Along() * 200.f, 150.f);
			return;
		}
		if (StepAge < 1.5) return;
		if (!bWorking)
		{
			if (bOn && B->Feed != uint8(DeadIronSim::EBagFeed::None)) return Fail(Name, TEXT("the foot pump put away, its hose stayed on the pump"));
			Tap(EDIKey::Work);
			bWorking = true;
			return;
		}
		if (StepAge < (bOn ? 3.0 : 12.0)) return;
		if (bOn)
		{
			if (B->Feed != uint8(DeadIronSim::EBagFeed::Exhaust) || B->HoseOn != S) return Fail(Name, FString::Printf(TEXT("a left click at its hose didn't put it on the Scout's exhaust (prompt \"%s\")"), *Hands->PromptNow()));
			Pass(TEXT("hoseon (on the Scout's exhaust)"));
		}
		else
		{
			if (B->Feed != uint8(DeadIronSim::EBagFeed::None)) return Fail(Name, FString::Printf(TEXT("a left click at its hose didn't take it off (prompt \"%s\")"), *Hands->PromptNow()));
			if (B->LiftCm > 50.f) return Fail(Name, FString::Printf(TEXT("ten seconds with its hose off it's still %.0f cm high"), B->LiftCm));
			Pass(FString::Printf(TEXT("hoseoff (let down to %.0f cm)"), B->LiftCm));
		}
		Next();
		return;
	}
	case 7:   // rollup
		if (StepAge < 0.3)
		{
			if (B)
			{
				// (From its side away from the Scout, now standing by it: from hers, she is what a left click finds.)
				FVector Side = B->Along().RotateAngleAxis(90.f, FVector::UpVector);
				if (S && FVector::DotProduct(Side, S->GetActorLocation() - B->Top()) > 0.f) Side = -Side;
				LookAt(B->Top(), B->Top() + Side * 200.f, 180.f);
			}
			return;
		}
		if (StepAge < 1.5) return;
		if (!bWorking)
		{
			UE_LOG(LogDeadIron, Display, TEXT("DI liftbag rollup: clicking with the aim claimed by %s, %.0f cm from its middle, prompt \"%s\""), *K->ClaimedBy().ToString(), B ? FVector::Dist2D(P->GetActorLocation(), FVector(B->Middle)) : 0.f, *Hands->PromptNow().Replace(TEXT("\n"), TEXT(" / ")));
			Tap(EDIKey::Work);
			bWorking = true;
			return;
		}
		if (StepAge < 3.0) return;
		if (B) return Fail(TEXT("rollup"), FString::Printf(TEXT("a left click on the let-down bag didn't roll it up (prompt \"%s\"; the aim claimed by %s; %.0f cm from its middle)"), *Hands->PromptNow(), *K->ClaimedBy().ToString(), FVector::Dist2D(P->GetActorLocation(), FVector(B->Middle))));
		Pass(TEXT("rollup"));
		Quit();
		return;
	default: return;
	}
}
