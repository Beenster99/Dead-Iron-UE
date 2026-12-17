#include "Weather/DIDarkWatch.h"

#include "Camera/PlayerCameraManager.h"
#include "DeadIron.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "Map/DIEstate.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RHICommandList.h"
#include "RHIGPUReadback.h"
#include "Rendering/SlateRenderer.h"
#include "Slate/SlateViewportProvider.h"
#include "RenderingThread.h"
#include "Water/DIWaterBodies.h"
#include "WaterBodyActor.h"
#include "WaterZoneActor.h"
#include "Weather/DISky.h"
#include "Weather/DIWeather.h"
#include "Widgets/SWindow.h"

#include <atomic>

static TAutoConsoleVariable<int32> CVarDarkWatch(
	TEXT("di.DarkWatch"), 1,
	TEXT("1: watch for dark patches by day and, when one is caught, switch the suspects off one at a time and save pictures to ")
	TEXT("Saved/DarkPatches (Weather/DIDarkWatch.h). 0: off."));
static TAutoConsoleVariable<float> CVarDarkWatchShare(
	TEXT("di.DarkWatchShare"), 0.25f,
	TEXT("The share of pure black pixels in the middle of the picture, by day out under the sky, that counts as a dark patch."));

// The picture copied back from the card: asked for on the game thread, copied on the render thread as the
// game's window is about to be shown, measured on the render thread when the copy is ready.
struct FDIDarkShared
{
	enum : int32 { Idle = 0, Want = 1, Copying = 2, Done = 3 };
	std::atomic<int32> State{Idle};
	std::atomic<const void*> Window{nullptr};
	std::atomic<bool> bWantPic{false};
	// (render thread only until State is Done)
	TUniquePtr<FRHIGPUTextureReadback> Rb;
	EPixelFormat Format = PF_Unknown;
	int32 W = 0, H = 0;
	float Black = -1.f, LitTop = 0.f;
	TArray<FColor> Pic;
};

