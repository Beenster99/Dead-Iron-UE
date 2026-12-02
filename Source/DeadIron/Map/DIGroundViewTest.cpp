#include "Map/DIGroundViewTest.h"

#include "DeadIron.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "ImageUtils.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Map/DIEstate.h"
#include "MapBaker/DIBakedGround.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "Sim/Map/EstateGround.h"
#include "Sim/Map/GroundView.h"
#include "TextureResource.h"

namespace
{
constexpr int32 PicW = 320, PicH = 180;
constexpr float Fov = 90.f;
constexpr int32 Views = 8;
constexpr double Pitch = -6.0;
constexpr double EyeUpCm = 1800.0;   // over the shed's roof
constexpr double SettleS = 20.0;	 // after the map is ready: World Partition streams in round the player, textures load
} // namespace

ADIGroundViewTest::ADIGroundViewTest()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
}

bool ADIGroundViewTest::IsAsked() { return FParse::Param(FCommandLine::Get(), TEXT("DIGroundViewTest")); }

void ADIGroundViewTest::Quit()
{
	SetActorTickEnabled(false);
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

double ADIGroundViewTest::WetScale() const
{
	// The weather darkens grass and moor by up to 0.62 x where wet, three quarters of that on mixed ground
	// (Tools/map/ue_build_estate.py ground_look): what the base colour is divided by before it is judged.
	UMaterialParameterCollection* Mpc = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Weather/MPC_Weather.MPC_Weather"));
	if (!Mpc) return 1.0;
	const float Wet = FMath::Clamp(UKismetMaterialLibrary::GetScalarParameterValue(GetWorld(), Mpc, TEXT("Wetness")), 0.f, 1.f);
	return 1.0 - 0.38 * 0.75 * Wet;
}

bool ADIGroundViewTest::Look(int32 Index)
{
	const ADIEstate* Estate = ADIEstate::Find(this);
	const DeadIronSim::FEstateGround* G = Estate ? Estate->Ground() : nullptr;
	if (!G || !Lens) return false;
	const FRotator Rot(Pitch, 45.0 * Index, 0.0);
	Lens->SetWorldLocationAndRotation(Eye, Rot);
	TArray<FLinearColor> Depth, Colour;
	const FReadSurfaceDataFlags Raw(RCM_MinMax, CubeFace_MAX);
	// Each picture taken twice, the first thrown away: a view's first picture after the camera turns can leave
	// out ground the last heading saw hidden behind a hill (occlusion culling's one-frame lag: holes that are
	// no holes, 0.11.0 b19's Baked:135, where the sim drawing every chunk as the game builds it finds none).
	auto Take = [&](ESceneCaptureSource Source, UTextureRenderTarget2D* Target, TArray<FLinearColor>& Out) {
		Lens->CaptureSource = Source;
		Lens->TextureTarget = Target;
		Lens->CaptureScene();
		Lens->CaptureScene();
		FlushRenderingCommands();
		Target->GameThread_GetRenderTargetResource()->ReadLinearColorPixels(Out, Raw);
	};
	Take(ESceneCaptureSource::SCS_SceneDepth, DepthTarget, Depth);
	Take(ESceneCaptureSource::SCS_BaseColor, ColourTarget, Colour);
	const FString Step = FString::Printf(TEXT("groundview:%s:%d"), *MapName, int32(45 * Index));
	if (Depth.Num() != PicW * PicH || Colour.Num() != PicW * PicH)
	{
		UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: the capture read back %d and %d pixels, not %d"), *Step, Depth.Num(), Colour.Num(), PicW * PicH);
		++Failed;
		return true;
	}
	// Into the sim's frame (metres; x east, y up, z south = Unreal X, Z, Y).
	DeadIronSim::FGroundViewCamera Cam;
	auto Sim = [](const FVector& V, double Out[3]) {
		Out[0] = V.X;
		Out[1] = V.Z;
		Out[2] = V.Y;
	};
	Sim(Eye / 100.0, Cam.O);
	const FRotationMatrix M(Rot);
	Sim(M.GetUnitAxis(EAxis::X), Cam.F);
	Sim(M.GetUnitAxis(EAxis::Y), Cam.R);
	Sim(M.GetUnitAxis(EAxis::Z), Cam.U);
	Cam.TanHalfFov = FMath::Tan(FMath::DegreesToRadians(Fov * 0.5));
	Cam.W = PicW;
	Cam.H = PicH;
	TArray<float> DepthM, Rgb;
	DepthM.SetNumUninitialized(PicW * PicH);
	Rgb.SetNumUninitialized(PicW * PicH * 3);
	for (int32 P = 0; P < PicW * PicH; ++P)
	{
		DepthM[P] = Depth[P].R / 100.f;
		Rgb[P * 3] = Colour[P].R;
		Rgb[P * 3 + 1] = Colour[P].G;
		Rgb[P * 3 + 2] = Colour[P].B;
	}
	std::vector<uint8_t> Holes;
	const double Wet = WetScale();
	const DeadIronSim::FGroundViewResult R = DeadIronSim::JudgeGroundView(*G, Cam, DepthM.GetData(), Rgb.GetData(), 2, Wet, &Holes);
	UE_LOG(LogDeadIron, Display,
		TEXT("[DeadIron] groundview %s: %d of %d rays meet the ground, %d see through it (round sim %.0f, %.0f, the nearest %.0f m off), %d drawn on it; its colour %.3f %.3f %.3f (%.1f%% bright, wet scale %.2f), %d near black"),
		*Step, R.Valid, R.Rays, R.Holes, R.HoleAt[0], R.HoleAt[1], R.HoleNear, R.Ground, R.Mean[0], R.Mean[1], R.Mean[2], 100.0 * R.Lum(), Wet, R.Dark);
	// The picture: the base colour as seen, the holes magenta.
	TArray<FColor> Px;
	Px.SetNumUninitialized(PicW * PicH);
	for (int32 P = 0; P < PicW * PicH; ++P)
		Px[P] = Holes[size_t(P)] ? FColor(255, 0, 255) : FLinearColor(Colour[P].R, Colour[P].G, Colour[P].B, 1.f).ToFColor(true);
	TArray64<uint8> Png;
	FImageUtils::PNGCompressImageArray(PicW, PicH, TArrayView64<const FColor>(Px.GetData(), Px.Num()), Png);
	FFileHelper::SaveArrayToFile(Png, *(FPaths::ProjectSavedDir() / TEXT("GroundView") / FString::Printf(TEXT("%s_%03d.png"), *MapName, int32(45 * Index))));
	const std::string Why = R.Verdict(true);
	if (Why.empty())
	{
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *Step);
	}
	else
	{
		UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *Step, UTF8_TO_TCHAR(Why.c_str()));
		++Failed;
	}
	return true;
}

void ADIGroundViewTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (ReadyAt < 0)
	{
		const ADIEstate* Estate = ADIEstate::Find(this);
		const ADIBakedGround* Baked = ADIBakedGround::Find(this);
		const bool bReady = Estate && Estate->Ground() && PC && PC->GetPawn() && (!Baked || Baked->IsReady());
		if (bReady)
		{
			ReadyAt = Age;
			MapName = World->GetMapName();
			MapName.RemoveFromStart(World->StreamingLevelsPrefix);
			const FVector At = PC->GetPawn()->GetActorLocation();
			Eye = FVector(At.X, At.Y, Estate->GroundZ(At) + EyeUpCm);
			UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS groundview:ready %s after %.0f s; looking round from (%.0f, %.0f, %.0f) cm"), *MapName, Age, Eye.X, Eye.Y, Eye.Z);
		}
		else if (Age > 240.0)
		{
			UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED groundview:ready: the map wasn't ready after 240 s (estate %s, player %s, baked ground %s)"),
				Estate && Estate->Ground() ? TEXT("loaded") : TEXT("not loaded"), PC && PC->GetPawn() ? TEXT("there") : TEXT("missing"),
				Baked ? (Baked->IsReady() ? TEXT("ready") : TEXT("not ready")) : TEXT("none"));
			UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED groundview"));
			Quit();
		}
		return;
	}
	if (Age - ReadyAt < SettleS) return;
	if (!Lens)
	{
		DepthTarget = UKismetRenderingLibrary::CreateRenderTarget2D(this, PicW, PicH, RTF_RGBA32f);
		ColourTarget = UKismetRenderingLibrary::CreateRenderTarget2D(this, PicW, PicH, RTF_RGBA16f);
		Lens = NewObject<USceneCaptureComponent2D>(this);
		if (!DepthTarget || !ColourTarget || !Lens)
		{
			UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED groundview: no scene capture"));
			Quit();
			return;
		}
		SetRootComponent(Lens);
		Lens->FOVAngle = Fov;
		Lens->bCaptureEveryFrame = false;
		Lens->bCaptureOnMovement = false;
		// No rendering state kept between pictures: without it nothing is occlusion culled by what an earlier
		// picture saw (the depth and base colour need no history).
		Lens->bAlwaysPersistRenderingState = false;
		Lens->RegisterComponent();
		return;
	}
	if (View < Views)
	{
		if (!Look(View))
		{
			UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED groundview: no ground to judge against"));
			Quit();
			return;
		}
		++View;
		return;
	}
	if (Failed == 0)
	{
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS groundview"));
	}
	else
	{
		UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED groundview: %d of %d views"), Failed, Views);
	}
	Quit();
}
