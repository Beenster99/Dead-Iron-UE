#include "Ground/GroundSyncComponent.h"

#include "Ground/GroundMemorySubsystem.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
// Chunks of a joiner's map sent a tick (16 KB each): a megabyte of ruts in about a second.
constexpr int32 ChunksPerTick = 4;
} // namespace

UGroundSyncComponent::UGroundSyncComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

bool UGroundSyncComponent::IsRemoteOnHost() const
{
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	return PC && PC->HasAuthority() && !PC->IsLocalController();
}

void UGroundSyncComponent::BeginPlay()
{
	Super::BeginPlay();
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	// A guest's own controller asks the host for the ground as it is.
	if (PC && PC->IsLocalController() && !PC->HasAuthority()) AskForMap();
}

void UGroundSyncComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UGroundMemorySubsystem* Ground = UGroundMemorySubsystem::Get(this)) Ground->RemoveListener(this);
	Super::EndPlay(Reason);
}

void UGroundSyncComponent::AskForMap()
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (Now - LastAsked < 1.0) return;
	LastAsked = Now;
	ServerRequestGroundMap();
}

void UGroundSyncComponent::ServerRequestGroundMap_Implementation()
{
	UGroundMemorySubsystem* Ground = UGroundMemorySubsystem::Get(this);
	if (!Ground || !IsRemoteOnHost()) return;
	Pending = Ground->EncodeSnapshot();
	Ground->AddListener(this);
	bListening = true;
	// The first chunk at once, so it leads every delta sent after it on this channel.
	ClientGroundSnapshot(Pending[0]);
	Pending.RemoveAt(0);
}

void UGroundSyncComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	for (int32 K = 0; K < ChunksPerTick && Pending.Num(); ++K)
	{
		ClientGroundSnapshot(Pending[0]);
		Pending.RemoveAt(0);
	}
}

void UGroundSyncComponent::SendDelta(const TArray<uint8>& Bytes)
{
	if (bListening && IsRemoteOnHost()) ClientGroundDelta(Bytes);
}

void UGroundSyncComponent::ClientGroundSnapshot_Implementation(const TArray<uint8>& Chunk)
{
	UGroundMemorySubsystem* Ground = UGroundMemorySubsystem::Get(this);
	if (Ground && !Ground->ReceiveSnapshot(Chunk)) AskForMap();
}

void UGroundSyncComponent::ClientGroundDelta_Implementation(const TArray<uint8>& Delta)
{
	UGroundMemorySubsystem* Ground = UGroundMemorySubsystem::Get(this);
	if (Ground && !Ground->ReceiveDelta(Delta)) AskForMap();
}