namespace
{
constexpr double LookEveryS = 1.5;
constexpr double SettleS = 1.2;      // a suspect switched off: for the upscaler's history and Lumen to follow
constexpr double ResultMostS = 5.0;  // no picture back (window hidden): give up this one
constexpr double CaughtGapS = 180.0;
constexpr int32 CaughtMost = 4;
constexpr int32 PicW = 960, PicH = 540;

// The steps: what each switches off.
struct FStep
{
	const TCHAR* Name;
	const TCHAR* Cvar;   // null: not a console variable (water, again)
	const TCHAR* Off;
};
const FStep Steps[] = {
	{TEXT("water"), nullptr, nullptr},
	{TEXT("volfog"), TEXT("r.VolumetricFog"), TEXT("0")},
	{TEXT("fog"), TEXT("ShowFlag.Fog"), TEXT("0")},
	{TEXT("lumen"), TEXT("r.Lumen.DiffuseIndirect.Allow"), TEXT("0")},
	{TEXT("vsm"), TEXT("r.Shadow.Virtual.Enable"), TEXT("0")},
	{TEXT("aa"), TEXT("r.AntiAliasingMethod"), TEXT("0")},
	{TEXT("again"), nullptr, nullptr},
};
constexpr int32 StepCount = UE_ARRAY_COUNT(Steps);

// One pixel of the copied picture, 0..1 (HDR clamped).
bool PixelAt(const uint8* Src, int32 Pitch, EPixelFormat F, int32 X, int32 Y, float& R, float& G, float& B)
{
	switch (F)
	{
	case PF_B8G8R8A8:
	{
		const uint8* P = Src + (size_t(Y) * Pitch + X) * 4;
		B = P[0] / 255.f, G = P[1] / 255.f, R = P[2] / 255.f;
		return true;
	}
	case PF_R8G8B8A8:
	{
		const uint8* P = Src + (size_t(Y) * Pitch + X) * 4;
		R = P[0] / 255.f, G = P[1] / 255.f, B = P[2] / 255.f;
		return true;
	}
	case PF_A2B10G10R10:
	{
		uint32 V;
		FMemory::Memcpy(&V, Src + (size_t(Y) * Pitch + X) * 4, 4);
		R = (V & 1023u) / 1023.f, G = ((V >> 10) & 1023u) / 1023.f, B = ((V >> 20) & 1023u) / 1023.f;
		return true;
	}
	case PF_FloatRGBA:
	{
		const FFloat16* P = reinterpret_cast<const FFloat16*>(Src + (size_t(Y) * Pitch + X) * 8);
		R = FMath::Clamp(P[0].GetFloat(), 0.f, 1.f), G = FMath::Clamp(P[1].GetFloat(), 0.f, 1.f), B = FMath::Clamp(P[2].GetFloat(), 0.f, 1.f);
		return true;
	}
	default:
		return false;
	}
}

// The share of pure black in the middle band (the sky above and the HUD's dials below left out), the share lit
// at the top, and if asked a small copy for the log's pictures.
void Measure(FDIDarkShared& S, const uint8* Src, int32 Pitch)
{
	float R, G, B;
	if (!PixelAt(Src, Pitch, S.Format, 0, 0, R, G, B))
	{
		S.Black = -1.f;
		return;
	}
	constexpr int32 Cols = 192, Rows = 64;
	int32 Black = 0, Seen = 0;
	for (int32 J = 0; J < Rows; ++J)
	{
		const int32 Y = FMath::Clamp(int32(S.H * (0.22f + 0.58f * (J + 0.5f) / Rows)), 0, S.H - 1);
		for (int32 I = 0; I < Cols; ++I)
		{
			const int32 X = FMath::Clamp(int32(S.W * (I + 0.5f) / Cols), 0, S.W - 1);
			PixelAt(Src, Pitch, S.Format, X, Y, R, G, B);
			++Seen;
			if (FMath::Max3(R, G, B) <= 1.5f / 255.f) ++Black;
		}
	}
	S.Black = Seen ? float(Black) / Seen : 0.f;
	int32 Lit = 0, Top = 0;
	for (int32 J = 0; J < 16; ++J)
	{
		const int32 Y = FMath::Clamp(int32(S.H * (0.02f + 0.16f * (J + 0.5f) / 16)), 0, S.H - 1);
		for (int32 I = 0; I < Cols; ++I)
		{
			const int32 X = FMath::Clamp(int32(S.W * (I + 0.5f) / Cols), 0, S.W - 1);
			PixelAt(Src, Pitch, S.Format, X, Y, R, G, B);
			++Top;
			if (FMath::Max3(R, G, B) >= 0.12f) ++Lit;
		}
	}
	S.LitTop = Top ? float(Lit) / Top : 0.f;
	S.Pic.Reset();
	if (S.bWantPic.load())
	{
		S.Pic.SetNumUninitialized(PicW * PicH);
		for (int32 Y = 0; Y < PicH; ++Y)
			for (int32 X = 0; X < PicW; ++X)
			{
				PixelAt(Src, Pitch, S.Format, FMath::Min(X * S.W / PicW, S.W - 1), FMath::Min(Y * S.H / PicH, S.H - 1), R, G, B);
				S.Pic[Y * PicW + X] = FColor(uint8(R * 255.f + 0.5f), uint8(G * 255.f + 0.5f), uint8(B * 255.f + 0.5f), 255);
			}
	}
}
} // namespace

bool UDIDarkWatch::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDIDarkWatch::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIDarkWatch, STATGROUP_Tickables); }

