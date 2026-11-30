#include "Hoist/DIHoistTest.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "Hoist/DIHoistRemote.h"
#include "Hoist/DIOverheadHoist.h"
#include "InputKeyEventArgs.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kit/DIKitComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UI/DIPrompts.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"

using DeadIronHoist::ERig;

ADIHoistTest::ADIHoistTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIHoistTest::StartIfAsked(UWorld* World)
{
	if (!World || !FParse::Param(FCommandLine::Get(), TEXT("DIHoistTest"))) return;
	for (TActorIterator<ADIHoistTest> It(World); It; ++It) return;
	if (World->SpawnActor<ADIHoistTest>()) { UE_LOG(LogDeadIron, Log, TEXT("DI TEST start: overhead hoist on %s"), *World->GetMapName()); }
}

void ADIHoistTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *S); }

void ADIHoistTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s (on screen: %s)"), *S, *Why, *Hints());
	Quit();
}

void ADIHoistTest::Quit()
{
	if (bDone) return;
	bDone = true;
	LetGoAll();
	if (bAll) Pass(TEXT("hoist"));
	else { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED hoist: see the lines above")); }
	UKismetSystemLibrary::QuitGame(this, PC(), EQuitPreference::Quit, false);
}

APlayerController* ADIHoistTest::PC() const { return GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr; }

void ADIHoistTest::Go(EStep Next)
{
	Step = Next;
	StepAge = 0.0;
	bTapped = false;
}

void ADIHoistTest::Key(EDIKey K, bool bDown)
{
	if (bDown == Held.Contains(K)) return;
	APlayerController* P = PC();
	const FKey Bound = FDIKeys::Get(K, 0);
	if (!P || !Bound.IsValid()) return;
	P->InputKey(FInputKeyEventArgs::CreateSimulated(Bound, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	if (bDown) Held.Add(K);
	else Held.Remove(K);
}

void ADIHoistTest::Tap(EDIKey K)
{
	Key(K, true);
	Taps.Add(TPair<EDIKey, int32>(K, 4));
}

void ADIHoistTest::LetGoAll()
{
	const TArray<EDIKey> Keys = Held.Array();
	for (EDIKey K : Keys) Key(K, false);
	Taps.Reset();
}

FString ADIHoistTest::Hints() const { return FString::Join(FDIPrompts::LastDrawn(), TEXT(" | ")); }

bool ADIHoistTest::HintSays(const FString& Part) const
{
	for (const FString& L : FDIPrompts::LastDrawn())
		if (L.Contains(Part)) return true;
	return false;
}

bool ADIHoistTest::StandAndLook(APawn* Me, const FVector& Look, const FVector& From)
{
	FVector At = From;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIHoistTestStand), false);
	Q.AddIgnoredActor(Me);
	if (Her.IsValid()) Q.AddIgnoredActor(Her.Get());
	if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 300), At - FVector(0, 0, 1000), ECC_WorldStatic, Q)) At = Hit.ImpactPoint + FVector(0, 0, 95);
	const bool bMoved = Me->TeleportTo(At, FRotator(0.f, (Look - At).Rotation().Yaw, 0.f)) || Me->TeleportTo(At, FRotator::ZeroRotator, false, true);
	if (AController* C = Me->GetController()) C->SetControlRotation((Look - Me->GetPawnViewLocation()).Rotation());
	return bMoved;
}

FVector ADIHoistTest::Bumper() const
{
	const ADITruck* T = Her.Get();
	if (!T || !T->Sim()) return FVector::ZeroVector;
	const auto& B = T->Sim()->Spec().Body;
	return T->DesignFrame().TransformPosition(DITruckFrame::ToUnreal(DeadIronSim::V3(0, B.RubY, FMath::Max(B.RubEnds0, B.RubEnds1))));
}

