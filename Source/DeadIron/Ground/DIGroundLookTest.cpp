// The ground look check (DIGroundLookTest.h).
#include "Ground/DIGroundLookTest.h"

#include "DeadIron.h"
#include "Ground/GroundMemorySubsystem.h"
#include "Sim/Water/Water.h"
#include "Water/DIWaterSubsystem.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "TextureResource.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformFileManager.h"
#include "ImageUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "UnrealClient.h"

namespace
{
// The two ruts pressed in view: a truck's track, 10 m long, 1.8 m apart, 12 cm deep.
constexpr double RutLength = 1000.0, RutGauge = 180.0, RutDepth = 0.12;
// The picture: its size and the lens's horizontal field of view (degrees).
constexpr int32 PicW = 1280, PicH = 720;
constexpr float PicFov = 90.f;

void SetPatchMode(int32 Mode)
{
	if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("di.Ground.Patch"))) V->Set(Mode, ECVF_SetByCode);
}
} // namespace

ADIGroundLookTest::ADIGroundLookTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIGroundLookTest::StartIfAsked(UWorld* World)
{
	if (!World || !FParse::Param(FCommandLine::Get(), TEXT("DIGroundTest"))) return;
	if (World->GetNetMode() == NM_DedicatedServer || World->GetNetMode() == NM_Client) return;
	for (TActorIterator<ADIGroundLookTest> It(World); It; ++It) return;
	if (ADIGroundLookTest* T = World->SpawnActor<ADIGroundLookTest>())
	{
		UE_LOG(LogDeadIron, Log, TEXT("DI TEST start: ground look on %s"), *World->GetMapName());
		T->Plan();
	}
}

void ADIGroundLookTest::Pass(const FString& Step) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *Step); }

void ADIGroundLookTest::Fail(const FString& Step, const FString& Why)
{
	bFailed = true;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *Step, *Why);
}

