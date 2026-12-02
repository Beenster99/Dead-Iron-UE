// What you see coming off the sandblaster and the guns, on every machine (it was the blast and paint rooms'
// until they went, 1 Dec 2026: blasting, priming and painting are done anywhere in the shed now). Every
// firing tool's jet is drawn (Jet/ADIJetFx: grit and its dust, paint droplets and their mist) from the
// replicated firing and colour (UDIWorkshopHands::FiringNow, JetColourNow) and the player's aim: the
// owner's own, the others' as their pawn's aim replicates. On the sprayer's machine the jet meets the
// job's own hit on the part; elsewhere a line trace finds where it lands (a part held up included).
//
// What comes off the part lands under it and piles up (the clip's grit and rust on the mat): spent grit
// with the rust it took off in a red-brown mound under a blast, a dusting of the colour under priming and
// painting (Sim/Jet/Pile). A fine speckle of 2 mm specks, flat on the floor: one disc a heap on one
// instanced mesh, opaque /Game/Rooms/M_JetPile,
// over a soft translucent film of the finest dust (M_JetDust, the same discs a little wider; Tools/jet/ue_jet.py), redrawn a few times a second while it changes; they settle and go a few minutes
// after the work stops. Every machine heaps its own from the jets it draws; never saved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Jet/Pile.h"
#include "DISprayFx.generated.h"

class ADIJetFx;
class UDIWorkshopHands;
class UInstancedStaticMeshComponent;

UCLASS()
class UDISprayFxSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDISprayFxSubsystem* Get(const UObject* WorldContext);

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// The jet drawn for a player's tool now (null: none), for the checks.
	ADIJetFx* JetOf(const UDIWorkshopHands* H) const;
	// Where a player's nozzle is and where it points (world): the owner's own aim, or the pawn's as replicated.
	static bool NozzleOf(const UDIWorkshopHands* H, FVector& OutNozzle, FVector& OutDir);
	// What has piled up under the work (cm^3, heaps), for the checks.
	double PiledNow() const { return Piles.Total(); }
	int32 HeapsNow() const { return int32(Piles.Heaps().size()); }
	int32 HeapsDrawn() const { return Drawn; }
	// For the checks: what has piled up so far swept away (to judge one piece of work's pile alone).
	void ClearPile() { Piles.Clear(); }
	// Every heap lies on the ground (the shed's floor or the yard, never in the air or on her): for the checks.
	bool PileOnGround(FString& OutWhy) const;
	// The furthest a heap lies across the ground from the nearest of the points (cm), for the checks
	// (every player's work: in co-op this machine heaps the others' grit too); 0 with none.
	double PileReach(const TArray<FVector>& From) const
	{
		double Most = 0.0;
		for (const DeadIronJet::Heap& H : Piles.Heaps())
		{
			double Near = 1e12;
			for (const FVector& P : From) Near = FMath::Min(Near, FVector2D(H.At.x - P.X, H.At.y - P.Y).Size());
			if (From.Num() > 0) Most = FMath::Max(Most, Near);
		}
		return Most;
	}
	// The world's static ground under At (within MaxFall), facing up: what dust settles on.
	bool GroundUnder(const FVector& At, double& OutZ) const;
	static constexpr double MaxFall = 400.0;

private:
	// Each firing tool's jet (the actors are the world's; these only find them again).
	TMap<TWeakObjectPtr<UDIWorkshopHands>, TWeakObjectPtr<ADIJetFx>> Jets;
	void FeedJets(float Dt);

	DeadIronJet::Pile Piles{1234567u};
	UPROPERTY()
	TObjectPtr<AActor> PileActor;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> PileMesh;
	// The soft film of fine dust under the specks (/Game/Rooms/M_JetDust).
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> DustMesh;
	bool bPileTried = false;
	float PileWait = 0.f;
	int32 Drawn = 0;
	void DrawPile(float Dt);
};
