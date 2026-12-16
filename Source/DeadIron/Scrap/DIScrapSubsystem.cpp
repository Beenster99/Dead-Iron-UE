#include "Scrap/DIScrapSubsystem.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Scrap/DIScrapHands.h"
#include "Scrap/DIScrapSkip.h"
#include "Scrap/DIScrapTest.h"

const FName UDIScrapSubsystem::SpotTag(TEXT("DIScrapSkip"));

UDIScrapSubsystem* UDIScrapSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIScrapSubsystem>() : nullptr;
}

bool UDIScrapSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDIScrapSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIScrapSubsystem, STATGROUP_Tickables); }

void UDIScrapSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	ADIScrapSkip::Tune();
	if (InWorld.GetNetMode() == NM_Client) return;
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { Arrived.Add(A); }));
	for (TActorIterator<ADICharacter> It(&InWorld); It; ++It) Arrived.Add(*It);
	FindSpot(InWorld);
	ADIScrapTest::StartIfAsked(&InWorld);
}

void UDIScrapSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
	Super::Deinitialize();
}

void UDIScrapSubsystem::Tick(float)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client) return;
	const double Now = W->GetTimeSeconds();
	if (!Made.IsValid() && Now - LookedAt > 2.0)
	{
		LookedAt = Now;
		FindSpot(*W);
	}
	if (Arrived.Num() == 0) return;
	TArray<TWeakObjectPtr<AActor>> Got = MoveTemp(Arrived);
	Arrived.Reset();
	for (const TWeakObjectPtr<AActor>& A : Got)
	{
		ADICharacter* P = Cast<ADICharacter>(A.Get());
		if (!P || P->FindComponentByClass<UDIScrapHands>()) continue;
		UDIScrapHands* H = NewObject<UDIScrapHands>(P, TEXT("ScrapHands"));
		P->AddInstanceComponent(H);
		H->RegisterComponent();
	}
}

void UDIScrapSubsystem::FindSpot(UWorld& W)
{
	if (Made.IsValid()) return;
	if (ADIScrapSkip* Have = ADIScrapSkip::Find(&W))
	{
		Made = Have;
		return;
	}
	for (TActorIterator<AActor> It(&W); It; ++It)
	{
		AActor* A = *It;
		if (!A || !A->ActorHasTag(SpotTag) || A->IsA<ADIScrapSkip>()) continue;
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ADIScrapSkip* S = W.SpawnActor<ADIScrapSkip>(ADIScrapSkip::StaticClass(), A->GetActorTransform(), P);
		if (!S) return;
		S->HostSetHome(A->GetActorTransform());
		Made = S;
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] scrap: the skip stood at %s (yaw %.0f)"), *S->GetActorLocation().ToCompactString(), S->GetActorRotation().Yaw);
		return;
	}
}
