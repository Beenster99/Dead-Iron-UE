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

class APlayerController;
class UGroundSyncComponent;
class UMaterialInstanceDynamic;
class UTexture;

/** Sim frame (m; x, z across, y up) to Unreal (cm; X, Y across, Z up), and back. Unreal's +Y is Dead Iron's +z (south). */
namespace DIGround
{
// Shared centre for the rut, puddle and wet-track windows across truck camera cuts.
FVector SurfaceCentre(const APlayerController& PC);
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
	/**
	 * The level's ways as years of traffic wore them (Sim/Map/WornWays.h, Docs/Ground.md "Worn ways"), on every
	 * machine, before play: the dig map starts their ground worn. Null for none (a level with no ways).
	 */
	void SetWorn(TSharedPtr<const DeadIronSim::IWornGround> InWorn);
	/** Whether a level has set its own survey (its terrain then carries MF_GroundPatchHole). Until then the rut patch is not drawn. */
	bool HasLevelSurvey() const { return bLevelSurvey; }

	/** Whether this machine holds the real map (alone or hosting). */
	bool IsHost() const;

	/** A new game: the ground as surveyed again, on every machine (the next delta carries the epoch). */
	void NewGame();

	// Host: the connections it sends to.
	void AddListener(UGroundSyncComponent* Sync);
	void RemoveListener(UGroundSyncComponent* Sync);
	TArray<TArray<uint8>> EncodeSnapshot() const;

	/**
	 * The mud look on the base ground (Docs/Ground.md, "The mud look"): a ground material made with
	 * MF_GroundRuts reads the rut picture from texture parameter "RutTex". Hand its dynamic instance
	 * here (the map's terrain does, for each MID it makes); the picture is set on it now and whenever
	 * it is made again. Safe to call before the rut patch exists.
	 */
	void AddGroundMaterial(UMaterialInstanceDynamic* Material);
	/** The rut picture (ARutPatch's change texture), or null before it is made or on a dedicated server. */
	UTexture* RutTexture() const { return RutTex.Get(); }
	void SetRutTexture(UTexture* Tex);
	/** The wet tyre tracks' picture (UDIWetSubsystem, Docs/Wet.md): set as "WetTex" on the same materials. */
	void SetWetTexture(UTexture* Tex);

	// Client: what arrives from the host. Return false when the copy needs the whole map again.
	bool ReceiveSnapshot(const TArray<uint8>& Bytes);
	bool ReceiveDelta(const TArray<uint8>& Bytes);

private:
	// The game's map keeps worked ground and deep mud (Docs/Ground.md), on every machine alike.
	static DeadIronSim::FDigConfig GameDigConfig()
	{
		DeadIronSim::FDigConfig C;
		C.bWork = true;
		C.bDeep = true;
		C.MaxSteps = 600; // 1.2 m
		return C;
	}
	// Deep mud slumping (host): a few unsettled tiles every SlumpEvery seconds, so a berm sags as you watch.
	double SlumpClock = 0.0;
	DeadIronSim::FDigMap DigMap{GameDigConfig()};
	// Worked ground settling in dry weather (host): steps owed, sent a few at a time.
	double SettleOwed = 0.0;
	double SettleClock = -1.0;
	void SettleWorkedGround();
	/** Host: the worn ways' wear level follows the ground's wetness (wetter, the ridges slump: less bumpy). */
	void WearWornGround();
	TSharedPtr<const DeadIronSim::IWornGround> WornPtr;
	TUniquePtr<DeadIronSim::FDigReceiver> Receiver;
	TSharedPtr<DeadIronSim::IGroundSurvey> SurveyPtr;
	bool bLevelSurvey = false;
	TArray<TWeakObjectPtr<UGroundSyncComponent>> Listeners;
	double SendClock = 0.0;
	TWeakObjectPtr<UTexture> RutTex;
	TWeakObjectPtr<UTexture> WetTex;
	TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> GroundMaterials;
};