void UDIDarkWatch::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_DedicatedServer || IsRunningDedicatedServer() || !FSlateApplication::IsInitialized()) return;
	FSlateRenderer* Renderer = FSlateApplication::Get().GetRenderer();
	if (!Renderer) return;
	Shared = MakeShared<FDIDarkShared, ESPMode::ThreadSafe>();
	TSharedPtr<FDIDarkShared, ESPMode::ThreadSafe> S = Shared;
	// (render thread) The game's window about to be shown: copy it back if a look was asked for.
	Hook = Renderer->OnBackBufferReadyToPresent().AddLambda([S](SWindow& Window, ISlateViewportProvider& Provider) {
		// (5.8: the window's provider, not the back buffer itself)
		FRHITexture* BackBuffer = Provider.GetBackBufferResource();
		if (S->State.load() != FDIDarkShared::Want || &Window != S->Window.load() || !BackBuffer) return;
		if (!S->Rb) S->Rb = MakeUnique<FRHIGPUTextureReadback>(TEXT("DIDarkWatch"));
		S->Format = BackBuffer->GetFormat();
		S->W = BackBuffer->GetDesc().Extent.X;
		S->H = BackBuffer->GetDesc().Extent.Y;
		S->Rb->EnqueueCopy(FRHICommandListExecutor::GetImmediateCommandList(), BackBuffer);
		S->State.store(FDIDarkShared::Copying);
	});
}

void UDIDarkWatch::Unhook()
{
	if (Hook.IsValid() && FSlateApplication::IsInitialized())
		if (FSlateRenderer* Renderer = FSlateApplication::Get().GetRenderer()) Renderer->OnBackBufferReadyToPresent().Remove(Hook);
	Hook.Reset();
}

void UDIDarkWatch::Deinitialize()
{
	if (Phase != EPhase::Watch && Step >= 0 && Step < StepCount) ApplyStep(Step, true);
	Unhook();
	Shared.Reset();
	Super::Deinitialize();
}

bool UDIDarkWatch::CanWatch() const
{
	if (!Shared || CVarDarkWatch.GetValueOnGameThread() == 0 || Caught >= CaughtMost || Clock - LastCaught < CaughtGapS || Clock < 45.0) return false;
	const UWorld* W = GetWorld();
	if (!W || W->IsPaused() || !GEngine || !GEngine->GameViewport) return false;
	const ADIWeather* Wx = ADIWeather::Get(this);
	const ADISky* Sky = Wx ? Wx->GetSky() : nullptr;
	// (By day, out under the sky: a night, the shed or a cab's shade is meant to be dark.)
	return Sky && Sky->DayLightShown() >= 0.7f && Sky->OpenShown() >= 0.6f;
}

void UDIDarkWatch::AskPicture(bool bWithPicture)
{
	if (!Shared || !GEngine || !GEngine->GameViewport) return;
	TSharedPtr<SWindow> Win = GEngine->GameViewport->GetWindow();
	Shared->Window.store(Win.Get());
	Shared->bWantPic.store(bWithPicture);
	Shared->State.store(FDIDarkShared::Want);
	bAsked = true;
	PhaseAt = Clock;
}

bool UDIDarkWatch::TakeResult(float& OutBlack, float& OutLitTop, TArray<FColor>* OutPic)
{
	if (!Shared) return false;
	const int32 State = Shared->State.load();
	if (State == FDIDarkShared::Copying)
	{
		TSharedPtr<FDIDarkShared, ESPMode::ThreadSafe> S = Shared;
		ENQUEUE_RENDER_COMMAND(DIDarkWatchPoll)([S](FRHICommandListImmediate&) {
			if (S->State.load() != FDIDarkShared::Copying || !S->Rb || !S->Rb->IsReady()) return;
			int32 Pitch = 0;
			const uint8* Src = static_cast<const uint8*>(S->Rb->Lock(Pitch));
			if (Src) Measure(*S, Src, Pitch);
			else S->Black = -1.f;
			S->Rb->Unlock();
			S->State.store(FDIDarkShared::Done);
		});
		return false;
	}
	if (State != FDIDarkShared::Done) return false;
	OutBlack = Shared->Black;
	OutLitTop = Shared->LitTop;
	if (OutPic) *OutPic = MoveTemp(Shared->Pic);
	Shared->State.store(FDIDarkShared::Idle);
	bAsked = false;
	return true;
}

