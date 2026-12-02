// The player body's hands-off check (DIAvatarTest.h).
#include "Avatar/DIAvatarTest.h"

#include "DeadIron.h"
#include "Avatar/DIAvatarComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Vehicle/Cab.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"

namespace
{
// What of a player's character throws a shadow without being drawn: only his avatar's whole body may (his
// own shadow while he sees through his eyes). 0.7.1: the old stand-in's shadow stood at a truck's door.
FString StrayShadows(const AActor* Who, const UDIAvatarComponent* A)
{
	TArray<FString> Names;
	TInlineComponentArray<UPrimitiveComponent*> Prims(Who);
	for (const UPrimitiveComponent* P : Prims)
		if (P && P->IsRegistered() && P->CastShadow && P->bCastHiddenShadow && !P->IsVisible() && P != A->BodyMesh()) Names.Add(P->GetName());
	return FString::Join(Names, TEXT(", "));
}
} // namespace

ADIAvatarTest::ADIAvatarTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;   // (after the bodies are posed)
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIAvatarTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DIAvatarTest"))) return;
	for (TActorIterator<ADIAvatarTest> It(World); It; ++It) return;
	if (World->SpawnActor<ADIAvatarTest>()) { UE_LOG(LogDeadIron, Log, TEXT("DI TEST start: avatar on %s"), *World->GetMapName()); }
}

void ADIAvatarTest::Pass(const FString& Name) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *Name); }

void ADIAvatarTest::Fail(const FString& Name, const FString& Why)
{
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *Name, *Why);
	Quit();
}

void ADIAvatarTest::Quit()
{
	bDone = true;
	SetActorTickEnabled(false);
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADIAvatarTest::Shot(const FString& Name)
{
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("AvatarTest");
	IFileManager::Get().MakeDirectory(*Dir, true);
	FScreenshotRequest::RequestScreenshot(Dir / (Name + TEXT(".png")), false, false);
	UE_LOG(LogDeadIron, Display, TEXT("avatar: picture %s"), *(Dir / (Name + TEXT(".png"))));
}

void ADIAvatarTest::Next(EStep S)
{
	Step = S;
	StepAge = 0.0;
	bShot = false;
}

UDIAvatarComponent* ADIAvatarTest::Avatar() const { return UDIAvatarComponent::Of(Me.Get()); }

void ADIAvatarTest::LookFrom(const FVector& Eye, const FVector& At)
{
	ACameraActor* Cam = Camera.Get();
	if (!Cam) Camera = Cam = GetWorld()->SpawnActor<ACameraActor>(Eye, (At - Eye).Rotation());
	if (!Cam) return;
	Cam->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) PC->SetViewTarget(Cam);
}

void ADIAvatarTest::ViewMine()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC && PC->GetPawn()) PC->SetViewTarget(PC->GetPawn());
}

void ADIAvatarTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	StepAge += DeltaSeconds;
	if (Age > Timeout) return Fail(TEXT("avatar"), FString::Printf(TEXT("timed out at step %d"), int32(Step)));
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	ADICharacter* M = Me.Get();
	UDIAvatarComponent* A = Avatar();
	if (Step != EStep::Settle && (!M || !A)) return Fail(TEXT("avatar"), TEXT("the player's character went"));
	const DeadIronAvatar::FPose& P = A ? A->Pose() : DeadIronAvatar::FPose();
	const UCameraComponent* Eyes = M ? M->FindComponentByClass<UCameraComponent>() : nullptr;

	switch (Step)
	{
	case EStep::Settle:
	{
		if (StepAge < 3.0) return;
		M = PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
		if (!M)
		{
			if (StepAge > 20.0) return Fail(TEXT("avatar"), TEXT("no player character to look at"));
			return;
		}
		Me = M;
		A = Avatar();
		if (!A) return Fail(TEXT("avatar:mesh"), TEXT("the character has no avatar component"));
		if (!A->IsReady()) return Fail(TEXT("avatar:mesh"), A->WhyNot());
		if (A->RestFit() > 3.f) return Fail(TEXT("avatar:mesh"), FString::Printf(TEXT("rest bones %.1f cm off"), A->RestFit()));
		Pass(FString::Printf(TEXT("avatar:mesh rest bones within %.2f cm"), A->RestFit()));
		ViewMine();
		// Looking level (a look down rightly takes his eye forward over his toes).
		if (AController* C = M->GetController()) C->SetControlRotation(FRotator(0.f, M->GetActorRotation().Yaw, 0.f));
		return Next(EStep::Stand);
	}
	case EStep::Stand:
	{
		if (StepAge < 1.5) return;
		if (!A->IsFirstPerson()) return Fail(TEXT("avatar:stand"), TEXT("not seen from his own eyes in his own view"));
		if (!A->SelfMesh()->IsVisible() || A->BodyMesh()->IsVisible()) return Fail(TEXT("avatar:stand"), TEXT("his own view draws the wrong copy"));
		if (!A->BodyMesh()->bCastHiddenShadow) return Fail(TEXT("avatar:stand"), TEXT("no shadow of his own"));
		if (const FString Stray = StrayShadows(M, A); !Stray.IsEmpty()) return Fail(TEXT("avatar:stand"), FString::Printf(TEXT("a shadow from what isn't drawn: %s"), *Stray));
		// (Measured looking level, before the look down for the picture: build 8 measured it again looking
		// down, where his eye rightly goes forward over his toes.)
		const FVector Off = Eyes ? A->BodyFrame().GetRotation().UnrotateVector(A->WorldEye() - Eyes->GetComponentLocation()) : FVector(999.0);
		if (!bShot) LevelEyeOff = Off.Size();
		const double EyeOff = LevelEyeOff;
		if (!bShot && EyeOff > 12.0)
			return Fail(TEXT("avatar:stand"), FString::Printf(TEXT("his eye %.0f cm from the camera (%.1f forward, %.1f right, %.1f up; ground under his feet %.1f, %.1f; pitch %.0f; eye wanted %.0f up)"),
				EyeOff, Off.X, Off.Y, Off.Z, A->PoseIn().GroundL, A->PoseIn().GroundR, A->PoseIn().LookPitch, A->PoseIn().EyeHeight));
		if (!bShot)
		{
			// Looking down at himself.
			if (AController* C = M->GetController()) C->SetControlRotation(FRotator(-55.f, M->GetActorRotation().Yaw, 0.f));
			bShot = true;
			return;
		}
		if (StepAge < 2.5) return;
		Shot(TEXT("own_body"));
		if (AController* C = M->GetController()) C->SetControlRotation(FRotator(0.f, M->GetActorRotation().Yaw, 0.f));
		Pass(FString::Printf(TEXT("avatar:stand eye %.1f cm from the camera"), EyeOff));
		return Next(EStep::Front);
	}
	case EStep::Front:
	{
		const FVector Feet = A->BodyFrame().GetLocation();
		const FVector Fwd = M->GetActorForwardVector();
		LookFrom(Feet + Fwd * 300.f + M->GetActorRightVector() * 60.f + FVector(0, 0, 130.f), Feet + FVector(0, 0, 95.f));
		if (StepAge < 1.0) return;
		if (A->IsFirstPerson() || !A->BodyMesh()->IsVisible()) return Fail(TEXT("avatar:stand"), TEXT("from another camera he isn't drawn whole"));
		if (!bShot) { Shot(TEXT("stand_front")); bShot = true; return; }
		if (StepAge < 1.5) return;
		// The way with the most room to walk (traced at his chest).
		double Best = -1.0;
		for (int32 I = 0; I < 12; ++I)
		{
			const FVector D = FRotator(0.f, M->GetActorRotation().Yaw + I * 30.f, 0.f).Vector();
			FHitResult Hit;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIAvatarTest), false, M);
			const FVector From = M->GetActorLocation() + FVector(0, 0, 40);
			const double Room = GetWorld()->LineTraceSingleByChannel(Hit, From, From + D * 1500.0, ECC_Visibility, Q) ? Hit.Distance : 1500.0;
			if (Room > Best) { Best = Room; WalkDir = D; }
		}
		if (AController* C = M->GetController()) C->SetControlRotation(WalkDir.Rotation());
		PhaseRun = 0.0;
		LastPhase = A->Poser()->Phase;
		MostSpeed = 0.0;
		return Next(EStep::Walk);
	}
	case EStep::Walk:
	{
		M->AddMovementInput(WalkDir, 1.f);
		double D = A->Poser()->Phase - LastPhase;
		if (D < -0.5) D += 1.0;
		PhaseRun += FMath::Max(0.0, D);
		LastPhase = A->Poser()->Phase;
		MostSpeed = FMath::Max(MostSpeed, M->GetVelocity().Size2D());
		const FVector Feet = A->BodyFrame().GetLocation();
		LookFrom(Feet - M->GetActorRightVector() * 350.f + FVector(0, 0, 120.f), Feet + FVector(0, 0, 90.f));
		if (StepAge > 1.5 && !bShot) { Shot(TEXT("walk")); bShot = true; }
		if (StepAge < 3.0) return;
		if (MostSpeed < 150.0) return Fail(TEXT("avatar:walk"), FString::Printf(TEXT("he only got to %.0f cm/s (boxed in?)"), MostSpeed));
		if (PhaseRun < 1.5) return Fail(TEXT("avatar:walk"), FString::Printf(TEXT("only %.1f strides in 3 s at %.0f cm/s"), PhaseRun, MostSpeed));
		Pass(FString::Printf(TEXT("avatar:walk %.1f strides in 3 s at %.0f cm/s"), PhaseRun, MostSpeed));
		ViewMine();
		M->Crouch();
		return Next(EStep::Crouch);
	}
	case EStep::Crouch:
	{
		if (StepAge < 2.0) return;
		const double Want = Eyes ? Eyes->GetComponentLocation().Z : 0.0;
		const double Got = A->WorldEye().Z;
		const double Drop = Want - A->BodyFrame().GetLocation().Z;
		if (Drop > 140.0) return Fail(TEXT("avatar:crouch"), FString::Printf(TEXT("the camera only came down to %.0f cm"), Drop));
		if (FMath::Abs(Got - Want) > 8.0) return Fail(TEXT("avatar:crouch"), FString::Printf(TEXT("his eye %.0f cm from the camera's (at %.0f cm)"), Got - Want, Drop));
		const FVector Feet = A->BodyFrame().GetLocation();
		LookFrom(Feet + M->GetActorForwardVector() * 250.f + M->GetActorRightVector() * 150.f + FVector(0, 0, 110.f), Feet + FVector(0, 0, 60.f));
		if (!bShot) { bShot = true; return; }
		if (StepAge < 2.6) return;
		Shot(TEXT("crouch"));
		Pass(FString::Printf(TEXT("avatar:crouch eye at %.0f cm, %.1f cm from the camera's"), Got - A->BodyFrame().GetLocation().Z, Got - Want));
		M->UnCrouch();
		ViewMine();
		return Next(EStep::Truck);
	}
	case EStep::Truck:
	{
		if (StepAge < 1.0) return;
		UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
		if (!Trucks) return Fail(TEXT("avatar:seat"), TEXT("no trucks on this map"));
		// A ranger on clear ground near him.
		const FName Kind = TEXT("ranger");
		ADITruck* T = nullptr;
		for (int32 R = 0; R < 5 && !T; ++R)
			for (int32 I = 0; I < 12 && !T; ++I)
			{
				const float Yaw = M->GetActorRotation().Yaw + I * 30.f;
				const FVector At = M->GetActorLocation() + FRotator(0.f, Yaw, 0.f).Vector() * (700.f + R * 500.f);
				if (Trucks->ClearFor(Kind, At, Yaw + 90.f)) T = Trucks->Spawn(Kind, At, Yaw + 90.f);
			}
		if (!T) return Fail(TEXT("avatar:seat"), TEXT("nowhere clear to stand a truck"));
		Truck = T;
		return Next(EStep::Seat);
	}
	case EStep::Seat:
	{
		ADITruck* T = Truck.Get();
		if (!T) return Fail(TEXT("avatar:seat"), TEXT("the truck went"));
		if (StepAge < 3.0) return;
		if (!bShot)
		{
			if (!T->Board(M)) return Fail(TEXT("avatar:seat"), TEXT("couldn't get in"));
			bShot = true;
			return;
		}
		if (StepAge < 5.0) return;
		if (!A->IsSeated() || A->SeatedIn() != T) return Fail(TEXT("avatar:seat"), TEXT("not sat in her"));
		const DeadIronSim::CabSeat* S = T->Seat();
		if (!S) return Fail(TEXT("avatar:seat"), TEXT("she has no seat in cabs.json"));
		const FVector SeatEye = T->DesignFrame().TransformPosition(DITruckFrame::ToUnreal(S->Eye));
		const double EyeOff = (A->WorldEye() - SeatEye).Size();
		if (EyeOff > 2.0) return Fail(TEXT("avatar:seat"), FString::Printf(TEXT("his eye %.1f cm from her seat's"), EyeOff));
		if (!A->BodyMesh()->IsVisible() && !A->SelfMesh()->IsVisible()) return Fail(TEXT("avatar:seat"), TEXT("not drawn in her seat"));
		if (const FString Stray = StrayShadows(M, A); !Stray.IsEmpty()) return Fail(TEXT("avatar:seat"), FString::Printf(TEXT("a shadow at her door from what isn't drawn: %s"), *Stray));
		for (int32 H = 0; H < 2; ++H)
			if (P.HandMiss[H] > 3.0)
				return Fail(TEXT("avatar:seat"), FString::Printf(TEXT("his %s hand %.1f cm off the wheel"), H ? TEXT("right") : TEXT("left"), P.HandMiss[H]));
		// Looking in at her driver's window.
		const FTransform D = T->DesignFrame();
		const FVector Side = D.GetRotation().RotateVector(FVector(S->Eye.x >= 0.0 ? 1.0 : -1.0, 0.0, 0.0));
		LookFrom(SeatEye + Side * 260.f + D.GetRotation().RotateVector(FVector(0.0, -60.0, 20.0)), SeatEye - FVector(0, 0, 25.f));
		Frames = Missed = 0;
		MostMiss = 0.0;
		return Next(EStep::Steer);
	}
	case EStep::Steer:
	{
		ADITruck* T = Truck.Get();
		if (!T) return Fail(TEXT("avatar:seat"), TEXT("the truck went"));
		// Lock to lock and back over six seconds, the hands going round with the wheel.
		const float Steer = FMath::Sin(float(StepAge) * PI / 3.f);
		T->TestPedals(0.f, 0.f, Steer);
		if (StepAge > 0.5)
		{
			++Frames;
			const double Worst = FMath::Max(P.HandMiss[0], P.HandMiss[1]);
			MostMiss = FMath::Max(MostMiss, Worst);
			if (Worst > 4.0) ++Missed;
		}
		if (StepAge > 1.5 && !bShot) { Shot(TEXT("seat")); bShot = true; }
		if (StepAge < 6.5) return;
		T->TestPedals(0.f, 0.f, 0.f);
		const double Off = Frames ? double(Missed) / Frames : 1.0;
		if (Off > 0.2) return Fail(TEXT("avatar:seat"), FString::Printf(TEXT("hands off the wheel %.0f%% of the time steering (worst %.1f cm)"), Off * 100.0, MostMiss));
		if (MostMiss > 25.0) return Fail(TEXT("avatar:seat"), FString::Printf(TEXT("a hand %.0f cm off the wheel"), MostMiss));
		Pass(FString::Printf(TEXT("avatar:seat hands on the wheel %.0f%% of the time steering"), (1.0 - Off) * 100.0));
		T->DriverLeavesGame();
		return Next(EStep::Leave);
	}
	case EStep::Leave:
	{
		if (StepAge < 2.0) return;
		if (A->IsSeated()) return Fail(TEXT("avatar:leave"), TEXT("still sat in her"));
		if (M->IsHidden()) return Fail(TEXT("avatar:leave"), TEXT("hidden after getting out"));
		Pass(TEXT("avatar:leave"));
		// Seven more about him.
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		for (int32 I = 0; I < 7; ++I)
		{
			const FVector At = M->GetActorLocation() + FRotator(0.f, I * 360.f / 7.f, 0.f).Vector() * 300.f;
			if (AActor* O = GetWorld()->SpawnActor<AActor>(M->GetClass(), At, FRotator(0.f, I * 360.f / 7.f + 180.f, 0.f), SP)) Crowd.Add(O);
		}
		LookFrom(M->GetActorLocation() + FVector(-700.f, -300.f, 350.f), M->GetActorLocation());
		Frames = 0;
		CostSum = 0.0;
		return Next(EStep::Crowd);
	}
	case EStep::Crowd:
	{
		if (StepAge < 2.0) return;
		if (!bShot) { Shot(TEXT("crowd")); bShot = true; }
		++Frames;
		double Cost = A->LastCostMs();
		int32 Drawn = 1;
		for (const TWeakObjectPtr<AActor>& O : Crowd)
			if (const UDIAvatarComponent* C = UDIAvatarComponent::Of(O.Get()))
			{
				Cost += C->LastCostMs();
				Drawn += C->IsReady() ? 1 : 0;
			}
		CostSum += Cost;
		if (StepAge < 5.0) return;
		const double Ms = CostSum / FMath::Max(1, Frames);
		const double Fps = Frames / (StepAge - 2.0);
		if (Drawn < 8) return Fail(TEXT("avatar:crowd"), FString::Printf(TEXT("only %d of 8 bodies drawn"), Drawn));
		if (Ms > 1.5) return Fail(TEXT("avatar:crowd"), FString::Printf(TEXT("8 bodies take %.2f ms a frame"), Ms));
		// Under 60 only counts against the bodies when they take a real share of the frame.
		if (Fps < 60.0 && Ms > 0.1 * 1000.0 / Fps) return Fail(TEXT("avatar:crowd"), FString::Printf(TEXT("%.0f fps, %.2f ms of it the bodies"), Fps, Ms));
		Pass(FString::Printf(TEXT("avatar:crowd 8 bodies %.2f ms a frame, %.0f fps"), Ms, Fps));
		Pass(TEXT("avatar"));
		Next(EStep::Done);
		return Quit();
	}
	default:
		return;
	}
}
