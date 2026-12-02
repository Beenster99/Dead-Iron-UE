// One tool's jet drawn (Sim/Jet Jet: grit streaks that ricochet into dust, paint droplets that
// stick with a little coloured mist, or the pressure washer's water jet and its mist cloud), on every machine that draws, never replicated: each machine throws
// its own from the replicated firing and aim (Workshop/DISprayFx, Washer and Kit/DIOilSquirt feed it). Two instanced meshes,
// streaks and puffs, so two draw calls, with a pool sized to the jet's caps.
//
// The stream itself is a soft translucent cone (the clip's), one more draw call. Materials
// /Game/Rooms/M_JetStreak, M_JetPuff and M_JetCone (Tools/jet/ue_jet.py): translucent, lit by the
// shed, colour and opacity from each instance's custom data (0..2 colour, 3 opacity). Without them it
// isn't drawn (and says so once).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Jet/Jet.h"
#include "DIJetFx.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;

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
	// How strongly the stream's cone shows now (0 .. 1), for the tests.
	float StreamShown() const { return StreamOn; }
	// Drops or streaks in the air in its sim (drawn or not).
	int32 InAir() const { return Sim ? Sim->Streaks() : 0; }
	// Streaks that met the surface since the last ask (what comes off it piles up: Sim/Jet/Pile).
	int32 TakeNewHits();
	bool IsGrit() const { return Kind == DeadIronJet::EJet::Grit; }
	bool IsPaint() const { return Kind == DeadIronJet::EJet::Paint; }

private:
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Streaks;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Puffs;
	// The stream itself: a soft cone from the nozzle to what it meets (/Game/Rooms/M_JetCone).
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Stream;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> StreamMid;
	float StreamOn = 0.f;   // eases in and out, 0 .. 1
	TUniquePtr<DeadIronJet::Jet> Sim;
	DeadIronJet::EJet Kind = DeadIronJet::EJet::Grit;
	bool bDrawn = false;
	FColor Colour = FColor::White;
	TArray<FTransform> StreakXf, PuffXf;
	int32 LastStreaks = 0, LastPuffs = 0;
	long HitsTaken = 0;
	void Remake(DeadIronJet::EJet InKind);
	void DrawStream(const FDIJetAim& A, float Dt);
};