void UDIDarkWatch::LogCaught()
{
	const UWorld* W = GetWorld();
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	FVector Cam = FVector::ZeroVector;
	FRotator Rot = FRotator::ZeroRotator;
	if (PC && PC->PlayerCameraManager)
	{
		Cam = PC->PlayerCameraManager->GetCameraLocation();
		Rot = PC->PlayerCameraManager->GetCameraRotation();
	}
	const ADIWeather* Wx = ADIWeather::Get(this);
	const ADISky* Sky = Wx ? Wx->GetSky() : nullptr;
	UE_LOG(LogDeadIron, Warning, TEXT("DI DARK caught #%d: black %.2f of the picture's middle; camera at %.1f, %.1f m (sim x, z), %.1f m up, looking yaw %.0f pitch %.0f; pictures in %s"),
		Caught + 1, BlackAsCaught, Cam.X / 100.0, Cam.Y / 100.0, Cam.Z / 100.0, Rot.Yaw, Rot.Pitch, *Folder);
	if (Sky)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("DI DARK sky: %s"), *Sky->Describe());
	}
	// The ground and any drawn water down the view: a sheet of water over the land shows here.
	const ADIEstate* Estate = ADIEstate::Find(this);
	const ADIWaterBodies* Water = ADIWaterBodies::Find(this);
	FVector Fwd = Rot.Vector();
	Fwd.Z = 0;
	Fwd = Fwd.GetSafeNormal();
	for (const double M : {0.0, 10.0, 30.0, 60.0, 120.0, 250.0, 500.0})
	{
		const FVector At = Cam + Fwd * (M * 100.0);
		const double Ground = Estate ? Estate->GroundZ(At) / 100.0 : 0.0;
		double Surf = 0;
		FString Body;
		const bool bWater = Water && Water->DrawnSurface(At, Surf, &Body);
		UE_LOG(LogDeadIron, Warning, TEXT("DI DARK view %3.0f m: ground %.2f m%s"), M, Ground,
			bWater ? *FString::Printf(TEXT(", water drawn at %.2f m (%+.2f) by %s"), Surf / 100.0, Surf / 100.0 - Ground, *Body) : TEXT(", no water"));
	}
}

void UDIDarkWatch::ApplyStep(int32 Index, bool bOn)
{
	const FStep& S = Steps[Index];
	if (!S.Cvar)
	{
		if (FCString::Strcmp(S.Name, TEXT("water")) != 0) return;
		if (!bOn)
		{
			HiddenWater.Reset();
			if (UWorld* W = GetWorld())
			{
				for (TActorIterator<AWaterBody> It(W); It; ++It)
					if (!It->IsHidden()) It->SetActorHiddenInGame(true), HiddenWater.Add(*It);
				for (TActorIterator<AWaterZone> It(W); It; ++It)
					if (!It->IsHidden()) It->SetActorHiddenInGame(true), HiddenWater.Add(*It);
			}
		}
		else
		{
			for (const TWeakObjectPtr<AActor>& A : HiddenWater)
				if (A.IsValid()) A->SetActorHiddenInGame(false);
			HiddenWater.Reset();
		}
		return;
	}
	IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(S.Cvar);
	if (!V)
	{
		if (!bOn)
		{
			UE_LOG(LogDeadIron, Warning, TEXT("DI DARK %s: no console variable %s here"), S.Name, S.Cvar);
		}
		return;
	}
	// (At the setting's own priority, so the graphics settings still rule it afterwards.)
	if (!bOn)
	{
		SavedCvars.SetNum(StepCount);
		SavedCvars[Index] = V->GetString();
		V->SetWithCurrentPriority(S.Off);
	}
	else if (SavedCvars.IsValidIndex(Index))
		V->SetWithCurrentPriority(*SavedCvars[Index]);
}