int32 ADIHoistTest::BackWheelsDown() const
{
	const ADITruck* T = Her.Get();
	if (!T) return 0;
	// Her nose is her design frame's -Y; a back wheel is behind her middle.
	const FTransform F = T->DesignFrame();
	const FVector Nose = -F.GetUnitAxis(EAxis::Y);
	int32 N = 0;
	for (const FDIDrawnWheel& W : T->Wheels())
		if (FVector::DotProduct(W.Foot - F.GetLocation(), Nose) < 0.0 && W.bContact) N++;
	return N;
}

bool ADIHoistTest::Toward(float Now, float Want, float Near, EDIKey Less, EDIKey More)
{
	if (FMath::Abs(Want - Now) <= Near)
	{
		Key(Less, false);
		Key(More, false);
		return true;
	}
	Key(Want < Now ? More : Less, false);
	Key(Want < Now ? Less : More, true);
	return false;
}

void ADIHoistTest::StandByHook(APawn* Me)
{
	ADIOverheadHoist* H = Hoist.Get();
	if (!H || !Me) return;
	// A couple of metres off her tail, under the runway's line, the beam running to the right as you look.
	const FVector Rail = H->RailDir().GetSafeNormal2D();
	const FVector Ahead(-Rail.Y, Rail.X, 0.0);   // the rail turned 90 degrees left: right is along the rail
	const FVector B = Bumper();
	const FVector Look = B + FVector(0, 0, 80);
	FVector From = B - Ahead * 260.f;
	// (The side of the runway away from her.)
	if (Her.IsValid() && FVector::DotProduct(Her->GetActorLocation() - B, -Ahead) > 0.0) From = B + Ahead * 260.f;
	StandAndLook(Me, Look, From);
	// The eyes along the line square to the rail, so the remote's right is the beam's east.
	if (AController* C = Me->GetController())
	{
		const FVector Fwd = (Look - Me->GetPawnViewLocation()).GetSafeNormal2D();
		const FVector Square = FVector::DotProduct(FVector::CrossProduct(FVector::UpVector, Fwd), Rail) >= 0.0 ? Fwd : -Fwd;
		C->SetControlRotation(FRotator(-20.f, Square.Rotation().Yaw, 0.f));
	}
}

