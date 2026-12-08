#include "Vehicle/DIBayTest.h"

#include "DeadIron.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "EngineUtils.h"
#include "Fix/DIBatteryLocker.h"
#include "Fix/DIFixComponent.h"
#include "Fix/DIFixHands.h"
#include "Fix/DIHandLevers.h"
#include "Gear/DIGearSubsystem.h"
#include "Gear/Gear.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kit/DIKitComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Recovery/DIRecoveryHands.h"
#include "Recovery/DIRecoveryState.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "Shed/DIShedSubsystem.h"
#include "Trailer/DITrailerComponent.h"
#include "Trailer/DITrailerHands.h"
#include "Sim/Recovery/Recovery.h"
#include "UI/DIPrompts.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckLamps.h"
#include "Vehicle/DITruckReach.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Workshop/DITeardownComponent.h"

ADIBayTest::ADIBayTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIBayTest::StartIfAsked(UWorld* World)
{
	if (!World || !FParse::Param(FCommandLine::Get(), TEXT("DIBayTest"))) return;
	for (TActorIterator<ADIBayTest> It(World); It; ++It) return;
	if (World->SpawnActor<ADIBayTest>())
	{
		UE_LOG(LogDeadIron, Log, TEXT("DI TEST bay: lamps, engine bay and towing on %s"), *World->GetMapName());
	}
}

void ADIBayTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *S); }

void ADIBayTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s (on screen: %s)"), *S, *Why, *Hints());
	Quit();
}

void ADIBayTest::Miss(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s (on screen: %s)"), *S, *Why, *Hints());
}

void ADIBayTest::Quit()
{
	if (bDone) return;
	bDone = true;
	for (const EDIKey K : Held.Array()) Key(K, false);
	if (bAll) Pass(TEXT("bay"));
	else { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED bay: see the lines above")); }
	UKismetSystemLibrary::QuitGame(this, PC(), EQuitPreference::Quit, false);
}

APlayerController* ADIBayTest::PC() const { return GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr; }

void ADIBayTest::Go(EStep Next)
{
	Step = Next;
	StepAge = 0.0;
}

void ADIBayTest::Key(EDIKey K, bool bDown)
{
	if (bDown == Held.Contains(K)) return;
	APlayerController* P = PC();
	const FKey Bound = FDIKeys::Get(K, 0);
	if (!P || !Bound.IsValid()) return;
	P->InputKey(FInputKeyEventArgs::CreateSimulated(Bound, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	if (bDown) Held.Add(K);
	else Held.Remove(K);
}

void ADIBayTest::Tap(EDIKey K)
{
	if (const double* Was = LastTap.Find(K); Was && Age - *Was < 0.3) return;
	LastTap.Add(K, Age);
	Key(K, true);
	Taps.Add(TPair<EDIKey, int32>(K, 4));
}

FString ADIBayTest::Hints() const { return FString::Join(FDIPrompts::LastDrawn(), TEXT(" | ")); }

namespace
{
	// Empty when her drawn winch line ends within EndCm of End and no point of it strays more than SpanCm from
	// End; else what is wrong (0.5.0: every new truck's line ran off to the world's origin).
	FString LineFault(const ADIRecoveryState* RS, const ADITruck* T, const FVector& End, double EndCm, double SpanCm)
	{
		TArray<FVector> Line;
		if (!RS->WinchLineDrawn(T, Line)) return TEXT("no winch line is drawn");
		if (FVector::Dist(Line.Last(), End) > EndCm)
			return FString::Printf(TEXT("the line ends %.0f cm from where it should (at %s)"), float(FVector::Dist(Line.Last(), End)), *Line.Last().ToCompactString());
		double Far = 0.0;
		for (const FVector& P : Line) Far = FMath::Max(Far, FVector::Dist(P, End));
		if (Far > SpanCm) return FString::Printf(TEXT("the line strays %.0f cm from its hook (allowed %.0f)"), float(Far), float(SpanCm));
		return FString();
	}
}

bool ADIBayTest::HintSays(const FString& Part) const
{
	for (const FString& L : FDIPrompts::LastDrawn())
		if (L.Contains(Part)) return true;
	return false;
}

bool ADIBayTest::StandAt(APawn* Me, const FVector& From, const FVector& At, bool bForce)
{
	FVector Feet = From;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIBayTestStand), false);
	Q.AddIgnoredActor(Me);
	for (TActorIterator<ADITruck> It(GetWorld()); It; ++It) Q.AddIgnoredActor(*It);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Feet + FVector(0, 0, 250), Feet - FVector(0, 0, 1000), ECC_WorldStatic, Q)) Feet = Hit.ImpactPoint + FVector(0, 0, 95);
	const FRotator Face(0.f, (At - Feet).Rotation().Yaw, 0.f);
	bool bMoved = Me->TeleportTo(Feet, Face);
	if (!bMoved && bForce) Me->TeleportTo(Feet, Face, false, true);
	LookAt(At);
	return bMoved;
}

FString ADIBayTest::StoodOn(ADITruck* T, APawn* Me) const
{
	// Which of her part boxes is under their feet (a trace straight down), for the log.
	FHitResult H;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIBayStoodOn), false, Me);
	const FVector At = Me->GetActorLocation();
	if (!GetWorld()->LineTraceSingleByChannel(H, At, At - FVector(0.f, 0.f, 200.f), ECC_Pawn, Q)) return TEXT("nothing");
	if (H.GetActor() != T) return H.GetActor() ? H.GetActor()->GetName() : TEXT("ground");
	return H.GetComponent() ? H.GetComponent()->GetName() : TEXT("truck");
}

void ADIBayTest::LookAt(const FVector& At)
{
	Look = At;
	bLooking = true;
	APlayerController* P = PC();
	if (!P || !P->GetPawn()) return;
	FVector Eye;
	FRotator Rot;
	P->GetPlayerViewPoint(Eye, Rot);
	P->SetControlRotation((At - Eye).Rotation());
}

ADITruck* ADIBayTest::StandScout(ADITruck* T, FName Kind)
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!Trucks || !T) return nullptr;
	const FVector Nose = -T->DesignFrame().GetUnitAxis(EAxis::Y).GetSafeNormal2D();
	// Ahead of her first (her winch is at her nose), then round her, 9 to 16 m off.
	for (const float Turn : {0.f, 20.f, -20.f, 45.f, -45.f, 90.f, -90.f, 135.f, -135.f, 180.f})
		for (const float D : {900.f, 1100.f, 1300.f, 1600.f})
		{
			const FVector Dir = Nose.RotateAngleAxis(Turn, FVector::UpVector);
			FVector At = T->GetActorLocation() + Dir * D;
			FHitResult Hit;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIBayTestScout), false);
			Q.AddIgnoredActor(T);
			if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 500), At - FVector(0, 0, 1500), ECC_WorldStatic, Q)) At = Hit.ImpactPoint;
			const float Yaw = float(Dir.Rotation().Yaw);   // (facing away from her: her tail toward the Ranger's winch)
			if (!Trucks->ClearFor(Kind, At, Yaw)) continue;
			if (ADITruck* S = Trucks->Spawn(Kind, At, Yaw))
			{
				UE_LOG(LogDeadIron, Log, TEXT("bay: a %s stood %.0f m off, %.0f degrees from her nose"), *Kind.ToString(), D / 100.f, Turn);
				return S;
			}
		}
	return nullptr;
}

