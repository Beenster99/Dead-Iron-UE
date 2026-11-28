// The haze hanging in a room: grit dust in the blast room while you blast (it thickens and you have to
// stop and let it settle), overspray in the paint room (its fan keeps it thin). Drawn on every machine
// from that machine's own air (Rooms/DIRoomsSubsystem): six big soft puffs filling the room, one
// instanced mesh in M_JetPuff (Tools/rooms/ue_rooms.py), hidden while the air's clear.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIRoomHaze.generated.h"

class UInstancedStaticMeshComponent;

UCLASS(NotPlaceable, Transient)
class ADIRoomHaze : public AActor
{
	GENERATED_BODY()

public:
	ADIRoomHaze();
	virtual void BeginPlay() override;
	// The room's inside, in this actor's frame (cm).
	void SetBox(const FVector& Lo, const FVector& Hi);
	// How thick: dust and mist, 0 .. 1.
	void Show(float Dust, float Mist, bool bPaintRoom);

private:
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Puffs;
	FVector BoxLo = FVector(-200), BoxHi = FVector(200);
	float Shown = -1.f;
	void Place();
};
