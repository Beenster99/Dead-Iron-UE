#include "Ping/DIPing.h"

#include "Camera/PlayerCameraManager.h"
#include "CanvasItem.h"
#include "Components/AudioComponent.h"
#include "DeadIron.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DIPlayerState.h"
#include "Game/DISoundBank.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Recovery/DIRecoverySound.h"
#include "TimerManager.h"

ADIPing::ADIPing()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("At"));
	InitialLifeSpan = LifeSeconds;
}

void ADIPing::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIPing, Who);
	DOREPLIFETIME(ADIPing, Colour);
	DOREPLIFETIME(ADIPing, ByPlayer);
}

void ADIPing::BeginPlay()
{
	Super::BeginPlay();
	SetLifeSpan(LifeSeconds);
	if (GetNetMode() != NM_DedicatedServer) Chirp();
}

void ADIPing::Chirp()
{
	// Two quick high notes at the spot (heard by everyone near enough), as a radio's call tone: the soundscape's
	// recording (Game/DISoundBank "ping"), the computed notes only if it isn't imported.
	if (DISoundBank::Play(this, TEXT("ping"), GetActorLocation())) return;
	const UDIRecoverySound::FThump T[] = {{1650.f, 0.35f, 0.06f}, {2200.f, 0.3f, 0.09f}};
	float Seconds = 0.f;
	UDIRecoverySound* S = UDIRecoverySound::NewBurst(this, MakeArrayView(T, 2), Seconds);
	if (UAudioComponent* C = UGameplayStatics::SpawnSoundAtLocation(this, S, GetActorLocation(), FRotator::ZeroRotator, 1.f, 1.f, 0.f, UDIRecoverySound::Outdoors(), nullptr, true))
	{
		TWeakObjectPtr<UAudioComponent> Weak(C);
		FTimerHandle Hd;
		GetWorldTimerManager().SetTimer(Hd, FTimerDelegate::CreateWeakLambda(this, [Weak]() {
			if (Weak.IsValid()) Weak->Stop();
		}), Seconds + 0.1f, false);
	}
}

bool ADIPing::LookedAt(const APlayerController* PC, FVector& Out)
{
	if (!PC || !PC->PlayerCameraManager) return false;
	const FVector From = PC->PlayerCameraManager->GetCameraLocation();
	const FVector Dir = PC->PlayerCameraManager->GetCameraRotation().Vector();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIPing), true);
	if (const APawn* P = PC->GetPawn()) Q.AddIgnoredActor(P);
	FHitResult Hit;
	if (!PC->GetWorld()->LineTraceSingleByChannel(Hit, From, From + Dir * MostCm, ECC_Visibility, Q)) return false;
	Out = Hit.ImpactPoint;
	return true;
}

ADIPing* ADIPing::HostPing(APlayerController* By, const FVector& At)
{
	UWorld* W = By ? By->GetWorld() : nullptr;
	if (!W || !By->HasAuthority()) return nullptr;
	APlayerState* PS = By->PlayerState;
	// (One each: the last goes.)
	for (TActorIterator<ADIPing> It(W); It; ++It)
		if (It->ByPlayer == PS) It->Destroy();
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADIPing* Ping = W->SpawnActor<ADIPing>(ADIPing::StaticClass(), At, FRotator::ZeroRotator, P);
	if (!Ping) return nullptr;
	Ping->ByPlayer = PS;
	Ping->Who = PS ? PS->GetPlayerName() : FString(TEXT("Ping"));
	if (const ADIPlayerState* DPS = Cast<ADIPlayerState>(PS)) Ping->Colour = DPS->GetColour();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] ping: %s at %s"), *Ping->Who, *At.ToString());
	return Ping;
}

void ADIPing::DrawAll(UCanvas* Canvas, const APlayerController* PC, UFont* Font)
{
	if (!Canvas || !PC || !PC->PlayerCameraManager) return;
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	const FVector Fwd = PC->PlayerCameraManager->GetCameraRotation().Vector();
	const float W = Canvas->ClipX, H = Canvas->ClipY, Edge = 40.f;
	for (TActorIterator<ADIPing> It(PC->GetWorld()); It; ++It)
	{
		const ADIPing* P = *It;
		const FVector At = P->GetActorLocation();
		const float Metres = float(FVector::Dist(Cam, At) / 100.0);
		// (Fading over its last two seconds.)
		const float Left = P->GetLifeSpan();
		const float Alpha = Left > 0.f ? FMath::Clamp(Left / 2.f, 0.f, 1.f) : 1.f;
		FVector2D S;
		const bool bAhead = FVector::DotProduct(At - Cam, Fwd) > 0.0;
		FVector Proj = Canvas->Project(At + FVector(0, 0, 40.f));
		S = FVector2D(Proj.X, Proj.Y);
		const bool bOn = bAhead && S.X >= Edge && S.X <= W - Edge && S.Y >= Edge && S.Y <= H - Edge;
		if (!bOn)
		{
			// Held at the screen's edge, the way it lies (behind: the side it is on, at the bottom).
			FVector2D D = S - FVector2D(W * 0.5f, H * 0.5f);
			if (!bAhead) D = -D;
			if (D.IsNearlyZero()) D = FVector2D(0.f, 1.f);
			const float Kx = (W * 0.5f - Edge) / FMath::Max(FMath::Abs(D.X), 1e-3f);
			const float Ky = (H * 0.5f - Edge) / FMath::Max(FMath::Abs(D.Y), 1e-3f);
			S = FVector2D(W * 0.5f, H * 0.5f) + D * FMath::Min(Kx, Ky);
		}
		FLinearColor C = P->Colour;
		C.A = Alpha;
		// A diamond over the spot, a dark edge round it so it shows on snow and sky.
		const float R = 11.f;
		const FVector2D Pts[4] = {S + FVector2D(0, -R), S + FVector2D(R, 0), S + FVector2D(0, R), S + FVector2D(-R, 0)};
		for (int32 K = 0; K < 4; ++K)
		{
			FCanvasLineItem Dark(Pts[K], Pts[(K + 1) % 4]);
			Dark.LineThickness = 5.f;
			Dark.SetColor(FLinearColor(0.f, 0.f, 0.f, 0.6f * Alpha));
			Canvas->DrawItem(Dark);
		}
		for (int32 K = 0; K < 4; ++K)
		{
			FCanvasLineItem Line(Pts[K], Pts[(K + 1) % 4]);
			Line.LineThickness = 2.5f;
			Line.SetColor(C);
			Canvas->DrawItem(Line);
		}
		const FString Text = FString::Printf(TEXT("%s  %.0f m"), *P->Who, Metres);
		FCanvasTextItem T(S + FVector2D(0.f, R + 4.f), FText::FromString(Text), Font, C);
		T.bCentreX = true;
		T.bOutlined = true;
		T.OutlineColor = FLinearColor(0.f, 0.f, 0.f, Alpha);
		Canvas->DrawItem(T);
	}
}