void ADIBayTest::Tick(float DeltaSeconds)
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
		Fail(TEXT("bay:time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), Timeout, int32(Step)));
		return;
	}
	// (The eyes lean as they look down into her: aimed again from where they are each frame.)
	if (bLooking) LookAt(Look);
	APlayerController* P = PC();
	APawn* Me = P ? P->GetPawn() : nullptr;
	ADICharacter* Walker = Cast<ADICharacter>(Me);
	ADITruck* T = Her.Get();
	ADITruck* S = Other.Get();
	UDIRecoverySubsystem* Rec = UDIRecoverySubsystem::Get(this);
	const ADIRecoveryState* RS = Rec ? Rec->State() : nullptr;
	UDIKitComponent* Kit = UDIKitComponent::Of(Me);
	if (Step != EStep::Arrive && Step != EStep::Order && (!T || !Walker))
	{
		Fail(TEXT("bay:order"), TEXT("her truck or the player went away"));
		return;
	}
	const FVector Nose = T ? -T->DesignFrame().GetUnitAxis(EAxis::Y).GetSafeNormal2D() : FVector::ZeroVector;
	UDITruckLamps* Lamps = T ? T->FindComponentByClass<UDITruckLamps>() : nullptr;
	UDIFixComponent* Fix = T ? T->FindComponentByClass<UDIFixComponent>() : nullptr;
	UDIFixHands* Hands = Me ? Me->FindComponentByClass<UDIFixHands>() : nullptr;
	if (T && bWingOff)
	{
		T->ShowPart(TEXT("wingL"), false);
		T->ShowPart(TEXT("innerWingL"), false);
		// (How long the box has been seen gone in a row, at the reach's own 0.1 s ticks.)
		const UDITruckReach* WingReach = T->FindComponentByClass<UDITruckReach>();
		const UBoxComponent* WingBox = WingReach ? WingReach->BoxOf(TEXT("wingL")) : nullptr;
		WingOffFor = WingBox && WingBox->GetCollisionEnabled() == ECollisionEnabled::NoCollision ? WingOffFor + DeltaSeconds : 0.0;
	}
	switch (Step)
	{
	case EStep::Arrive:
		if (!Walker || !Kit)
		{
			if (StepAge > 60.0) Fail(TEXT("bay:order"), TEXT("no character on foot"));
			return;
		}
		if (StepAge > 3.0) Go(EStep::Order);
		return;
	case EStep::Order:
	{
		FString Why;
		Her = T = UDIShedSubsystem::HostOrder(this, TEXT("ranger"), Me, &Why);
		if (!T) return Fail(TEXT("bay:order"), FString::Printf(TEXT("the noticeboard stood no Ranger: %s"), *Why));
		Other = S = StandScout(T);
		if (!S) return Fail(TEXT("bay:order"), TEXT("nowhere clear within 16 m of the Ranger to stand a Scout"));
		Pass(TEXT("bay:order"));
		Go(EStep::Settle);
		return;
	}
	case EStep::Settle:
		if (StepAge < 5.0 || !Lamps || Lamps->Beams() == 0 || !Fix)
		{
			if (StepAge > 30.0) Fail(TEXT("bay:lamps"), FString::Printf(TEXT("30 s on, she has %s"), !Lamps ? TEXT("no lamps") : (!Fix ? TEXT("no fix component") : TEXT("no headlamp beams (her lampL / lampR meshes?)"))));
			return;
		}
		Kit->HostSetTool(NAME_None);
		{
			FDITruckControls C = T->AppliedControls();
			C.bMaster = true;
			C.bLights = true;
			C.Brake = 0.f;
			T->HostSetControls(C);
		}
		Go(EStep::Lamps);
		return;
	case EStep::Lamps:
		if (StepAge < 1.0) return;
		if (!Lamps->HeadLit() || Lamps->HeadGlow() <= 0.f || !Lamps->TailLit() || Lamps->RedGlow() <= 0.f)
			return Fail(TEXT("bay:lamps"), FString::Printf(TEXT("master and lamps on: head %s (glass %.2f), tail %s (glass %.2f), %d beams, %d glasses"),
				Lamps->HeadLit() ? TEXT("lit") : TEXT("dark"), Lamps->HeadGlow(), Lamps->TailLit() ? TEXT("lit") : TEXT("dark"), Lamps->RedGlow(), Lamps->Beams(), Lamps->Glasses()));
		Pass(FString::Printf(TEXT("bay:lamps (%d beams, %d glasses)"), Lamps->Beams(), Lamps->Glasses()));
		{
			// Every truck here: her battery locker drawn where her works put it, on her, not floating off her
			// (0.8.0: a black box over the Carrier's deck, behind her cab).
			int32 Seen = 0;
			for (TActorIterator<ADITruck> It(GetWorld()); It; ++It)
			{
				const UDIFixComponent* F = It->FindComponentByClass<UDIFixComponent>();
				const UDIBatteryLocker* L = F ? F->BatteryLocker() : nullptr;
				const double Off = L ? L->OffFromWorks() : -1.0;
				if (Off < 0.0) continue;
				Seen++;
				if (Off > 12.0)
					return Fail(TEXT("bay:locker"), FString::Printf(TEXT("the %s's battery locker is drawn %.0f cm from her locker (floating off her)"), *It->Kind.ToString(), Off));
			}
			Pass(FString::Printf(TEXT("bay:locker (%d trucks' battery lockers on them)"), Seen));
		}
		{
			FDITruckControls C = T->AppliedControls();
			C.Brake = 1.f;
			T->HostSetControls(C);
		}
		Go(EStep::Brake);
		return;
	case EStep::Brake:
	{
		// Her foot brake held down the whole time, as a foot would (build 9 saw it let off before the
		// check). The lamps must light within 3 s of the pedal going down; 0.7.1 (build 14) saw them dark
		// with the pedal applied, so a failure now says whether the trucks were being stepped at all.
		UDITruckSubsystem* Subs = UDITruckSubsystem::Get(this);
		if (BrakeLitAt < -1.5)
		{
			BrakeTick0 = Subs ? Subs->Ticks() : 0;
			BrakeSnap0 = T->ShownSnap().Tick;
			BrakeLitAt = -1.0;
		}
		if (BrakeLitAt < 0.0)
		{
			FDITruckControls C = T->AppliedControls();
			if (C.Brake < 1.f)
			{
				C.Brake = 1.f;
				T->HostSetControls(C);
			}
			if (Lamps->BrakeLit() && Lamps->RedGlow() >= UDITruckLamps::BrakeLitBright - 0.01f)
			{
				BrakeLitAt = StepAge;
				C.Brake = 0.f;
				T->HostSetControls(C);
				return;
			}
			if (StepAge < 3.0) return;
			const DeadIronSim::TruckState* BS = T->SimState();
			const UWorld* W = GetWorld();
			Miss(TEXT("bay:brake-lamps"), FString::Printf(TEXT("foot brake down 3 s: brake lamps %s, red glass at %.2f (applied brake %.2f, shown %.2f, sim %.2f, master %d, driven by %s; trucks stepped %lld ticks since, her snapshot %d ticks on; world %s, time dilation %.2f)"),
				Lamps->BrakeLit() ? TEXT("lit") : TEXT("dark"), Lamps->RedGlow(), T->AppliedControls().Brake, T->ShownControls().Brake, BS ? float(BS->Brake) : -1.f,
				int32(T->ShownControls().bMaster), T->GetController() ? *T->GetController()->GetName() : TEXT("nobody"),
				Subs ? (long long)(Subs->Ticks() - BrakeTick0) : -1LL, T->ShownSnap().Tick - BrakeSnap0,
				W && W->IsPaused() ? TEXT("PAUSED") : TEXT("running"), W && W->GetWorldSettings() ? W->GetWorldSettings()->GetEffectiveTimeDilation() : -1.f));
			// (Not the end of the test: the climb and the rest still run, so one run says all it can.)
			C.Brake = 0.f;
			T->HostSetControls(C);
			BrakeLitAt = StepAge - 1.0;
			bBrakeMissed = true;
			return;
		}
		if (StepAge < BrakeLitAt + 1.0) return;
		if (!bBrakeMissed && (Lamps->BrakeLit() || FMath::Abs(Lamps->RedGlow() - UDITruckLamps::TailLitDim) > 0.01f))
			Miss(TEXT("bay:brake-lamps"), FString::Printf(TEXT("foot brake up: red glass still at %.2f"), Lamps->RedGlow()));
		else if (!bBrakeMissed)
		{
			UE_LOG(LogDeadIron, Display, TEXT("DI TEST bay: brake lamps lit %.2f s after the pedal went down"), BrakeLitAt);
			Pass(TEXT("bay:brake-lamps"));
		}
		BrakeLitAt = -2.0;
		{
			FDITruckControls C = T->AppliedControls();
			C.bLights = false;
			T->HostSetControls(C);
		}
		Go(EStep::Boxes);
		return;
	}
	case EStep::Boxes:
	{
		UDITruckReach* Reach = T->FindComponentByClass<UDITruckReach>();
		UBoxComponent* Wing = Reach ? Reach->BoxOf(TEXT("wingL")) : nullptr;
		if (StepAge < 0.1)
		{
			if (!Reach || !Reach->IsCut() || !Wing || Wing->GetCollisionEnabled() == ECollisionEnabled::NoCollision)
				return Fail(TEXT("bay:part-boxes"), !Reach ? TEXT("she has no part boxes (drawn as a box?)") : (!Reach->IsCut() ? TEXT("her body box isn't cut behind her engine") : TEXT("her left wing has no box")));
			// Her left bonnet side up, then her left wing and inner wing off (as the teardown hides them),
			// held off from here on (bWingOff: the teardown shows them again as it publishes).
			if (UDITeardownComponent* TD = T->FindComponentByClass<UDITeardownComponent>())
			{
				const FString Why = TD->HostSetOpen(TEXT("bonnetL"), true);
				if (!Why.IsEmpty())
				{
					UE_LOG(LogDeadIron, Warning, TEXT("bay: her left bonnet side: %s"), *Why);
				}
			}
			bWingOff = true;
			WingOffFor = 0.0;
			return;
		}
		// Her wing's box must go with the wing: gone for 0.3 s together, within 3 s.
		if (WingOffFor < 0.3)
		{
			if (StepAge < 3.0) return;
			return Fail(TEXT("bay:part-boxes"), FString::Printf(TEXT("her left wing is off but its box is still there (the wing %s)"),
				ADITruck::PartShown(T->PartMesh(TEXT("wingL"))) ? TEXT("is drawn again") : TEXT("is not drawn")));
		}
		Pass(TEXT("bay:part-boxes"));
		Go(EStep::Bay);
		return;
	}
	case EStep::Bay:
	{
		if (!Fix->View().bBonnetOpen)
		{
			if (StepAge > 4.0) Fail(TEXT("bay:stand-in"), TEXT("her left bonnet side wouldn't open"));
			return;
		}
		FVector Lever;
		if (!Fix->PointAt(EDIServicePoint::StopLever, Lever)) return Fail(TEXT("bay:stand-in"), TEXT("she has no stop lever in Data/Fix/works.json"));
		// From her left side, as close as a person gets (her left is her actor's -X): straight out from the lever
		// her front wheel is in the way (its tyre beside the lever, 0.9.0's 171 cm), so round it too, toward her
		// nose and her cab, as someone stands at her front corner and leans in (Sim/Vehicle/BodyReach's
		// NearestEye, reach_test: the same, on her boxes).
		const FVector Side = T->GetActorTransform().TransformVectorNoScale(FVector(-1.f, 0.f, 0.f)).GetSafeNormal2D();
		float Got = 1e9f;
		for (float D = 40.f; D <= 300.f && Got > 1e8f; D += 5.f)
			for (const float Turn : {0.f, 15.f, -15.f, 30.f, -30.f, 45.f, -45.f, 60.f, -60.f, 75.f, -75.f})
				if (StandAt(Me, Lever + Side.RotateAngleAxis(Turn, FVector::UpVector) * D, Lever, false))
				{
					Got = float(FVector::Dist2D(Me->GetActorLocation(), Lever));
					break;
				}
		if (Got > 1e8f)
		{
			StandAt(Me, Lever + Side * 250.f, Lever);
			return Fail(TEXT("bay:stand-in"), TEXT("nowhere to stand within 3 m of her stop lever"));
		}
		// Nearer than the old whole-truck box let anyone stand (its side out from the lever, and the walker's
		// radius): her front wheel stays beside the lever, so a fixed metre was never in reach (0.9.0).
		const float Radius = Walker ? Walker->GetCapsuleComponent()->GetScaledCapsuleRadius() : 42.f;
		float Old = StandInCm;
		if (const UDITruckReach* Reach = T->FindComponentByClass<UDITruckReach>())
			if (const UBoxComponent* B = Reach->BodyBox())
			{
				const FBox BodyB = B->Bounds.GetBox();
				const FVector Local = T->GetActorTransform().InverseTransformPosition(Lever);
				const FBox L = BodyB.InverseTransformBy(T->GetActorTransform());
				Old = float(FMath::Max(0.0, Local.X - L.Min.X)) + Radius;
			}
		const float Want = FMath::Max(StandInCm, Old - 10.f);
		if (Got > Want)
		{
			// What the walker meets straight out from the lever, a little nearer than where it stood (for the log).
			FString In;
			TArray<FOverlapResult> Hits;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIBayStandIn), false, Me);
			const FVector At = Lever + Side * FMath::Max(40.f, Got - 15.f);
			const float Half = Walker ? Walker->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
			GetWorld()->OverlapMultiByChannel(Hits, FVector(At.X, At.Y, Me->GetActorLocation().Z), FQuat::Identity, ECC_Pawn,
				FCollisionShape::MakeCapsule(Radius, Half), Q);
			for (const FOverlapResult& H : Hits)
				if (H.GetComponent() && H.GetComponent()->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block)
					In += (In.IsEmpty() ? TEXT("") : TEXT(", ")) + H.GetComponent()->GetName();
			return Fail(TEXT("bay:stand-in"), FString::Printf(TEXT("with her wing off the nearest stand is %.0f cm from her stop lever (want %.0f; the old whole box let you %.0f); nearer, the walker meets %s"),
				Got, Want, Old, In.IsEmpty() ? TEXT("nothing") : *In));
		}
		Pass(FString::Printf(TEXT("bay:stand-in (%.0f cm from her stop lever; the old whole box let you %.0f)"), Got, Old));
		Go(EStep::Lean);
		return;
	}
	case EStep::Lean:
	{
		// Looking well down into the bay, at her engine's block behind the lever.
		FVector Lever;
		Fix->PointAt(EDIServicePoint::StopLever, Lever);
		LookAt(Lever - FVector(0, 0, 40));
		if (StepAge < 1.5) return;
		if (Walker->LeanAmount() < 5.f) return Fail(TEXT("bay:lean"), FString::Printf(TEXT("looking down into her bay the eyes leaned %.1f cm"), Walker->LeanAmount()));
		Pass(FString::Printf(TEXT("bay:lean (%.0f cm)"), Walker->LeanAmount()));
		Fix->PointAt(EDIServicePoint::StopLever, Lever);
		LookAt(Lever);
		Go(EStep::Stop);
		return;
	}
	case EStep::Stop:
	case EStep::Primer:
	{
		const bool bStop = Step == EStep::Stop;
		const EDIServicePoint Want = bStop ? EDIServicePoint::StopLever : EDIServicePoint::Primer;
		const FString Name = bStop ? TEXT("bay:stop-lever") : TEXT("bay:primer");
		FVector At;
		Fix->PointAt(Want, At);
		LookAt(At);
		if (StepAge < 1.0) return;
		if (!Hands || Hands->Aimed() != Want)
		{
			if (StepAge < 2.0) return;
			return Fail(Name, FString::Printf(TEXT("looking straight at it from %.0f cm the hands aren't at it (at %d)"), float(FVector::Dist(Me->GetPawnViewLocation(), At)), Hands ? int32(Hands->Aimed()) : -1));
		}
		if (Kit->ClaimedBy() != FName(TEXT("fix"))) return Fail(Name, FString::Printf(TEXT("the look went to %s, not the fix hands"), *Kit->ClaimedBy().ToString()));
		if (!HintSays(bStop ? TEXT("stop lever") : TEXT("primer"))) return Fail(Name, TEXT("the prompt doesn't name it"));
		Pass(Name + TEXT(" (") + Hints() + TEXT(")"));
		Go(bStop ? EStep::Primer : EStep::PrimerMoves);
		return;
	}
	case EStep::PrimerMoves:
	case EStep::StopMoves:
	{
		// The Work key held on it, as a player would: the drawn lever turns about its pivot.
		const bool bPrimer = Step == EStep::PrimerMoves;
		const FString Name = bPrimer ? TEXT("bay:primer-moves") : TEXT("bay:stop-moves");
		const UDIHandLevers* L = T->FindComponentByClass<UDIHandLevers>();
		if (!L) return Fail(Name, TEXT("she has no hand levers drawn (Fix/DIHandLevers)"));
		FVector At, Knob;
		Fix->PointAt(bPrimer ? EDIServicePoint::Primer : EDIServicePoint::StopLever, At);
		LookAt(At);
		if (!L->EngineKnob(bPrimer, Knob)) return Fail(Name, TEXT("its lever isn't drawn"));
		const float Swing = bPrimer ? L->PrimerSwing() : L->StopSwing();
		if (StepAge < 0.6)
		{
			// (Settled and looked at first; where the knob lies at rest.)
			KnobFrom = Knob;
			MostMove = 0.f;
			SwingFrom = Swing;
			MostSwing = 0.f;
			StrokesFrom = Fix->View().Strokes;
			return;
		}
		if (FVector::Dist(Knob, At) > 30.f) return Fail(Name, FString::Printf(TEXT("its knob is drawn %.0f cm from where it is worked"), float(FVector::Dist(Knob, At))));
		Key(EDIKey::Work, true);
		MostMove = FMath::Max(MostMove, float(FVector::Dist(Knob, KnobFrom)));
		MostSwing = FMath::Max(MostSwing, FMath::Abs(Swing - SwingFrom));
		if (StepAge < 2.8) return;
		Key(EDIKey::Work, false);
		const int32 Strokes = int32(uint16(Fix->View().Strokes - uint16(StrokesFrom)));
		if (bPrimer && Strokes < 1) return Fail(Name, TEXT("held two seconds on the primer, the host counted no strokes"));
		if (MostMove < (bPrimer ? 5.f : 1.5f))
			return Fail(Name, FString::Printf(TEXT("worked two seconds its knob moved only %.1f cm (swing %.2f)"), MostMove, MostSwing));
		Pass(FString::Printf(TEXT("%s (knob moved %.1f cm, swung %.2f%s)"), *Name, MostMove, MostSwing, bPrimer ? *FString::Printf(TEXT(", %d strokes"), Strokes) : TEXT("")));
		Go(bPrimer ? EStep::StopMoves : EStep::WinchBox);
		return;
	}
	case EStep::WinchBox:
	{
		const UDIHandLevers* L = T->FindComponentByClass<UDIHandLevers>();
		// (Her recovery hands are the player's CONTROLLER's, not the walker's: Recovery/DIRecoverySubsystem.)
		const UDIRecoveryHands* RH = P->FindComponentByClass<UDIRecoveryHands>();
		FVector BoxAt, Out, Up, Knob;
		if (!RH) return Fail(TEXT("bay:winch-box"), TEXT("the player has no recovery hands to work her winch box with"));
		if (!Fix->WinchBoxAt(BoxAt, Out, Up)) return Fail(TEXT("bay:winch-box"), TEXT("she has no winch box at her front (Data/Fix/works.json winchBox)"));
		if (!L || !L->WinchKnob(Knob)) return Fail(TEXT("bay:winch-box"), TEXT("no winch box lever drawn at her front (Fix/DIHandLevers)"));
		if (StepAge < 0.1)
		{
			StandAt(Me, BoxAt + Out * 90.f, Knob);
			return;
		}
		LookAt(Knob);
		if (StepAge < 1.2)
		{
			KnobFrom = Knob;
			return;
		}
		const FDIWinchSnap* W = RS ? RS->WinchOf(T) : nullptr;
		if (StepAge < 1.3)
		{
			if (!HintSays(TEXT("winch lever"))) return Fail(TEXT("bay:winch-box"), TEXT("looking at her winch box's lever, nothing offers it (") + Hints() + TEXT(")"));
			Tap(EDIKey::Work);
			StepAge = 1.3;   // (once: a second tap in the window would let it go again)
			return;
		}
		if (StepAge < 2.0) return;
		if (StepAge < 2.1)
		{
			if (RH->WinchBoxHeld() != T)
				return Fail(TEXT("bay:winch-box"), FString::Printf(TEXT("%s at her winch box's lever didn't take it (%s)"), *FDIKeys::Text(EDIKey::Work),
					RH->WinchBoxNote().IsEmpty() ? TEXT("the recovery hands never saw the click") : *RH->WinchBoxNote()));
			Tap(EDIKey::AdjustUp);
			StepAge = 2.1;   // (once)
			return;
		}
		if (StepAge < 3.2) return;
		if (StepAge < 3.3)
		{
			const float Moved = float(FVector::Dist(Knob, KnobFrom));
			if (RH->WinchBoxDir() != 1 && !RH->WinchBoxHeld() && WinchRetry.IsEmpty() && RH->WinchBoxNote().StartsWith(TEXT("clicked again")))
			{
				// A second press the test didn't make let it go (a stray press on the PC, or one input seen
				// twice): said, and the take and the wheel tried once more from the start.
				WinchRetry = RH->WinchBoxNote();
				UE_LOG(LogDeadIron, Warning, TEXT("bay: winch box lever let go by a press the test didn't make (%s): trying the take again"), *WinchRetry);
				StepAge = 1.15;
				return;
			}
			if (RH->WinchBoxDir() != 1)
				return Fail(TEXT("bay:winch-box"), FString::Printf(TEXT("the wheel didn't push the lever back to wind in (it is at %d; %s; the lever: %s)"), RH->WinchBoxDir(),
					RH->WinchBoxHeld() == T ? TEXT("still held") : TEXT("no longer held"), *RH->WinchBoxNote()));
			if (L->WinchTilt() < 0.3f || Moved < 3.f) return Fail(TEXT("bay:winch-box"), FString::Printf(TEXT("held at wind in, the drawn lever tilted %.2f rad and its knob moved %.1f cm"), L->WinchTilt(), Moved));
			if (!W || W->Lever != 1) return Fail(TEXT("bay:winch-box"), FString::Printf(TEXT("the host has her winch lever at %d, not wind in"), W ? int32(W->Lever) : -9));
			MostMove = Moved;
			Tap(EDIKey::Work);
			// (Once: b26 and b27 came back through this window on the next frames, found the lever let go by
			// this very press and called it a stray one, so the take was tried again and failed.)
			StepAge = 3.3;
			return;
		}
		if (StepAge < 4.4) return;
		if (RH->WinchBoxHeld()) return Fail(TEXT("bay:winch-box"), FString::Printf(TEXT("%s again didn't let the winch lever go"), *FDIKeys::Text(EDIKey::Work)));
		if (FMath::Abs(L->WinchTilt()) > 0.05f) return Fail(TEXT("bay:winch-box"), FString::Printf(TEXT("let go, the lever stayed tilted %.2f rad"), L->WinchTilt()));
		if (W && W->Lever != 0) return Fail(TEXT("bay:winch-box"), TEXT("let go, the host still has her winch lever over"));
		Pass(FString::Printf(TEXT("bay:winch-box (knob moved %.1f cm back, and upright again let go%s)"), MostMove,
			WinchRetry.IsEmpty() ? TEXT("") : *(TEXT("; tried twice, the first let go: ") + WinchRetry)));
		Go(EStep::HookSeen);
		return;
	}
	case EStep::HookSeen:
	{
		FVector Rest;
		if (!Rec || !RS || !Rec->HookRest(T, Rest)) return Fail(TEXT("bay:hook-seen"), TEXT("she has no winch hook rest"));
		if (StepAge < 0.1)
		{
			StandAt(Me, Rest + Nose * 110.f, Rest);
			return;
		}
		LookAt(Rest);
		if (StepAge < 1.5) return;
		// A truck just ordered: her cable spooled, only its last few centimetres out to the hook on her bumper.
		{
			const FString Bad = LineFault(RS, T, Rest - FVector(0.f, 0.f, 7.f), 20.0, 150.0);
			if (!Bad.IsEmpty()) return Fail(TEXT("bay:hook-line"), TEXT("the Ranger's hook is home but ") + Bad);
			FVector ScoutRest;
			TArray<FVector> Line;
			if (Rec->HookRest(S, ScoutRest) && RS->WinchLineDrawn(S, Line))
			{
				const FString BadScout = LineFault(RS, S, ScoutRest - FVector(0.f, 0.f, 7.f), 20.0, 150.0);
				if (!BadScout.IsEmpty()) return Fail(TEXT("bay:hook-line"), TEXT("the Scout's hook is home but ") + BadScout);
			}
			Pass(TEXT("bay:hook-line"));
		}
		if (!HintSays(TEXT("hook"))) return Fail(TEXT("bay:hook-seen"), TEXT("in front of her bumper, looking at her winch's hook, nothing offers it"));
		Pass(TEXT("bay:hook-seen (") + Hints() + TEXT(")"));
		Tap(EDIKey::Work); // (left mouse, 0.5.0: not H)
		Go(EStep::TakeHook);
		return;
	}
	case EStep::TakeHook:
		if (Rec->HookHeldBy(Me) == T)
		{
			Pass(TEXT("bay:take-hook"));
			// Her tow point nearest the Ranger's winch.
			FVector Fair;
			Rec->Fairlead(T, Fair);
			double Best = 1e12;
			TowAt = -1;
			for (int32 p = 0; p < 16; p++)
			{
				FVector Pt;
				if (!Rec->TowPoint(S, p, Pt)) break;
				if (FVector::DistSquared(Pt, Fair) < Best) Best = FVector::DistSquared(Pt, Fair), TowAt = p;
			}
			if (TowAt < 0) return Fail(TEXT("bay:hook-on"), TEXT("the Scout has no tow points"));
			FVector Pt;
			Rec->TowPoint(S, TowAt, Pt);
			StandAt(Me, Pt + (Fair - Pt).GetSafeNormal2D() * 80.f, Pt);
			HookedAt = -1.0;
			Go(EStep::HookOn);
		}
		else if (StepAge > 3.0) Fail(TEXT("bay:take-hook"), FString::Printf(TEXT("%s at her hook didn't take it"), *FDIKeys::Text(EDIKey::Work)));
		return;
	case EStep::HookOn:
	{
		FVector Pt;
		Rec->TowPoint(S, TowAt, Pt);
		LookAt(Pt);
		if (StepAge < 1.0) return;
		const FDIWinchSnap* W = RS->WinchOf(T);
		if (W && W->OnTruck == S)
		{
			// (b28: checked the same frame the hook went on, the drawn line still ended 57 cm back at the
			// hand: the cable's end follows on its next tick. Half a second on, it must be at the hook.)
			if (HookedAt < 0.0) HookedAt = StepAge;
			if (StepAge - HookedAt < 0.5) return;
			{
				// Paid out to the Scout: the line ends at her hook and sags no further than its own length.
				FVector Fair, HookAt;
				Rec->Fairlead(T, Fair);
				if (!RS->HookDrawnAt(*W, HookAt)) HookAt = Pt;
				const FString Bad = LineFault(RS, T, HookAt, 30.0, FVector::Dist(Fair, HookAt) * 1.2 + 100.0);
				if (!Bad.IsEmpty()) return Fail(TEXT("bay:hook-on"), TEXT("hooked to the Scout but ") + Bad);
			}
			Pass(FString::Printf(TEXT("bay:hook-on (the Scout's tow point %d)"), TowAt));
			FVector Fair;
			Rec->Fairlead(T, Fair);
			const FVector Side = FVector::CrossProduct(Nose, FVector::UpVector);
			StandAt(Me, Fair + Side * 120.f + Nose * 30.f, Fair);
			StartGap = -1.f;
			Go(EStep::Tow);
			return;
		}
		if (StepAge < 1.1) Tap(EDIKey::Work);
		else if (StepAge > 4.0) Fail(TEXT("bay:hook-on"), FString::Printf(TEXT("%s at the Scout's tow point didn't put the hook on"), *FDIKeys::Text(EDIKey::Work)));
		return;
	}
	case EStep::Tow:
	{
		// Her engine started (the winch runs off it), her brakes on; the Scout free to roll.
		const DeadIronSim::TruckState* BS = T->SimState();
		const bool bRunning = BS && BS->Engine.Running;
		FDITruckControls C = T->AppliedControls();
		C.bMaster = true;
		C.bStarter = !bRunning && StepAge < 18.0 && FMath::Fmod(StepAge, 6.0) < 4.0;
		C.HandThrottle = bRunning ? 0.75f : 0.f;
		C.bHandbrake = true;
		C.Brake = 1.f;
		T->HostSetControls(C);
		FDITruckControls SC = S->AppliedControls();
		SC.bHandbrake = false;
		SC.Gear = 0;
		SC.Brake = 0.f;
		S->HostSetControls(SC);
		if (StepAge > 20.0 && !bRunning) return Fail(TEXT("bay:tow"), TEXT("her engine never started to drive the winch"));
		if (!bRunning) return;
		const float Gap = float(FVector::Dist(T->GetActorLocation(), S->GetActorLocation()));
		if (StartGap < 0.f)
		{
			StartGap = Gap;
			StepAge = 20.0;   // (the winding's own clock from here)
		}
		Key(EDIKey::WinchIn, true);
		if (StartGap - Gap >= 100.f)
		{
			Key(EDIKey::WinchIn, false);
			Pass(FString::Printf(TEXT("bay:tow (the Scout drawn %.1f m in %.0f s)"), (StartGap - Gap) / 100.f, StepAge - 20.0));
			FDITruckControls Off = T->AppliedControls();
			Off.HandThrottle = 0.f;
			T->HostSetControls(Off);
			Go(EStep::Climb);
		}
		else if (StepAge > 65.0)
		{
			const FDIWinchSnap* W = RS->WinchOf(T);
			Fail(TEXT("bay:tow"), FString::Printf(TEXT("%s held 45 s at her control box drew the Scout %.0f cm (lever %d, tension %.0f N, cable %.1f m)"),
				*FDIKeys::Text(EDIKey::WinchIn), StartGap - Gap, W ? int32(W->Lever) : 0, W ? W->Tension : 0.f, W ? W->Cable : 0.f));
		}
		return;
	}
	case EStep::Climb:
	{
		// 0.5.0, the person: "a clip box ... stopping me from climbing up the side of a vehicle to access the
		// engine from a different place". Beside her right wing (her left one is off), Jump climbs onto it.
		UDITruckReach* Reach = T->FindComponentByClass<UDITruckReach>();
		UBoxComponent* Wing = Reach ? Reach->BoxOf(TEXT("wingR")) : nullptr;
		if (!Wing) return Fail(TEXT("bay:climb"), TEXT("she has no right wing box to climb"));
		const FVector Mid = Wing->Bounds.Origin;
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Nose).GetSafeNormal2D();
		const FVector Out = (FVector::DotProduct(Mid - T->GetActorLocation(), Right) >= 0.f ? Right : -Right);
		if (StepAge < 0.1)
		{
			// (Its half-width across her, out along Out, then 45 cm: build 29's rebuilt wing box is long, and its whole
			// diagonal stood them 175 cm off, past where Jump finds a hold.)
			const FVector E = Wing->GetScaledBoxExtent();
			const FQuat Q = Wing->GetComponentQuat();
			const float Across = float(FMath::Abs(FVector::DotProduct(Q.GetAxisX(), Out)) * E.X + FMath::Abs(FVector::DotProduct(Q.GetAxisY(), Out)) * E.Y + FMath::Abs(FVector::DotProduct(Q.GetAxisZ(), Out)) * E.Z);
			StandAt(Me, Mid + Out * (Across + 45.f), Mid, false);
			return;
		}
		if (StepAge < 1.0) return;
		if (ClimbFrom.IsZero())
		{
			LookAt(Me->GetActorLocation() - Out * 300.f);
			ClimbFrom = Me->GetActorLocation();
			FVector To;
			if (!Walker->FindClimb(To)) return Fail(TEXT("bay:climb"), FString::Printf(TEXT("facing her right wing from %.0f cm off, nothing to climb onto"), float(FVector::Dist2D(ClimbFrom, Mid))));
			Tap(EDIKey::Jump);
			return;
		}
		if (StepAge < 2.5) return;
		const float Rise = float(Me->GetActorLocation().Z - ClimbFrom.Z);
		if (Rise < 35.f) return Fail(TEXT("bay:climb"), FString::Printf(TEXT("%s at her wing: they rose %.0f cm"), *FDIKeys::Text(EDIKey::Jump), Rise));
		FVector Stop;
		const bool bStop = Fix && Fix->PointAt(EDIServicePoint::StopLever, Stop);
		FVector Eye;
		FRotator Rot;
		PC()->GetPlayerViewPoint(Eye, Rot);
		Pass(FString::Printf(TEXT("bay:climb (up %.0f cm onto her %s, the eye %.0f cm from her stop lever)"), Rise, *StoodOn(T, Me), bStop ? float(FVector::Dist(Eye, Stop)) : -1.f));
		ClimbFrom = FVector::ZeroVector;
		Go(EStep::ClimbBonnet);
		return;
	}
	case EStep::ClimbBonnet:
	{
		// 0.5.2, the person: "I cant jump onto the bonnet to access a vehicle". In front of her bumper looking
		// back along her, one press of Jump scrambles up onto her bonnet's top (Sim/Vehicle/BodyReach
		// FindClimbPath: her bumper a foothold).
		UDITruckReach* Reach = T->FindComponentByClass<UDITruckReach>();
		UBoxComponent* Top = Reach ? Reach->BoxOf(TEXT("bonnetTop")) : nullptr;
		if (!Top && Reach) Top = Reach->BoxOf(TEXT("lid"));
		UBoxComponent* Bumper = Reach ? Reach->BoxOf(TEXT("bumper")) : nullptr;
		if (!Top) return Fail(TEXT("bay:climb-bonnet"), TEXT("she has no bonnet top box"));
		// (How far her front is ahead of her middle: the bumper's box, or her bonnet's, along her nose.)
		UBoxComponent* Nosemost = Bumper ? Bumper : Top;
		const FVector E = Nosemost->GetScaledBoxExtent();
		const FQuat R = Nosemost->GetComponentQuat();
		const float Depth = float(FMath::Abs(FVector::DotProduct(R.GetAxisX(), Nose)) * E.X + FMath::Abs(FVector::DotProduct(R.GetAxisY(), Nose)) * E.Y + FMath::Abs(FVector::DotProduct(R.GetAxisZ(), Nose)) * E.Z);
		const float Ahead = float(FVector::DotProduct(Nosemost->GetComponentLocation() - T->GetActorLocation(), Nose)) + Depth;
		if (StepAge < 0.1)
		{
			StandAt(Me, T->GetActorLocation() + Nose * (Ahead + 70.f), T->GetActorLocation(), false);
			return;
		}
		if (StepAge < 1.0) return;
		if (ClimbFrom.IsZero())
		{
			LookAt(Me->GetActorLocation() - Nose * 300.f);
			ClimbFrom = Me->GetActorLocation();
			FVector To;
			if (!Walker->FindClimb(To)) return Fail(TEXT("bay:climb-bonnet"), TEXT("in front of her bumper looking back along her, nothing to climb onto"));
			Tap(EDIKey::Jump);
			return;
		}
		if (StepAge < 2.5) return;
		const float FeetZ = float(Me->GetActorLocation().Z - Walker->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		const float TopZ = float(Top->Bounds.Origin.Z + Top->Bounds.BoxExtent.Z);
		const FString On = StoodOn(T, Me);
		if (FMath::Abs(FeetZ - TopZ) > 12.f)
			return Fail(TEXT("bay:climb-bonnet"), FString::Printf(TEXT("one press of %s in front of her: their feet are %.0f cm from her bonnet's top (on her %s, up %.0f cm)"),
				*FDIKeys::Text(EDIKey::Jump), FeetZ - TopZ, *On, float(Me->GetActorLocation().Z - ClimbFrom.Z)));
		Pass(FString::Printf(TEXT("bay:climb-bonnet (one press, up %.0f cm onto her %s)"), float(Me->GetActorLocation().Z - ClimbFrom.Z), *On));
		Go(EStep::Platform);
		return;
	}
	case EStep::Platform:
	{
		// The person, 2026-12-07: climbing on top of a big truck to reach its engine "is a bit challenging, and
		// daft". The shed's mechanic's platform (Docs/Gear.md, Data/Upgrades work_platform) is carried to her
		// right wing and put down with its steps out; walked up, the stop lever is in the fix hands' reach.
		UDIGearSubsystem* G = UDIGearSubsystem::Get(this);
		UDITruckReach* Reach = T->FindComponentByClass<UDITruckReach>();
		UBoxComponent* Wing = Reach ? Reach->BoxOf(TEXT("wingR")) : nullptr;
		if (!G || !Wing) return Fail(TEXT("bay:platform"), !G ? TEXT("no gear subsystem") : TEXT("she has no right wing box"));
		AActor* Plat = Platform.Get();
		if (!Plat)
		{
			if (StepAge < 0.1)
				if (UDIUpgradeSubsystem* U = UDIUpgradeSubsystem::Get(this))
				{
					FString Say;
					U->HostGrant(TEXT("work_platform"), Say);
				}
			for (AActor* A : G->All())
				if (const DeadIronGear::Kind* K = G->KindOf(A))
					if (K->Prop == "work_platform") Platform = Plat = A;
			if (!Plat && StepAge > 5.0) return Fail(TEXT("bay:platform"), TEXT("the Mechanic's platform upgrade granted, but no work_platform in the shed (has the shed builder been run?)"));
			if (!Plat) return;
			PlatformAt = 0;
			PlatformT = StepAge;
		}
		const FVector Mid = Wing->Bounds.Origin;
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Nose).GetSafeNormal2D();
		const FVector Out = (FVector::DotProduct(Mid - T->GetActorLocation(), Right) >= 0.f ? Right : -Right);
		const FVector WE = Wing->GetScaledBoxExtent();
		const FQuat WR = Wing->GetComponentQuat();
		const float Side = float(FMath::Abs(FVector::DotProduct(WR.GetAxisX(), Out)) * WE.X + FMath::Abs(FVector::DotProduct(WR.GetAxisY(), Out)) * WE.Y + FMath::Abs(FVector::DotProduct(WR.GetAxisZ(), Out)) * WE.Z);
		const double Since = StepAge - PlatformT;
		switch (PlatformAt)
		{
		case 0:   // find its steps' side, stand there in the shed, and pick it up
		{
			if (Since < 0.1)
			{
				// (Its steps are the lowest of its four sides 30 cm in from its middle: the first tread 25 cm
				// up, its deck 75. Read off the level, whatever yaw the shed builder's importer frame added.)
				float Lowest = 1e9f;
				FVector Front = FVector::ForwardVector;
				FCollisionQueryParams Q(SCENE_QUERY_STAT(DIBayPlatformSteps), false, Me);
				for (int32 k = 0; k < 4; ++k)
				{
					const FVector Dir = Plat->GetActorRotation().RotateVector(FRotator(0.f, 90.f * k, 0.f).Vector());
					const FVector At = Plat->GetActorLocation() + Dir * 30.f;
					FHitResult Hit;
					if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0.f, 0.f, 250.f), At - FVector(0.f, 0.f, 50.f), ECC_Pawn, Q) && Hit.GetActor() == Plat && Hit.ImpactPoint.Z < Lowest)
					{
						Lowest = float(Hit.ImpactPoint.Z);
						Front = Dir;
					}
				}
				if (Lowest > 1e8f) return Fail(TEXT("bay:platform"), TEXT("tracing down onto the platform in the shed met none of it (no collision?)"));
				PlatformSteps = float(Front.Rotation().Yaw - Plat->GetActorRotation().Yaw);
				StandAt(Me, Plat->GetActorLocation() + Front * 110.f, Plat->GetActorLocation(), true);
				return;
			}
			if (Since < 1.0) return;
			FString Why;
			if (!G->HostTake(Me, Plat, Why)) return Fail(TEXT("bay:platform"), FString::Printf(TEXT("couldn't pick up the platform: %s"), *Why));
			PlatformAt = 1;
			PlatformT = StepAge;
			return;
		}
		case 1:   // carried to her right wing, put down with its steps out
		{
			// (The ground by her wing, under its middle; the platform's back 4 cm off the wing's side.)
			FVector Down = Mid + Out * (Side + 54.f);
			FHitResult Hit;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIBayPlatform), false, Me);
			Q.AddIgnoredActor(Plat);
			Q.AddIgnoredActor(T);
			if (GetWorld()->LineTraceSingleByChannel(Hit, FVector(Down.X, Down.Y, Mid.Z + 200.f), FVector(Down.X, Down.Y, Mid.Z - 600.f), ECC_WorldStatic, Q)) Down.Z = Hit.ImpactPoint.Z;
			else return Fail(TEXT("bay:platform"), TEXT("no ground beside her right wing"));
			if (Since < 0.1)
			{
				StandAt(Me, Down + Out * 150.f, Down, true);
				return;
			}
			if (Since < 1.5) return;
			FString Why;
			// (Turned so its steps face out from her: its actor yaw is where its steps point, less PlatformSteps.)
			const float Yaw = float(Out.Rotation().Yaw) - PlatformSteps;
			if (!G->HostPutDown(Me, Down, Yaw, Why)) return Fail(TEXT("bay:platform"), FString::Printf(TEXT("couldn't put it down beside her right wing: %s"), *Why));
			ClimbFrom = Me->GetActorLocation();
			PlatformAt = 2;
			PlatformT = StepAge;
			return;
		}
		case 2:   // walk up its steps toward her
		{
			if (Since < 1.0) return;
			LookAt(Me->GetActorLocation() - Out * 300.f + FVector(0.f, 0.f, -150.f));
			Key(EDIKey::WalkForward, Since < 4.0);
			if (Since < 5.0) return;
			const float Rise = float(Me->GetActorLocation().Z - ClimbFrom.Z);
			if (Rise < 60.f)
				return Fail(TEXT("bay:platform"), FString::Printf(TEXT("walked at its steps for 3 s: they rose %.0f cm (standing on %s, %.0f cm from her wing's middle)"), Rise, *StoodOn(T, Me), float(FVector::Dist2D(Me->GetActorLocation(), Mid))));
			FVector Stop;
			if (!Fix || !Fix->PointAt(EDIServicePoint::StopLever, Stop)) return Fail(TEXT("bay:platform"), TEXT("she has no stop lever"));
			FVector Eye;
			FRotator Rot;
			PC()->GetPlayerViewPoint(Eye, Rot);
			const float D = float(FVector::Dist(Eye, Stop));
			if (D > UDIFixHands::Reach) return Fail(TEXT("bay:platform"), FString::Printf(TEXT("up %.0f cm on it, the eye is %.0f cm from her stop lever (the hands reach %.0f)"), Rise, D, UDIFixHands::Reach));
			Pass(FString::Printf(TEXT("bay:platform (up %.0f cm on its deck, the eye %.0f cm from her stop lever)"), Rise, D));
			ClimbFrom = FVector::ZeroVector;
			Go(EStep::Trailer);
			return;
		}
		default:
			return;
		}
	}
	case EStep::Trailer:
	{
		// 0.5.0, the person: "i wanted to push the trailer - this part fell off". A box trailer, taken by
		// her drawbar with a click of the Work key, walked about, let go with the next; her jockey wheel stays on.
		ADITruck* B = Box.Get();
		if (!B)
		{
			Kit->HostSetTool(NAME_None);
			Box = B = StandScout(T, TEXT("boxtrailer"));
			if (!B) return Fail(TEXT("bay:trailer"), TEXT("nowhere clear within 16 m of the Ranger to stand a box trailer"));
			return;
		}
		UDITrailerComponent* C = UDITrailerComponent::Of(B);
		if (!C || StepAge < 4.0) return;   // (her trailer component, and settled on her jockey wheel)
		const FVector Head = C->CouplingAt();
		const FVector Back = (Head - B->GetActorLocation()).GetSafeNormal2D();
		if (StepAge < 4.1)
		{
			StandAt(Me, Head + Back * 110.f, Head, false);
			UDITeardownComponent* Td = B->FindComponentByClass<UDITeardownComponent>();
			GoneBefore = Td ? Td->GoneCount() : 0;
			return;
		}
		LookAt(Head);
		if (StepAge < 5.0) return;
		Tap(EDIKey::Work);   // (one click takes her; the next lets her go)
		BoxFrom = B->GetActorLocation();
		Go(EStep::TrailerWalk);
		return;
	}
	case EStep::TrailerWalk:
	{
		ADITruck* B = Box.Get();
		UDITrailerComponent* C = B ? UDITrailerComponent::Of(B) : nullptr;
		UDITrailerHands* TH = Me->FindComponentByClass<UDITrailerHands>();
		if (!C || !TH) return Fail(TEXT("bay:trailer"), TEXT("the trailer or the player's trailer hands went away"));
		LookAt(C->CouplingAt());
		if (StepAge < 0.6) return;
		if (StepAge < 0.7 && (TH->Walking() != C || C->HeldBy() != Me || !B->Hitch.Hand))
			return Fail(TEXT("bay:trailer"), FString::Printf(TEXT("%s at her drawbar didn't take her (%s)"), *FDIKeys::Text(EDIKey::Work), *Hints()));
		// Walked backward, pulling her: 4 s.
		const FVector Away = (Me->GetActorLocation() - C->CouplingAt()).GetSafeNormal2D();
		Me->AddMovementInput(Away, 1.f);
		if (StepAge < 4.7) return;
		const float Moved = float(FVector::Dist2D(B->GetActorLocation(), BoxFrom));
		const DeadIronSim::TruckState* BS = B->SimState();
		if (BS && BS->Handbrake) return Fail(TEXT("bay:trailer"), TEXT("held by the drawbar, her handbrake stayed on"));
		if (Moved < 80.f) return Fail(TEXT("bay:trailer"), FString::Printf(TEXT("walked back 4 s with her drawbar, she came %.0f cm"), Moved));
		Pass(FString::Printf(TEXT("bay:trailer (walked %.1f m by her drawbar)"), Moved / 100.f));
		Tap(EDIKey::Work);
		Go(EStep::TrailerLet);
		return;
	}
	case EStep::TrailerLet:
	{
		ADITruck* B = Box.Get();
		UDITrailerComponent* C = B ? UDITrailerComponent::Of(B) : nullptr;
		if (!C) return Fail(TEXT("bay:trailer-let"), TEXT("the trailer went away"));
		if (StepAge < 1.5) return;
		const DeadIronSim::TruckState* BS = B->SimState();
		if (C->HeldBy() || B->Hitch.Hand) return Fail(TEXT("bay:trailer-let"), TEXT("clicked again, she is still held"));
		if (BS && !BS->Handbrake) return Fail(TEXT("bay:trailer-let"), TEXT("let go, her handbrake didn't go back on"));
		UDITeardownComponent* Td = B->FindComponentByClass<UDITeardownComponent>();
		if (Td && Td->IsGone(TEXT("jockey"))) return Fail(TEXT("bay:trailer-let"), TEXT("her jockey wheel came off"));
		if (Td && Td->GoneCount() != GoneBefore) return Fail(TEXT("bay:trailer-let"), FString::Printf(TEXT("walking her took %d parts off her"), Td->GoneCount() - GoneBefore));
		Pass(TEXT("bay:trailer-let (her handbrake on, her jockey wheel on)"));
		Go(EStep::Done);
		Quit();
		return;
	}
	default:
		return;
	}
}
