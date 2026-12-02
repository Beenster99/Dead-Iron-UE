#include "Kit/DIKitSubsystem.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Kit/DIKitTable.h"

namespace DIKitSubsystemDetail
{
FAutoConsoleCommandWithWorldAndArgs GiveCommand(TEXT("DI.Give"), TEXT("DI.Give <kind> [amount]: a thing of Data/Kit/items.json in your hands (a tool: in hand). Host only."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
		if (!World || World->GetNetMode() == NM_Client || Args.Num() < 1) return;
		APlayerController* PC = World->GetFirstPlayerController();
		APawn* P = PC ? PC->GetPawn() : nullptr;
		UDIKitComponent* K = UDIKitComponent::Of(P);
		if (!K) return;
		const FName Kind(*Args[0]);
		// A tool goes in your hand from the hot bar, as the help says (spawned and carried, it was held
		// as a thing, out of the light test's view: the tool shots measured the bench instead).
		if (DIKit::IsTool(Kind))
		{
			K->HostSetTool(Kind);
			return;
		}
		if (ADIKitItem* I = ADIKitItem::SpawnKind(World, Kind, P->GetActorTransform(), Args.Num() > 1 ? FCString::Atof(*Args[1]) : -1.f)) K->HostTake(I);
		else K->HostSetTool(Kind);
	}));
} // namespace DIKitSubsystemDetail

bool UDIKitSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDIKitSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIKitSubsystem, STATGROUP_Tickables); }

void UDIKitSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_Client) return;
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { Arrived.Add(A); }));
	for (TActorIterator<ADICharacter> It(&InWorld); It; ++It) Arrived.Add(*It);
}

void UDIKitSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
	Super::Deinitialize();
}

void UDIKitSubsystem::Tick(float)
{
	if (Arrived.Num() == 0) return;
	TArray<TWeakObjectPtr<AActor>> Now = MoveTemp(Arrived);
	Arrived.Reset();
	for (const TWeakObjectPtr<AActor>& A : Now)
	{
		ADICharacter* P = Cast<ADICharacter>(A.Get());
		if (!P || UDIKitComponent::Of(P)) continue;
		UDIKitComponent* K = NewObject<UDIKitComponent>(P, TEXT("Kit"));
		P->AddInstanceComponent(K);
		K->RegisterComponent();
	}
}