void ADIHoistTest::Tick(float DeltaSeconds)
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
		Fail(TEXT("hoist:time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), Timeout, int32(Step)));
		return;
	}
	APlayerController* P = PC();
	APawn* Me = P ? P->GetPawn() : nullptr;
	ADIOverheadHoist* H = Hoist.Get();
	ADIHoistRemote* R = Remote.Get();
	ADITruck* T = Her.Get();
	UDIKitComponent* Kit = Me ? UDIKitComponent::Of(Me) : nullptr;
	if (Step > EStep::Found && (!Me || !H || !R || !T || !Kit))
	{
		Fail(TEXT("hoist:lost"), TEXT("the player, the hoist, its remote or the truck went away"));
		return;
	}
	switch (Step)
	{
	case EStep::Arrive:
		if (!Me || Cast<ADITruck>(Me))
		{
			if (StepAge > 60.0) Fail(TEXT("hoist:found"), TEXT("no character on foot"));
			return;
		}
		if (StepAge > 4.0) Go(EStep::Found);
		return;
	case EStep::Found:
	{
		for (TActorIterator<ADIOverheadHoist> It(GetWorld()); It; ++It) Hoist = *It;
		if (!Hoist.IsValid())
		{
			Fail(TEXT("hoist:found"), TEXT("no overhead hoist in the level (the shed's DIHoistWest / DIHoistEast spots)"));
			return;
		}
		Remote = Hoist->Remote();
		if (!Remote.IsValid() || !Remote->InCradle())
		{
			Fail(TEXT("hoist:found"), Remote.IsValid() ? TEXT("its remote isn't in its cradle") : TEXT("it has no remote (a DIHoistCradle in the shed?)"));
			return;
		}
		// The truck nearest the runway's middle (the Ranger in the bay).
		const FVector Mid = Hoist->GetActorLocation() + Hoist->RailDir() * Hoist->RailLength() * 0.5f;
		double Best = FMath::Square(2500.0);
		for (TActorIterator<ADITruck> It(GetWorld()); It; ++It)
			if (!It->IsTrailer() && It->SimState() && FVector::DistSquared(It->GetActorLocation(), Mid) < Best)
			{
				Best = FVector::DistSquared(It->GetActorLocation(), Mid);
				Her = *It;
			}
		if (!Her.IsValid())
		{
			Fail(TEXT("hoist:found"), TEXT("no truck within 25 m of the hoist"));
			return;
		}
		Pass(TEXT("hoist:found"));
		Go(EStep::Under);
		return;
	}
	case EStep::Under:
	{
		// Her back bumper under the runway's line, as a player would back her there: she's moved square
		// to the rail, on the floor as she stands. (In the bay the beam is over her engine: her front bumper
		// would need her backed into the shed's back wall, her back one has her nose out of the door.)
		const FVector B = Bumper();
		const FVector Rail = H->RailDir().GetSafeNormal2D();
		const FVector Off = B - H->GetActorLocation();
		const FVector Across = (Off - Rail * FVector::DotProduct(Off, Rail)) * FVector(1, 1, 0);
		const float Along = FVector::DotProduct(Off, Rail);
		if (Along < 50.f || Along > H->RailLength() - 50.f)
		{
			Fail(TEXT("hoist:drive-under"), FString::Printf(TEXT("her bumper is %.0f cm along a %.0f cm runway: out of its reach"), Along, H->RailLength()));
			return;
		}
		DeadIronSim::TruckState* S = T->SimState();
		const DeadIronSim::V3 D = DITruckFrame::FromUnreal(-Across);
		S->Pos.x += D.x;
		S->Pos.z += D.z;
		S->Vel = DeadIronSim::V3(0, 0, 0);
		S->AngVel = DeadIronSim::V3(0, 0, 0);
		UE_LOG(LogDeadIron, Log, TEXT("hoist: her bumper was %.0f cm off the runway's line; moved under it"), Across.Size());
		Go(EStep::Settle);
		return;
	}
	case EStep::Settle:
	{
		if (StepAge < 3.0) return;
		const FVector B = Bumper();
		const FVector Off = B - H->GetActorLocation();
		const FVector Rail = H->RailDir().GetSafeNormal2D();
		const float Across = ((Off - Rail * FVector::DotProduct(Off, Rail)) * FVector(1, 1, 0)).Size();
		if (Across > 25.f)
		{
			Fail(TEXT("hoist:drive-under"), FString::Printf(TEXT("her bumper settled %.0f cm off the runway's line"), Across));
			return;
		}
		if (BackWheelsDown() < 2)
		{
			Fail(TEXT("hoist:drive-under"), FString::Printf(TEXT("only %d back wheels on the floor before lifting"), BackWheelsDown()));
			return;
		}
		BumperWas = B;
		Pass(TEXT("hoist:drive-under"));
		Go(EStep::Take);
		return;
	}
	case EStep::Take:
		if (StepAge < 0.1)
		{
			// Before the cradle, looking at the remote in it (Left mouse with empty hands, the kit's).
			const FVector At = R->GetActorLocation();
			const FVector Out = (H->GetActorLocation() + H->RailDir() * H->RailLength() * 0.5f - At).GetSafeNormal2D();
			StandAndLook(Me, At, At + Out * 110.f);
			return;
		}
		if (Kit->Carrying() == R)
		{
			Pass(TEXT("hoist:take"));
			Go(EStep::Travel);
			return;
		}
		if (StepAge > 0.6 && !bTapped)
		{
			bTapped = true;
			Tap(EDIKey::Work);
		}
		if (StepAge > 6.0) Fail(TEXT("hoist:take"), TEXT("Left mouse looking at the remote in its cradle didn't take it"));
		return;
	case EStep::Travel:
	{
		if (StepAge < 0.1)
		{
			StandByHook(Me);
			return;
		}
		if (StepAge > 0.5 && !HintSays(TEXT("Hoist remote")))
		{
			Fail(TEXT("hoist:travel"), TEXT("no remote prompt with the remote in hand"));
			return;
		}
		const float Want = FVector::DotProduct(Bumper() - H->GetActorLocation(), H->RailDir());
		if (Toward(H->TrolleyX(), Want, 10.f, EDIKey::HoistLeft, EDIKey::HoistRight) && StepAge > 1.0)
		{
			if (StepAge < 2.0) return;   // (stopped, the swing settling)
			if (FMath::Abs(H->TrolleyX() - Want) > 25.f)
			{
				Fail(TEXT("hoist:travel"), FString::Printf(TEXT("the trolley stopped %.0f cm from over her back bumper"), H->TrolleyX() - Want));
				return;
			}
			Pass(TEXT("hoist:travel"));
			Go(EStep::Lower);
			return;
		}
		if (StepAge > 60.0) Fail(TEXT("hoist:travel"), FString::Printf(TEXT("the trolley at %.0f cm, wanted %.0f"), H->TrolleyX(), Want));
		return;
	}
	case EStep::Lower:
	{
		const float Want = Bumper().Z + 15.f;
		if (Toward(H->HookWorld().Z, Want, 6.f, EDIKey::HoistDown, EDIKey::HoistUp))
		{
			if (StepAge < 1.5) return;
			Pass(TEXT("hoist:lower"));
			Go(EStep::Rig);
			return;
		}
		if (StepAge > 60.0) Fail(TEXT("hoist:lower"), FString::Printf(TEXT("the hook at %.0f cm, wanted %.0f"), H->HookWorld().Z, Want));
		return;
	}
	case EStep::Rig:
	{
		if (H->RiggedTruck() == T)
		{
			if (H->RigKind() != ERig::Rear)
			{
				Fail(TEXT("hoist:rig"), FString::Printf(TEXT("rigged by %s, not her back bumper"), UTF8_TO_TCHAR(DeadIronHoist::RigName(H->RigKind()))));
				return;
			}
			Pass(TEXT("hoist:rig"));
			Go(EStep::Lift);
			return;
		}
		if (StepAge < 0.3) return;
		const FDIHoistOffer O = H->Offer();
		if (O.What != FDIHoistOffer::EWhat::RigTruck || O.Rig != ERig::Rear)
		{
			Fail(TEXT("hoist:rig"), FString::Printf(TEXT("the hook doesn't offer her back bumper (it says: %s)"), *O.Text));
			return;
		}
		if (!HintSays(TEXT("hook her back bumper")))
		{
			Fail(TEXT("hoist:rig"), TEXT("the prompt doesn't say Left mouse hooks her back bumper"));
			return;
		}
		if (!bTapped)
		{
			bTapped = true;
			Tap(EDIKey::Work);
		}
		if (StepAge > 4.0) Fail(TEXT("hoist:rig"), TEXT("Left mouse at her back bumper didn't hook her"));
		return;
	}
	case EStep::Lift:
		Key(EDIKey::HoistUp, true);
		PeakKg = FMath::Max(PeakKg, H->LoadKg());
		if (BackWheelsDown() == 0 && Bumper().Z - BumperWas.Z > 20.f)
		{
			Key(EDIKey::HoistUp, false);
			UE_LOG(LogDeadIron, Log, TEXT("hoist: her back up %.0f cm, %.0f kg on the hook"), Bumper().Z - BumperWas.Z, H->LoadKg());
			Pass(TEXT("hoist:lift"));
			Go(EStep::Hold);
			return;
		}
		if (H->RiggedTruck() != T)
		{
			Fail(TEXT("hoist:lift"), TEXT("the hook let go of her while lifting"));
			return;
		}
		if (StepAge > 45.0)
			Fail(TEXT("hoist:lift"), FString::Printf(TEXT("after 45 s her bumper up %.0f cm, %d back wheels still down, %.0f kg on the hook%s"), Bumper().Z - BumperWas.Z, BackWheelsDown(),
				H->LoadKg(), H->Overloaded() ? TEXT(" (OVERLOAD)") : TEXT("")));
		return;
	case EStep::Hold:
	{
		if (StepAge < 4.0) return;
		const float Speed = T->SimState() ? float(T->SimState()->Vel.Length() * 100.0) : 0.f;
		const float Up = Bumper().Z - BumperWas.Z;
		if (BackWheelsDown() > 0 || Up < 15.f)
		{
			Fail(TEXT("hoist:hold"), FString::Printf(TEXT("she came down by herself (%.0f cm up, %d back wheels down)"), Up, BackWheelsDown()));
			return;
		}
		if (H->LoadKg() < 200.f || H->LoadKg() > H->RatingKg())
		{
			Fail(TEXT("hoist:hold"), FString::Printf(TEXT("the hook says %.0f kg (her back end should be a share of her weight, under its %.0f)"), H->LoadKg(), H->RatingKg()));
			return;
		}
		if (!HintSays(TEXT("On the hook")))
		{
			Fail(TEXT("hoist:hold"), TEXT("the prompt doesn't say what's on the hook"));
			return;
		}
		UE_LOG(LogDeadIron, Log, TEXT("hoist: hanging %.0f cm up, %.0f kg on the hook (peak %.0f), moving %.1f cm/s"), Up, H->LoadKg(), PeakKg, Speed);
		if (Speed > 15.f)
		{
			Fail(TEXT("hoist:hold"), FString::Printf(TEXT("she's still moving %.0f cm/s"), Speed));
			return;
		}
		Pass(TEXT("hoist:hold"));
		Go(EStep::LetDown);
		return;
	}
	case EStep::LetDown:
	{
		Key(EDIKey::HoistDown, true);
		if (BackWheelsDown() >= 2 && H->Offer().What == FDIHoistOffer::EWhat::Unrig && StepAge > 1.0)
		{
			Key(EDIKey::HoistDown, false);
			Pass(TEXT("hoist:let-down"));
			Go(EStep::Unrig);
			return;
		}
		if (StepAge > 45.0)
			Fail(TEXT("hoist:let-down"), FString::Printf(TEXT("%d back wheels down, %.0f kg on the hook, the hook offers: %s"), BackWheelsDown(), H->LoadKg(), *H->Offer().Text));
		return;
	}
	case EStep::Unrig:
		if (StepAge < 0.5) return;
		if (!H->RiggedTruck())
		{
			Pass(TEXT("hoist:unrig"));
			Go(EStep::Stow);
			return;
		}
		if (!bTapped)
		{
			bTapped = true;
			Tap(EDIKey::Work);
		}
		if (StepAge > 4.0) Fail(TEXT("hoist:unrig"), FString::Printf(TEXT("Left mouse didn't unhook her (the hook offers: %s)"), *H->Offer().Text));
		return;
	case EStep::Stow:
		if (StepAge < 0.1)
		{
			const FVector At = R->Cradle() ? R->Cradle()->GetActorLocation() : R->GetActorLocation();
			const FVector Out = (H->GetActorLocation() + H->RailDir() * H->RailLength() * 0.5f - At).GetSafeNormal2D();
			StandAndLook(Me, At, At + Out * 110.f);
			return;
		}
		if (R->InCradle() && Kit->Carrying() != R)
		{
			Pass(TEXT("hoist:stow"));
			Go(EStep::Done);
			return;
		}
		if (StepAge > 0.5 && !HintSays(TEXT("cradle")))
		{
			Fail(TEXT("hoist:stow"), TEXT("looking at the cradle, the prompt doesn't say left mouse hangs the remote back"));
			return;
		}
		if (StepAge > 0.6 && !bTapped)
		{
			bTapped = true;
			Tap(EDIKey::Work);
		}
		if (StepAge > 5.0) Fail(TEXT("hoist:stow"), TEXT("left mouse looking at the cradle didn't hang the remote back"));
		return;
	case EStep::Done:
		Quit();
		return;
	}
}
