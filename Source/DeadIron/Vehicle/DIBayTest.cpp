#include "Vehicle/DIBayTest.h"

#include "DeadIron.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIFixComponent.h"
#include "Fix/DIFixHands.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kit/DIKitComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Recovery/DIRecoveryState.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "Shed/DIShedSubsystem.h"
#include "Trailer/DITrailerComponent.h"
#include "Trailer/DITrailerHands.h"
#include "Sim/Recovery/Recovery.h"
#include "UI/DIPrompts.h"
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
			FDITruckControls C = T->AppliedControls();
			C.Brake = 1.f;
			T->HostSetControls(C);
		}
		Go(EStep::Brake);
		return;
	case EStep::Brake:
		// (Her foot brake held down the whole time, as a foot would: build 9 saw it let off before the check.)
		if (StepAge < 1.1)
		{
			FDITruckControls C = T->AppliedControls();
			if (C.Brake < 1.f)
			{
				C.Brake = 1.f;
				T->HostSetControls(C);
			}
		}
		if (StepAge < 1.0) return;
		if (StepAge < 1.1)
		{
			if (!Lamps->BrakeLit() || Lamps->RedGlow() < UDITruckLamps::BrakeLitBright - 0.01f)
			{
				const DeadIronSim::TruckState* BS = T->SimState();
				return Fail(TEXT("bay:brake-lamps"), FString::Printf(TEXT("foot brake down: brake lamps %s, red glass at %.2f (applied brake %.2f, shown %.2f, sim %.2f, master %d, driven by %s)"),
					Lamps->BrakeLit() ? TEXT("lit") : TEXT("dark"), Lamps->RedGlow(), T->AppliedControls().Brake, T->ShownControls().Brake, BS ? float(BS->Brake) : -1.f,
					int32(T->ShownControls().bMaster), T->GetController() ? *T->GetController()->GetName() : TEXT("nobody")));
			}
			FDITruckControls C = T->AppliedControls();
			C.Brake = 0.f;
			T->HostSetControls(C);
			return;
		}
		if (StepAge < 2.0) return;
		if (Lamps->BrakeLit() || FMath::Abs(Lamps->RedGlow() - UDITruckLamps::TailLitDim) > 0.01f)
			return Fail(TEXT("bay:brake-lamps"), FString::Printf(TEXT("foot brake up: red glass still at %.2f"), Lamps->RedGlow()));
		Pass(TEXT("bay:brake-lamps"));
		{
			FDITruckControls C = T->AppliedControls();
			C.bLights = false;
			T->HostSetControls(C);
		}
		Go(EStep::Boxes);
		return;
	case EStep::Boxes:
	{
		UDITruckReach* Reach = T->FindComponentByClass<UDITruckReach>();
		UBoxComponent* Wing = Reach ? Reach->BoxOf(TEXT("wingL")) : nullptr;
		if (StepAge < 0.1)
		{
			if (!Reach || !Reach->IsCut() || !Wing || Wing->GetCollisionEnabled() == ECollisionEnabled::NoCollision)
				return Fail(TEXT("bay:part-boxes"), !Reach ? TEXT("she has no part boxes (drawn as a box?)") : (!Reach->IsCut() ? TEXT("her body box isn't cut behind her engine") : TEXT("her left wing has no box")));
			// Her left wing and inner wing off (as the teardown hides them), her left bonnet side up.
			T->ShowPart(TEXT("wingL"), false);
			T->ShowPart(TEXT("innerWingL"), false);
			if (UDITeardownComponent* TD = T->FindComponentByClass<UDITeardownComponent>())
			{
				const FString Why = TD->HostSetOpen(TEXT("bonnetL"), true);
				if (!Why.IsEmpty())
				{
					UE_LOG(LogDeadIron, Warning, TEXT("bay: her left bonnet side: %s"), *Why);
				}
			}
			return;
		}
		if (StepAge < 1.0) return;
		if (Wing->GetCollisionEnabled() != ECollisionEnabled::NoCollision) return Fail(TEXT("bay:part-boxes"), TEXT("her left wing is off but its box is still there"));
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
		// From her left side, as close as a person gets (her left is her actor's -X).
		const FVector Side = T->GetActorTransform().TransformVectorNoScale(FVector(-1.f, 0.f, 0.f)).GetSafeNormal2D();
		float Got = 1e9f;
		for (float D = 40.f; D <= 300.f; D += 5.f)
			if (StandAt(Me, Lever + Side * D, Lever, false))
			{
				Got = float(FVector::Dist2D(Me->GetActorLocation(), Lever));
				break;
			}
		if (Got > 1e8f)
		{
			StandAt(Me, Lever + Side * 250.f, Lever);
			return Fail(TEXT("bay:stand-in"), TEXT("nowhere to stand within 3 m of her stop lever"));
		}
		if (Got > StandInCm) return Fail(TEXT("bay:stand-in"), FString::Printf(TEXT("with her wing off the nearest stand is %.0f cm from her stop lever (want %.0f)"), Got, StandInCm));
		Pass(FString::Printf(TEXT("bay:stand-in (%.0f cm from her stop lever)"), Got));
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
		Go(bStop ? EStep::Primer : EStep::HookSeen);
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
			StandAt(Me, Mid + Out * (Wing->Bounds.BoxExtent.Size2D() + 45.f), Mid, false);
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
		Pass(FString::Printf(TEXT("bay:climb (up %.0f cm, the eye %.0f cm from her stop lever)"), Rise, bStop ? float(FVector::Dist(Eye, Stop)) : -1.f));
		Go(EStep::Trailer);
		return;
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
