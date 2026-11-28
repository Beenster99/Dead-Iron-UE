// The ground's memory of the wheels on every machine (Docs/Ground.md): the host's real dig map, or a
// client's copy kept in step through each player controller's UGroundSyncComponent. The trucks press
// into it on the host; the drawing (URutPatchComponent) reads it everywhere.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Ground/DigMap.h"
#include "Sim/Ground/DigWire.h"
#include "Sim/Ground/GroundSurvey.h"
#include "GroundMemorySubsystem.generated.h"

class UGroundSyncComponent;

/** Sim frame (m; x, z across, y up) to Unreal (cm; X, Y across, Z up), and back. Unreal's +Y is Dead Iron's +z (south). */
namespace DIGround
{
inline FVector ToUnreal(double X, double Y, double Z) { return FVector(X * 100.0, Z * 100.0, Y * 100.0); }
inline double SimX(const FVector& P) { return P.X / 100.0; }
inline double SimZ(const FVector& P) { return P.Y / 100.0; }
} // namespace DIGround

UCLASS()
class UGroundMemorySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UGroundMemorySubsystem* Get(const UObject* WorldContext);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	/** Puts the rut patch in a world that is drawn (not a dedicated server's). */
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The map: the host's own, or this client's copy. Game thread only. */
	DeadIronSim::FDigMap& Map() { return DigMap; }

	/** The surveyed ground the rut patch stands on. Flat (the yard's pad) until the map's terrain sets its own. */
	const DeadIronSim::IGroundSurvey& Survey() const { return *SurveyPtr; }
	void SetSurvey(TSharedPtr<DeadIronSim::IGroundSurvey> InSurvey);

	/** Whether this machine holds the real map (alone or hosting). */
	bool IsHost() const;

	/** A new game: the ground as surveyed again, on every machine (the next delta carries the epoch). */
	void NewGame();

	// Host: the connections it sends to.
	void AddListener(UGroundSyncComponent* Sync);
	void RemoveListener(UGroundSyncComponent* Sync);
	TArray<TArray<uint8>> EncodeSnapshot() const;

	// Client: what arrives from the host. Return false when the copy needs the whole map again.
	bool ReceiveSnapshot(const TArray<uint8>& Bytes);
	bool ReceiveDelta(const TArray<uint8>& Bytes);

private:
	DeadIronSim::FDigMap DigMap;
	TUniquePtr<DeadIronSim::FDigReceiver> Receiver;
	TSharedPtr<DeadIronSim::IGroundSurvey> SurveyPtr;
	TArray<TWeakObjectPtr<UGroundSyncComponent>> Listeners;
	double SendClock = 0.0;
};
