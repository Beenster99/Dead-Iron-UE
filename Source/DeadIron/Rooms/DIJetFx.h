// One tool's jet drawn (Sim/Rooms Jet: grit streaks that ricochet into dust, paint droplets that
// stick with a little coloured mist, or the pressure washer's water jet and its mist cloud), on every machine that draws, never replicated: each machine throws
// its own from the replicated firing and aim (Rooms/DIRoomsSubsystem feeds it). Two instanced meshes,
// streaks and puffs, so two draw calls, with a pool sized to the jet's caps.
//
// Materials /Game/Rooms/M_JetStreak and M_JetPuff (Tools/rooms/ue_rooms.py): translucent, lit by the
// room, colour and opacity from each instance's custom data (0..2 colour, 3 opacity). Without them it
// isn't drawn (and says so once).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Rooms/Jet.h"
#include "DIJetFx.generated.h"

class UInstancedStaticMeshComponent;

struct FDIJetAim
{
	FVector Nozzle = FVector::ZeroVector, Dir = FVector::ForwardVector;
	bool bFiring = false, bGrit = true;
	// The pressure washer's water jet (Washer/, Docs/Washer.md): overrides bGrit.
	bool bWater = false;
	// The floor's height under the jet (cm), when known; else 1.35 m under the nozzle.
	double FloorZ = -1e9;
	bool bOil = false;   // the penetrating oil can's spray (over bGrit)
	FColor Colour = FColor(180, 160, 130);
	bool bHit = false;
	FVector At = FVector::ZeroVector, Normal = FVector::UpVector;
};

UCLASS(NotPlaceable, Transient)
class ADIJetFx : public AActor
{
	GENERATED_BODY()

public:
	ADIJetFx();
	virtual void BeginPlay() override;

	// One frame of it: from the subsystem's tick.
	void Feed(const FDIJetAim& A, float Dt);
	// Anything still in the air.
	bool Busy() const { return Sim && !Sim->Idle(); }
	// For the tests.
	int32 StreaksShown() const { return LastStreaks; }
	int32 PuffsShown() const { return LastPuffs; }
	// Drops or streaks in the air in its sim (drawn or not).
	int32 InAir() const { return Sim ? Sim->Streaks() : 0; }

private:
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Streaks;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Puffs;
	TUniquePtr<DeadIronRooms::Jet> Sim;
	DeadIronRooms::EJet Kind = DeadIronRooms::EJet::Grit;
	bool bDrawn = false;
	FColor Colour = FColor::White;
	TArray<FTransform> StreakXf, PuffXf;
	int32 LastStreaks = 0, LastPuffs = 0;
	void Remake(DeadIronRooms::EJet InKind);
};
