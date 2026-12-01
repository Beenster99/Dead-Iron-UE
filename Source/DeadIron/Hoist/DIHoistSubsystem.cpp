#include "Hoist/DIHoistSubsystem.h"

#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Hoist/DIHoistHands.h"
#include "Hoist/DIOverheadHoist.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIHoistSub, Log, All);

UDIHoistSubsystem* UDIHoistSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIHoistSubsystem>() : nullptr;
}

bool UDIHoistSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDIHoistSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIHoistSubsystem, STATGROUP_Tickables); }

void UDIHoistSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_Client) return;
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { Arrived.Add(A); }));
	for (TActorIterator<ADICharacter> It(&InWorld); It; ++It) Arrived.Add(*It);
	StandHoists(InWorld);
}

void UDIHoistSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
	Super::Deinitialize();
}

void UDIHoistSubsystem::StandHoists(UWorld& World)
{
	// Each west end stop with the east one nearest it along a runway.
	// (And, for a travelling bridge, the two ends of its run, DIHoistBridgeSouth and DIHoistBridgeNorth:
	// where the west stop is with the bridge at each end of the shed.)
	TArray<AActor*> Wests, Easts, Ends;
	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		if (It->ActorHasTag(TEXT("DIHoistWest"))) Wests.Add(*It);
		if (It->ActorHasTag(TEXT("DIHoistEast"))) Easts.Add(*It);
		if (It->ActorHasTag(TEXT("DIHoistBridgeSouth")) || It->ActorHasTag(TEXT("DIHoistBridgeNorth"))) Ends.Add(*It);
	}
	for (TActorIterator<ADIOverheadHoist> It(&World); It; ++It)
		if (!It->IsCrane()) return;   // (a level saved with its own)
	for (AActor* W : Wests)
	{
		AActor* E = nullptr;
		double Best = 1e18;
		for (AActor* C : Easts)
		{
			const double D = FVector::DistSquared(C->GetActorLocation(), W->GetActorLocation());
			if (D < Best && FMath::Abs(C->GetActorLocation().Z - W->GetActorLocation().Z) < 20.0)
			{
				Best = D;
				E = C;
			}
		}
		if (!E) continue;
		const FVector A = W->GetActorLocation(), B = E->GetActorLocation();
		// The floor under the runway's middle.
		float Floor = float(A.Z) - 540.f;
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIHoistFloor), false);
		const FVector Mid = (A + B) * 0.5;
		if (World.LineTraceSingleByChannel(Hit, Mid - FVector(0, 0, 50), Mid - FVector(0, 0, 2000), ECC_WorldStatic, Q)) Floor = float(Hit.ImpactPoint.Z);
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ADIOverheadHoist* H = World.SpawnActor<ADIOverheadHoist>(ADIOverheadHoist::StaticClass(), A, FRotator::ZeroRotator, SP);
		if (!H) continue;
		// The bridge's run: each end marker within 15 m of this west stop, measured across the beam.
		const FVector Along = (B - A).GetSafeNormal2D();
		const FVector Across(-Along.Y, Along.X, 0.0);
		float Lo = 0.f, Hi = 0.f;
		for (const AActor* End : Ends)
		{
			const FVector D = End->GetActorLocation() - A;
			if (D.Size2D() > 1500.0 || FMath::Abs(FVector::DotProduct(D, Along)) > 50.0) continue;
			const float Off = float(FVector::DotProduct(D, Across));
			Lo = FMath::Min(Lo, Off);
			Hi = FMath::Max(Hi, Off);
		}
		H->HostSetup(A, B, Floor, Lo, Hi);
		UE_LOG(LogDIHoistSub, Display, TEXT("[DeadIron] hoist: on the runway from %s to %s (%.1f m), the floor %.0f cm under it; its bridge runs %.1f to %.1f m across it"),
			*A.ToCompactString(), *B.ToCompactString(), FVector::Dist2D(A, B) / 100.0, A.Z - Floor, Lo / 100.f, Hi / 100.f);
	}
}

void UDIHoistSubsystem::Tick(float)
{
	if (Arrived.Num() == 0) return;
	TArray<TWeakObjectPtr<AActor>> Now = MoveTemp(Arrived);
	Arrived.Reset();
	for (const TWeakObjectPtr<AActor>& A : Now)
	{
		ADICharacter* P = Cast<ADICharacter>(A.Get());
		if (!P || P->FindComponentByClass<UDIHoistHands>()) continue;
		UDIHoistHands* H = NewObject<UDIHoistHands>(P, TEXT("HoistHands"));
		P->AddInstanceComponent(H);
		H->RegisterComponent();
	}
}

TArray<ADIOverheadHoist*> UDIHoistSubsystem::Hoists() const
{
	TArray<ADIOverheadHoist*> Out;
	if (const UWorld* W = GetWorld())
		for (TActorIterator<ADIOverheadHoist> It(W); It; ++It)
			if (!It->IsCrane()) Out.Add(*It);   // (the shed's: a truck's crane is hers, VehicleUpgrades/DITruckCrane)
	return Out;
}
