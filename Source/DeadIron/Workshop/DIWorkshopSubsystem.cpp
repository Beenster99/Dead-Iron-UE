#include "Workshop/DIWorkshopSubsystem.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DIBlasterTest.h"
#include "Workshop/DIBoltTest.h"
#include "Workshop/DICraneTest.h"
#include "Workshop/DIPartCarryTest.h"
#include "Workshop/DIDieselTest.h"
#include "Workshop/DIPlugTest.h"
#include "Workshop/DITorqueTest.h"
#include "Workshop/DIEngineCrane.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopHands.h"

namespace DIWorkshopSubsystemDetail
{
FAutoConsoleCommandWithWorldAndArgs CraneCommand(TEXT("DI.Crane"), TEXT("DI.Crane: stands an engine crane 3 m in front of you. Host only."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) {
		if (!World || World->GetNetMode() == NM_Client) return;
		UDIWorkshopSubsystem* W = World->GetSubsystem<UDIWorkshopSubsystem>();
		APlayerController* PC = World->GetFirstPlayerController();
		const APawn* P = PC ? PC->GetPawn() : nullptr;
		if (!W || !P) return;
		const FRotator Yaw(0.f, P->GetActorRotation().Yaw, 0.f);
		W->SpawnCrane(P->GetActorLocation() + Yaw.Vector() * 300.f, Yaw.Yaw + 180.f);
	}));

FAutoConsoleCommandWithWorldAndArgs AgeCommand(TEXT("DI.TruckAge"),
	TEXT("DI.TruckAge <0..1>: how old the trucks that arrive from now are (0 sound, 1 a wreck: rust, bolt time). Host only."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
		if (!World || World->GetNetMode() == NM_Client || Args.Num() < 1) return;
		if (UDIWorkshopSubsystem* W = World->GetSubsystem<UDIWorkshopSubsystem>()) W->NewTruckAge = FMath::Clamp(FCString::Atof(*Args[0]), 0.f, 1.f);
	}));
} // namespace DIWorkshopSubsystemDetail

UDIWorkshopSubsystem* UDIWorkshopSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIWorkshopSubsystem>() : nullptr;
}

bool UDIWorkshopSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDIWorkshopSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIWorkshopSubsystem, STATGROUP_Tickables); }

void UDIWorkshopSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	ADIBlasterTest::StartIfAsked(&InWorld);   // (the guest's copy too)
	ADIBoltTest::StartIfAsked(&InWorld);      // (the guest's copy too)
	if (InWorld.GetNetMode() == NM_Client) return;
	ADICraneTest::StartIfAsked(&InWorld);
	ADIPartCarryTest::StartIfAsked(&InWorld);
	ADIPlugTest::StartIfAsked(&InWorld);
	ADIDieselTest::StartIfAsked(&InWorld);
	ADITorqueTest::StartIfAsked(&InWorld);
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { Arrived.Add(A); }));
	for (TActorIterator<AActor> It(&InWorld); It; ++It) Arrived.Add(*It);
}

void UDIWorkshopSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
	Super::Deinitialize();
}

void UDIWorkshopSubsystem::Tick(float)
{
	if (Arrived.Num() == 0) return;
	TArray<TWeakObjectPtr<AActor>> Now = MoveTemp(Arrived);
	Arrived.Reset();
	for (const TWeakObjectPtr<AActor>& A : Now)
		if (A.IsValid()) FitOut(A.Get());
}

void UDIWorkshopSubsystem::HostFitOutAged(AActor* A, float Age)
{
	const float Was = NewTruckAge;
	NewTruckAge = Age;
	FitOut(A);
	NewTruckAge = Was;
}

void UDIWorkshopSubsystem::FitOut(AActor* A)
{
	if (ADITruck* T = Cast<ADITruck>(A))
	{
		if (T->FindComponentByClass<UDITeardownComponent>()) return;
		UDITeardownComponent* C = NewObject<UDITeardownComponent>(T, TEXT("Teardown"));
		C->Age = NewTruckAge;
		T->AddInstanceComponent(C);
		C->RegisterComponent();
		// (No crane stood by the first truck any more: the yard starts empty, and the crane is ordered at
		// the shed's noticeboard when it's wanted, Shed/DIShedSubsystem. DI.Crane still stands one.)
	}
	else if (ADICharacter* P = Cast<ADICharacter>(A))
	{
		if (P->FindComponentByClass<UDIWorkshopHands>()) return;
		UDIWorkshopHands* H = NewObject<UDIWorkshopHands>(P, TEXT("WorkshopHands"));
		P->AddInstanceComponent(H);
		H->RegisterComponent();
	}
	else if (Cast<ADIEngineCrane>(A)) bCraneStood = true;
}

ADIEngineCrane* UDIWorkshopSubsystem::SpawnCrane(const FVector& At, float Yaw)
{
	UWorld* W = GetWorld();
	if (!W) return nullptr;
	// On the floor under the point.
	FVector Floor = At;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DICraneFloor), false);
	if (W->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 300), At - FVector(0, 0, 2000), ECC_WorldStatic, Q)) Floor = Hit.ImpactPoint;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	bCraneStood = true;
	return W->SpawnActor<ADIEngineCrane>(ADIEngineCrane::StaticClass(), Floor + FVector(0, 0, 1), FRotator(0.f, Yaw, 0.f), SP);
}

void UDIWorkshopSubsystem::Register(UDITeardownComponent* T) { Teardowns.AddUnique(T); }
void UDIWorkshopSubsystem::Unregister(UDITeardownComponent* T) { Teardowns.Remove(T); }