void ADIGroundLookTest::Finish()
{
	if (bDone) return;
	bDone = true;
	SetPatchMode(1);
	if (!bFailed) Pass(TEXT("ground"));
	UGameplayStatics::SetGamePaused(this, false);
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIGroundLookTest::Wait(float Seconds)
{
	TSharedRef<float> Left = MakeShared<float>(Seconds);
	Add(TEXT("wait"), [Left](float Dt) { return (*Left -= Dt) <= 0.f; });
}

void ADIGroundLookTest::Capture(const FString& Name)
{
	// Settle (temporal upscaling converges on a still view), then read the frame back.
	Wait(1.5f);
	Add(TEXT("capture ") + Name, [this, Name](float) { return Take(Name); });
}

bool ADIGroundLookTest::Take(const FString& Name)
{
	FTextureRenderTargetResource* R = Target ? Target->GameThread_GetRenderTargetResource() : nullptr;
	if (!R) return false;
	FShot S;
	FlushRenderingCommands();
	if (!R->ReadPixels(S.Px) || S.Px.Num() == 0) return false;
	S.W = Target->SizeX;
	S.H = Target->SizeY;
	int64 Lit = 0;
	for (FColor& C : S.Px)
	{
		C.A = 255;
		Lit += (C.R + C.G + C.B) > 15;
	}
	TArray64<uint8> Png;
	FImageUtils::PNGCompressImageArray(S.W, S.H, TArrayView64<const FColor>(S.Px.GetData(), S.Px.Num()), Png);
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("GroundTest");
	FFileHelper::SaveArrayToFile(Png, *(Dir / Name + TEXT(".png")));
	// A black picture would pass "nothing changed" checks while seeing nothing: say so at once.
	if (Lit < S.Px.Num() / 10)
		Fail(TEXT("ground:capture"), FString::Printf(TEXT("%s is nearly black (%lld of %d pixels lit): the capture saw nothing"), *Name, Lit, S.Px.Num()));
	Shots.Add(Name, MoveTemp(S));
	return true;
}

bool ADIGroundLookTest::ToPicture(const FVector& P, int32 W, int32 H, FVector2D& Px) const
{
	// The lens's own projection (a plain perspective, horizontal field of view PicFov), in its local frame:
	// X forward, Y right, Z up.
	const FVector L = Look.UnrotateVector(P - Eye);
	if (L.X < 1.0) return false;
	const double F = (W * 0.5) / FMath::Tan(FMath::DegreesToRadians(PicFov * 0.5));
	Px.X = W * 0.5 + L.Y / L.X * F;
	Px.Y = H * 0.5 - L.Z / L.X * F;
	return true;
}

bool ADIGroundLookTest::FindSpot(const FVector& From, const FVector& Ahead)
{
	UGroundMemorySubsystem* Ground = UGroundMemorySubsystem::Get(this);
	UWorld* World = GetWorld();
	if (!Ground || !World) return false;
	const DeadIronSim::IWater* Water = UDIWaterSubsystem::WaterOf(this);
	const FVector Fwd = Ahead.IsNearlyZero() ? FVector::ForwardVector : Ahead;
	// Whether a point (cm) is the map's own terrain from above: the first thing a ray down meets is a tile
	// tagged DIEstateGround, at the survey's height (so not a building, tree, bridge or plant), with ground
	// drawn there.
	auto Open = [&](const FVector& P) {
		const double Sx = DIGround::SimX(P), Sz = DIGround::SimZ(P);
		if (!Ground->Survey().Drawn(Sx, Sz)) return false;
		DeadIronSim::WaterHere Wh;
		if (Water && Water->At(Sx, Sz, Wh)) return false; // (a burn, the sea, a loch)
		const double H = Ground->Survey().Height(Sx, Sz) * 100.0;
		FHitResult Hit;
		FCollisionQueryParams Q(TEXT("DIGroundSpot"), true);
		if (!World->LineTraceSingleByChannel(Hit, FVector(P.X, P.Y, H + 3000.0), FVector(P.X, P.Y, H - 300.0), ECC_Visibility, Q)) return false;
		const UPrimitiveComponent* C = Hit.GetComponent();
		return C && C->ComponentHasTag(TEXT("DIEstateGround")) && FMath::Abs(Hit.ImpactPoint.Z - H) < 40.0;
	};
	for (const double R : {2500.0, 3500.0, 4500.0, 5500.0, 7000.0})
		for (int32 K = 0; K < 16; ++K)
		{
			// Round from straight ahead, alternating sides.
			const double Yaw = (K % 2 ? -1.0 : 1.0) * ((K + 1) / 2) * 22.5;
			const FVector Dir = Fwd.RotateAngleAxis(Yaw, FVector::UpVector);
			const FVector C = From + Dir * R;
			const FVector Side(-Dir.Y, Dir.X, 0.0);
			bool bOk = true;
			double Lo = 1e9, Hi = -1e9;
			// The ruts' strip (10 m by 1.8 m) and a margin round it, and the camera's ground.
			for (double T = -700.0; T <= 700.0 && bOk; T += 175.0)
				for (double U = -300.0; U <= 300.0 && bOk; U += 150.0)
				{
					const FVector P = C + Dir * T + Side * U;
					bOk = Open(P);
					const double H = Ground->Survey().Height(DIGround::SimX(P), DIGround::SimZ(P));
					Lo = FMath::Min(Lo, H);
					Hi = FMath::Max(Hi, H);
				}
			if (!bOk || Hi - Lo > 2.0) continue; // (not a crag: the camera must see the strip whole)
			const double Sx = DIGround::SimX(C), Sz = DIGround::SimZ(C);
			const FVector Mid = DIGround::ToUnreal(Sx, Ground->Survey().Height(Sx, Sz), Sz);
			// The camera stands 7 m back along the strip and 5 m up, from either end: it must see the strip
			// (0.5.0-b9: from the player's side the shed's roof hid it). Every sight line from the eye to the
			// strip meets the terrain first, near where it was aimed.
			for (const double Way : {-1.0, 1.0})
			{
				const FVector A = Dir * Way;
				const FVector EyeAt = Mid - A * 700.0 + FVector(0, 0, 500.0);
				bool bSeen = true;
				for (double T = -500.0; T <= 500.0 && bSeen; T += 250.0)
					for (const double U : {-150.0, 0.0, 150.0})
					{
						const FVector P = Mid + A * T + Side * U;
						const double Pz = Ground->Survey().Height(DIGround::SimX(P), DIGround::SimZ(P)) * 100.0;
						const FVector Aim(P.X, P.Y, Pz);
						FHitResult Hit;
						FCollisionQueryParams Q(TEXT("DIGroundSight"), true);
						if (!World->LineTraceSingleByChannel(Hit, EyeAt, Aim + (Aim - EyeAt).GetSafeNormal() * 100.0, ECC_Visibility, Q) ||
							!Hit.GetComponent() || !Hit.GetComponent()->ComponentHasTag(TEXT("DIEstateGround")) ||
							FVector::Dist(Hit.ImpactPoint, Aim) > 100.0)
						{
							bSeen = false;
							break;
						}
					}
				if (!bSeen) continue;
				Along = A;
				Spot = Mid;
				return true;
			}
		}
	return false;
}

void ADIGroundLookTest::Plan()
{
	// 1. A player standing on the map's own terrain.
	Add(TEXT("player"), [this](float) {
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		APawn* Me = PC ? PC->GetPawn() : nullptr;
		if (!Me || Age < 4.0) return false;
		UGroundMemorySubsystem* Ground = UGroundMemorySubsystem::Get(this);
		if (!Ground || !Ground->HasLevelSurvey())
		{
			Pass(TEXT("ground:skipped (no terrain of this map's own: the patch is never drawn here)"));
			Steps.Reset();
			Finish();
			return false;
		}
		// The spot: open terrain of the map's own, clear of buildings, trees and water, 25 to 70 m out from
		// the player (0.4.0-b8: 12 m ahead of a player in the shed fell on the shed's floor and yard, where no
		// rut shows, and the check failed while the ruts were fine), and in plain sight of the camera.
		if (!FindSpot(Me->GetActorLocation(), Me->GetActorForwardVector().GetSafeNormal2D()))
		{
			Fail(TEXT("ground:spot"), TEXT("no open terrain found within 70 m of the player"));
			Steps.Reset();
			Finish();
			return false;
		}
		// A fixed camera 7 m behind and 5 m above the spot, looking down at it.
		Eye = Spot - Along * 700.0 + FVector(0, 0, 500.0);
		Look = (Spot - Eye).Rotation();
		Camera = GetWorld()->SpawnActor<ACameraActor>(Eye, Look);
		if (!Camera) return false;
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		Camera->GetCameraComponent()->SetFieldOfView(PicFov);
		Target = UKismetRenderingLibrary::CreateRenderTarget2D(this, PicW, PicH, RTF_RGBA8);
		Lens = NewObject<USceneCaptureComponent2D>(Camera);
		if (!Target || !Lens) return false;
		Lens->SetupAttachment(Camera->GetRootComponent());
		Lens->FOVAngle = PicFov;
		Lens->TextureTarget = Target;
		Lens->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
		Lens->bCaptureEveryFrame = false; // (captured from Tick, which runs while paused)
		Lens->bCaptureOnMovement = false;
		Lens->bAlwaysPersistRenderingState = true;
		Lens->RegisterComponent();
		PC->SetViewTarget(Camera);
		PC->SetIgnoreMoveInput(true);
		PC->SetIgnoreLookInput(true);
		UE_LOG(LogDeadIron, Log, TEXT("ground: looking at (%.0f, %.0f, %.0f) cm"), Spot.X, Spot.Y, Spot.Z);
		return true;
	});
	Wait(3.f); // streaming, the camera cut settling
	// 2. Ruts pressed in view, then the world paused so nothing but the patch changes between pictures.
	Add(TEXT("press"), [this](float) {
		UGroundMemorySubsystem* Ground = UGroundMemorySubsystem::Get(this);
		const FVector Side(-Along.Y, Along.X, 0.0);
		for (const double Off : {-RutGauge / 2, RutGauge / 2})
			for (double T = -RutLength / 2; T <= RutLength / 2; T += 5.0)
			{
				const FVector P = Spot + Along * T + Side * Off;
				Ground->Map().Press(DIGround::SimX(P), DIGround::SimZ(P), RutDepth);
			}
		return true;
	});
	Wait(1.f);
	Add(TEXT("pause"), [this](float) { UGameplayStatics::SetGamePaused(this, true); return true; });
	Capture(TEXT("shown_a"));
	Add(TEXT("again"), [this](float) { return Take(TEXT("shown_b")); });
	Add(TEXT("hide"), [](float) { SetPatchMode(0); return true; });
	Capture(TEXT("hidden"));
	Add(TEXT("hole"), [](float) { SetPatchMode(2); return true; });
	Capture(TEXT("hole_open"));
	Add(TEXT("compare"), [this](float) { Compare(); Finish(); return true; });
}

TArray<bool> ADIGroundLookTest::RutMask(int32 W, int32 H, float Margin) const
{
	TArray<bool> M;
	M.Init(false, W * H);
	const FVector Side(-Along.Y, Along.X, 0.0);
	// Points over each rut's strip, out to the margin, projected to the screen; each marks a block of pixels.
	for (const double Off : {-RutGauge / 2, RutGauge / 2})
		for (double T = -RutLength / 2 - Margin; T <= RutLength / 2 + Margin; T += 10.0)
			for (double U = -Margin; U <= Margin; U += 10.0)
			{
				FVector2D Px;
				const FVector P = Spot + Along * T + Side * (Off + U);
				if (!ToPicture(P, W, H, Px)) continue;
				const int32 Cx = FMath::RoundToInt(Px.X); // (the captured picture's pixels)
				const int32 Cy = FMath::RoundToInt(Px.Y);
				for (int32 Y = Cy - 6; Y <= Cy + 6; ++Y)
					for (int32 X = Cx - 6; X <= Cx + 6; ++X)
						if (X >= 0 && Y >= 0 && X < W && Y < H) M[Y * W + X] = true;
			}
	return M;
}

void ADIGroundLookTest::Compare()
{
	const FShot* A = Shots.Find(TEXT("shown_a"));
	const FShot* B = Shots.Find(TEXT("shown_b"));
	const FShot* Hid = Shots.Find(TEXT("hidden"));
	const FShot* Hole = Shots.Find(TEXT("hole_open"));
	if (!A || !B || !Hid || !Hole || A->Px.Num() != Hid->Px.Num() || A->Px.Num() != B->Px.Num() || A->Px.Num() != Hole->Px.Num())
	{
		Fail(TEXT("ground:capture"), TEXT("pictures missing or of different sizes"));
		return;
	}
	const int32 W = A->W, H = A->H, N = W * H;
	// Pixels near the ruts (1.2 m) are expected to change; everything else is the base ground's own look.
	const TArray<bool> Near = RutMask(W, H, 120.f);
	auto Diff = [](const FColor& P, const FColor& Q) {
		return (FMath::Abs(P.R - Q.R) + FMath::Abs(P.G - Q.G) + FMath::Abs(P.B - Q.B)) / 3;
	};
	// Only the lower two thirds: the ground near the spot (the sky and far hills are not the patch's).
	const int32 Y0 = H / 3;
	int64 StillBig = 0, AwayBig = 0, AwayN = 0, NearBig = 0, NearN = 0, HoleBig = 0, All = 0;
	double StillSum = 0;
	for (int32 Y = Y0; Y < H; ++Y)
		for (int32 X = 0; X < W; ++X)
		{
			const int32 K = Y * W + X;
			++All;
			const int32 Ds = Diff(A->Px[K], B->Px[K]);
			StillSum += Ds;
			StillBig += Ds > 40;
			HoleBig += Diff(Hid->Px[K], Hole->Px[K]) > 40;
			const int32 Dp = Diff(A->Px[K], Hid->Px[K]);
			if (Near[K])
			{
				++NearN;
				NearBig += Dp > 24;
			}
			else
			{
				++AwayN;
				AwayBig += Dp > 40;
			}
		}
	const double StillMean = StillSum / FMath::Max<int64>(1, All);
	const double StillShare = double(StillBig) / FMath::Max<int64>(1, All);
	const double AwayShare = double(AwayBig) / FMath::Max<int64>(1, AwayN);
	const double NearShare = double(NearBig) / FMath::Max<int64>(1, NearN);
	const double HoleShare = double(HoleBig) / FMath::Max<int64>(1, All);
	UE_LOG(LogDeadIron, Log, TEXT("ground: still mean %.2f, still >40 %.3f%%; away from ruts patch vs hidden >40 %.3f%% of %lld px; near ruts >24 %.1f%% of %lld px; hole open vs shut >40 %.1f%%"),
		StillMean, 100 * StillShare, 100 * AwayShare, AwayN, 100 * NearShare, NearN, 100 * HoleShare);
	if (StillMean < 2.0 && StillShare < 0.002)
		Pass(TEXT("ground:still"));
	else
		Fail(TEXT("ground:still"), FString::Printf(TEXT("two frames of a still view differ (mean %.2f, %.3f%% of pixels by more than 40): flicker or z-fighting"), StillMean, 100 * StillShare));
	if (AwayShare < 0.01)
		Pass(TEXT("ground:patch"));
	else
		Fail(TEXT("ground:patch"), FString::Printf(TEXT("away from the ruts the patch changes the picture (%.2f%% of pixels by more than 40): it is not lying on the base ground"), 100 * AwayShare));
	if (NearShare > 0.02)
		Pass(TEXT("ground:ruts"));
	else
		Fail(TEXT("ground:ruts"), FString::Printf(TEXT("the ruts hardly show (%.2f%% of the pixels round them changed)"), 100 * NearShare));
	UE_LOG(LogDeadIron, Log, TEXT("ground:hole %s"), HoleShare > 0.02 ? TEXT("the base ground drops when the hole is open") : TEXT("opening the hole changes nothing: the terrain's material does not drop out of the patch's way"));
}

void ADIGroundLookTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	if (Lens) Lens->CaptureScene();
	Age += DeltaSeconds;
	StepAge += DeltaSeconds;
	if (Age > 240.0)
	{
		Fail(TEXT("ground"), FString::Printf(TEXT("not done in 240 s (at %s)"), Steps.Num() ? *Steps[0].Name : TEXT("the end")));
		Finish();
		return;
	}
	if (Steps.Num() == 0) return;
	TFunction<bool(float)> Do = Steps[0].Do;
	if (Do(DeltaSeconds) && Steps.Num())
	{
		Steps.RemoveAt(0);
		StepAge = 0.0;
	}
}