void UDIDarkWatch::SavePicture(int32 Index, const TArray<FColor>& Pic) const
{
	if (Pic.Num() != PicW * PicH) return;
	TArray64<uint8> Png;
	FImageUtils::PNGCompressImageArray(PicW, PicH, TArrayView64<const FColor>(Pic.GetData(), Pic.Num()), Png);
	const FString Name = Index < 0 ? TEXT("0_seen") : FString::Printf(TEXT("%d_%s"), Index + 1, Steps[Index].Name);
	FFileHelper::SaveArrayToFile(Png, *(Folder / Name + TEXT(".png")));
}

void UDIDarkWatch::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Clock += DeltaTime;
	if (!Shared) return;
	float Black = 0, LitTop = 0;
	TArray<FColor> Pic;

	// A picture asked for that never came back (the window minimised): drop it, put any suspect back.
	if (bAsked && Clock - PhaseAt > ResultMostS && Shared->State.load() != FDIDarkShared::Copying)
	{
		Shared->State.store(FDIDarkShared::Idle);
		bAsked = false;
		if (Phase != EPhase::Watch)
		{
			if (Step >= 0) ApplyStep(Step, true);
			UE_LOG(LogDeadIron, Warning, TEXT("DI DARK: no picture back, stopped at step %d"), Step);
			Phase = EPhase::Watch, Step = -1, LastCaught = Clock, ++Caught;
		}
		return;
	}

	switch (Phase)
	{
	case EPhase::Watch:
		if (!bAsked)
		{
			if (Clock >= NextLook && CanWatch())
			{
				NextLook = Clock + LookEveryS;
				AskPicture(false);
			}
			return;
		}
		if (!TakeResult(Black, LitTop, nullptr)) return;
		if (Black < 0) return;   // (a picture format it can't read)
		if (Black >= CVarDarkWatchShare.GetValueOnGameThread() && LitTop >= 0.2f) ++DarkRuns;
		else DarkRuns = 0;
		if (DarkRuns >= 2 && CanWatch())
		{
			BlackAsCaught = Black;
			Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DarkPatches") / FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")));
			LogCaught();
			Step = -1;
			Phase = EPhase::Measure;
			AskPicture(true);
		}
		return;
	case EPhase::Settle:
		if (Clock - PhaseAt >= SettleS)
		{
			Phase = EPhase::Measure;
			AskPicture(true);
		}
		return;
	case EPhase::Measure:
		if (!TakeResult(Black, LitTop, &Pic)) return;
		SavePicture(Step, Pic);
		if (Step < 0)
		{
			UE_LOG(LogDeadIron, Warning, TEXT("DI DARK seen: black %.2f, top lit %.2f"), Black, LitTop);
		}
		else
		{
			const bool bCleared = Black >= 0 && Black < 0.3f * BlackAsCaught;
			if (Steps[Step].Cvar || Step == 0)
			{
				UE_LOG(LogDeadIron, Warning, TEXT("DI DARK %s off: black %.2f -> %.2f%s"), Steps[Step].Name, BlackAsCaught, Black, bCleared ? TEXT("  <-- clears it") : TEXT(""));
			}
			else
			{
				UE_LOG(LogDeadIron, Warning, TEXT("DI DARK all back on: black %.2f -> %.2f%s"), BlackAsCaught, Black,
					bCleared ? TEXT("  (gone by itself: it came and went while the steps ran)") : TEXT("  (still there)"));
			}
			ApplyStep(Step, true);
		}
		if (++Step < StepCount)
		{
			ApplyStep(Step, false);
			Phase = EPhase::Settle;
			PhaseAt = Clock;
			return;
		}
		UE_LOG(LogDeadIron, Warning, TEXT("DI DARK done (#%d): pictures in %s"), Caught + 1, *Folder);
		++Caught;
		LastCaught = Clock;
		DarkRuns = 0;
		Step = -1;
		Phase = EPhase::Watch;
		return;
	}
}
