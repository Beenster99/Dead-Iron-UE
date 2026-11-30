#include "Workshop/DICraneTest.h"

#include "DeadIron.h"
#include "Camera/CameraActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/FileManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Workshop/DIEngineCrane.h"
#include "Workshop/DIWorkshopSubsystem.h"

ADICraneTest::ADICraneTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADICraneTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DICraneTest"))) return;
	for (TActorIterator<ADICraneTest> It(World); It; ++It) return;
	if (World->SpawnActor<ADICraneTest>())
		{ UE_LOG(LogDeadIron, Log, TEXT("DI TEST start: crane on %s"), *World->GetMapName()); }
}

void ADICraneTest::Pass(const FString& Name) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *Name); }

void ADICraneTest::Fail(const FString& Name, const FString& Why)
{
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *Name, *Why);
	Quit();
}

void ADICraneTest::Quit()
{
	bDone = true;
	SetActorTickEnabled(false);
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADICraneTest::Shot(const FString& Name)
{
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("CraneTest");
	IFileManager::Get().MakeDirectory(*Dir, true);
	FScreenshotRequest::RequestScreenshot(Dir / (Name + TEXT(".png")), false, false);
	UE_LOG(LogDeadIron, Display, TEXT("crane: picture %s"), *(Dir / (Name + TEXT(".png"))));
}

void ADICraneTest::Next(EStep S)
{
	Step = S;
	StepAge = 0.0;
}

bool ADICraneTest::Attached(FString& Why) const
{
	// Every part where the rig says: the rod's top on the boom's pin, the tackle on the tip, the hook
	// under it, all within a few millimetres (in the crane's own frame, cm).
	const ADIEngineCrane* C = Crane.Get();
	TArray<UStaticMeshComponent*> Meshes;
	C->GetComponents(Meshes);
	auto Find = [&](const TCHAR* Name) -> UStaticMeshComponent* {
		for (UStaticMeshComponent* M : Meshes)
			if (M->GetName() == Name) return M;
		return nullptr;
	};
	const UStaticMeshComponent* Boom = Find(TEXT("Boom"));
	const UStaticMeshComponent* Rod = Find(TEXT("RamRod"));
	const UStaticMeshComponent* Tackle = Find(TEXT("Tackle"));
	if (!Boom || !Rod || !Tackle)
	{
		Why = TEXT("parts missing");
		return false;
	}
	const DeadIronWorkshop::CraneRig& R = C->Rig();
	const FTransform& T = C->GetActorTransform();
	const float HookZ = float(T.InverseTransformPosition(C->HookPoint()->GetComponentLocation()).Z);
	const float TipZ = float(T.InverseTransformPosition(Tackle->GetComponentLocation()).Z);
	if (FMath::Abs(HookZ - C->HookHeight()) > 0.5f) Why = FString::Printf(TEXT("hook %.1f cm up, the rig says %.1f"), HookZ, C->HookHeight());
	else if (FMath::Abs(TipZ - float(R.Tip().Z * 100.0)) > 0.5f) Why = FString::Printf(TEXT("tackle %.1f cm up, the tip is %.1f"), TipZ, R.Tip().Z * 100.0);
	else if (FMath::Abs(float(T.InverseTransformPosition(Rod->GetComponentLocation()).Z) - float(R.RamTopAt(R.Boom()).Z * 100.0)) > 0.5f) Why = TEXT("the ram's rod is off its pin");
	return Why.IsEmpty();
}

void ADICraneTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	StepAge += DeltaSeconds;
	if (Age > Timeout) return Fail(TEXT("crane"), FString::Printf(TEXT("timed out at step %d"), int32(Step)));
	ADIEngineCrane* C = Crane.Get();
	FString Why;
	switch (Step)
	{
	case EStep::Settle:
	{
		if (StepAge < 3.0) return;
		UDIWorkshopSubsystem* W = UDIWorkshopSubsystem::Get(this);
		if (!W) return Fail(TEXT("crane"), TEXT("no workshop on this map"));
		// In front of a player start (or the world's middle), on the floor.
		FVector At = FVector::ZeroVector;
		float Yaw = 0.f;
		for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
		{
			At = It->GetActorLocation() + It->GetActorForwardVector() * 300.f;
			Yaw = It->GetActorRotation().Yaw;
			break;
		}
		C = W->SpawnCrane(At, Yaw);
		if (!C) return Fail(TEXT("crane"), TEXT("couldn't stand a crane"));
		Crane = C;
		Start = C->GetActorLocation();
		// A camera off its left side, looking at the boom.
		const FTransform T = C->GetActorTransform();
		const FVector Eye = T.TransformPosition(FVector(60.f, -420.f, 170.f)), Look = T.TransformPosition(FVector(80.f, 0.f, 110.f));
		ACameraActor* Cam = GetWorld()->SpawnActor<ACameraActor>(Eye, (Look - Eye).Rotation());
		Camera = Cam;
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
			if (Cam) PC->SetViewTarget(Cam);
		if (!C->HasModel()) return Fail(TEXT("crane:model"), TEXT("drawn with engine shapes: /Game/Workshop/Crane not imported (Tools/crane/ue_import_crane.py)"));
		Pass(TEXT("crane:model"));
		C->HostSetBoom(float(C->Rig().Geometry().MinDeg));
		return Next(EStep::Down);
	}
	case EStep::Down:
		if (!C) return Fail(TEXT("crane"), TEXT("the crane went"));
		if (StepAge < 1.0) return;
		if (!Attached(Why)) return Fail(TEXT("crane:pump"), TEXT("right down: ") + Why);
		Shot(TEXT("crane_down"));
		HookLow = C->HookHeight();
		LastBoom = C->BoomDeg();
		C->HostControls(true, false);
		return Next(EStep::Pump);
	case EStep::Pump:
		if (!C) return Fail(TEXT("crane"), TEXT("the crane went"));
		MostPump = FMath::Max(MostPump, float(C->Rig().PumpDeg()));
		if (C->BoomDeg() < LastBoom - 0.01f) bSank = true;
		LastBoom = C->BoomDeg();
		if (!Attached(Why)) return Fail(TEXT("crane:pump"), FString::Printf(TEXT("at %.1f deg: %s"), C->BoomDeg(), *Why));
		if (!C->Rig().AtTop())
		{
			if (StepAge > 60.0) return Fail(TEXT("crane:pump"), FString::Printf(TEXT("only %.1f deg after 60 s of pumping"), C->BoomDeg()));
			return;
		}
		C->HostControls(false, false);
		if (bSank) return Fail(TEXT("crane:pump"), TEXT("the boom sank while pumped"));
		if (MostPump < float(C->Rig().Geometry().PumpStrokeDeg) - 2.f) return Fail(TEXT("crane:pump"), FString::Printf(TEXT("the handle only went %.0f deg"), MostPump));
		if (C->HookHeight() - HookLow < 150.f) return Fail(TEXT("crane:pump"), FString::Printf(TEXT("the hook only rose %.0f cm"), C->HookHeight() - HookLow));
		Pass(FString::Printf(TEXT("crane:pump %d strokes in %.0f s, hook %.0f -> %.0f cm"), C->Rig().Strokes(), StepAge, HookLow, C->HookHeight()));
		return Next(EStep::Up);
	case EStep::Up:
		if (!C) return Fail(TEXT("crane"), TEXT("the crane went"));
		if (StepAge < 1.5) return;
		Shot(TEXT("crane_up"));
		C->HostControls(false, true);
		return Next(EStep::Release);
	case EStep::Release:
		if (!C) return Fail(TEXT("crane"), TEXT("the crane went"));
		if (!Attached(Why)) return Fail(TEXT("crane:release"), Why);
		if (!C->Rig().AtBottom())
		{
			if (StepAge > 90.0) return Fail(TEXT("crane:release"), TEXT("not down after 90 s"));
			return;
		}
		C->HostControls(false, false);
		if (StepAge < 12.0) return Fail(TEXT("crane:release"), FString::Printf(TEXT("down in %.1f s: too quick"), StepAge));
		Pass(FString::Printf(TEXT("crane:release down in %.0f s"), StepAge));
		return Next(EStep::Castors);
	case EStep::Castors:
	{
		if (!C) return Fail(TEXT("crane"), TEXT("the crane went"));
		// Roll it 1 m to its right over two seconds.
		const FVector Side = C->GetActorRightVector();
		if (StepAge < 2.0)
		{
			C->SetActorLocation(Start + Side * float(StepAge * 50.0), true);
			return;
		}
		float Worst = 0.f;
		for (int32 I = 0; I < 4; ++I) Worst = FMath::Max(Worst, FMath::Abs(FMath::Abs(C->CastorYawOf(I)) - 90.f));
		if (Worst > 10.f) return Fail(TEXT("crane:castors"), FString::Printf(TEXT("a castor is %.0f deg off trailing"), Worst));
		if (FMath::Abs(C->WheelTurnOf(0)) < 1.f) return Fail(TEXT("crane:castors"), TEXT("the wheels didn't turn"));
		Pass(TEXT("crane:castors"));
		Pass(TEXT("crane"));
		Next(EStep::Done);
		return Quit();
	}
	default:
		return;
	}
}
