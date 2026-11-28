// One player's line for the ground's memory (Docs/Ground.md, "Over the wire"). On each player
// controller; on the host it sends that player the map once and every delta after, through this one
// component's reliable client RPCs, so they arrive in order on one channel. The client asks for the
// map when it starts and again if its copy ever finds ops missing.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GroundSyncComponent.generated.h"

UCLASS(ClassGroup = (DeadIron))
class UGroundSyncComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGroundSyncComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Host: one delta to this player (only once they have asked for the map). */
	void SendDelta(const TArray<uint8>& Bytes);

	UFUNCTION(Server, Reliable)
	void ServerRequestGroundMap();

	UFUNCTION(Client, Reliable)
	void ClientGroundSnapshot(const TArray<uint8>& Chunk);

	UFUNCTION(Client, Reliable)
	void ClientGroundDelta(const TArray<uint8>& Delta);

private:
	/** Host: the map's chunks still to send this player. */
	TArray<TArray<uint8>> Pending;
	bool bListening = false;
	/** Client: when the map was last asked for (s, world time), so a bad copy doesn't ask every frame. */
	double LastAsked = -1000.0;
	void AskForMap();
	bool IsRemoteOnHost() const;
};
