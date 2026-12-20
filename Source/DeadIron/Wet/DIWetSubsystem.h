// WATER LEAVES ITS MARK, AND WATER CHANGES (Docs/Wet.md). One per game world, on every machine.
//
// Host:
//   - steps the spate (Sim/Wet/Spate.h) from the weather's rain, game hour by game hour, and each
//     truck's marks (Sim/Wet/BodyWet.h) from the water at her wheels (the water query, Sim/Water), the
//     puddles in the ruts, the rain and a roof over her, and her wheels' slip in soft ground;
//   - puts the few bytes that come of it on ADIWetState, which every machine gets.
// Every machine:
//   - sets each burn's flood in the water query (UDIWaterSubsystem, SetStreamFlood) from the two
//     classes' floods, so the truck sim, the drawn water and the fords all agree;
//   - works out each ford's danger (Sim/Wet/FordDanger.h) and says when it changes (OnFordChanged);
//   - draws each truck's marks through her part meshes' custom primitive data 10-24 (Tools/wet);
//   - keeps its own wet tyre tracks (Sim/Wet/WetTracks.h) in a small texture the ground's materials read,
//     and tells the ground's materials how full the ruts are (MPC_Ground "Puddles").
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tasks/Task.h"
#include "Sim/Wet/PuddleWater.h"
#include "Sim/Wet/BodyWet.h"
#include "Sim/Wet/FordDanger.h"
#include "Sim/Wet/Spate.h"
#include "Sim/Wet/WetTracks.h"
#include "DIWetSubsystem.generated.h"

class ADITruck;
class ADIWetState;
class UMaterialParameterCollection;
class UStaticMeshComponent;
class UTexture2D;

DECLARE_MULTICAST_DELEGATE_ThreeParams(FDIFordChanged, int32 /*Ford*/, DeadIronSim::EFordLevel /*Was*/, DeadIronSim::EFordLevel /*Now*/);

UCLASS()
class UDIWetSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIWetSubsystem* Get(const UObject* WorldContext);

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// ---- The fords (every machine) --------------------------------------------------------------
	int32 NumFords() const { return FordLevels.Num(); }
	/** A ford's danger for a light estate truck (as jobs and the radio talk of it). */
	DeadIronSim::EFordLevel FordLevel(int32 Ford) const { return FordLevels.IsValidIndex(Ford) ? FordLevels[Ford] : DeadIronSim::EFordLevel::Easy; }
	/** A ford's danger for a truck that wades so deep and stands so much push. */
	DeadIronSim::EFordLevel FordLevelFor(int32 Ford, const DeadIronSim::FWader& Wader) const;
	/** Its name for a person ("the ford on Saddell Water"), its depth (m) and current (m/s) now. */
	FString FordName(int32 Ford) const;
	bool FordWater(int32 Ford, double& Depth, double& Current) const;
	/** One line for the radio or a job sheet: each ford's state, worst first. */
	FString FordReport() const;
	/** Fires on every machine when a ford's danger for a light truck changes. */
	FDIFordChanged OnFordChanged;

	// ---- The floods -----------------------------------------------------------------------------
	double Flood01(DeadIronSim::EWaterClass K) const { return Floods[(int32)K]; }
	/** Host: the spate as it stands (for saves and the console). */
	DeadIronSim::FSpate& Spate() { return SpateState; }

	// ---- Puddles in the ruts --------------------------------------------------------------------
	/** How deep (m) the water stands in a rut at (X, Z) (sim metres), 0 where none (Sim/Wet/Puddle.h). */
	double PuddleDepth(double X, double Z) const;
	/** How full the ruts are now (0..1). */
	double PuddleFill() const { return Fill; }
	/**
	 * The water gathered at dig-map grid point (I, J) (Sim/Wet/PuddleWater.h: rain run down the ruts into their low
	 * places), as last drawn: true and its depth (m) where that water is worked (near the viewer), false further out
	 * (where Puddle.h's share-full hollows stand).
	 */
	bool PuddleWaterAt(int32 I, int32 J, double& Depth) const;

	// ---- A truck's marks (every machine: the host's, as sent) ----------------------------------------
	bool BodyOf(const ADITruck* Truck, DeadIronSim::FBodyWet& Out) const;
	/** Host: the wash bay's hose over her: every band's mud off, as clean as her paint gets, and soaked. */
	bool HostHoseDown(ADITruck* Truck);
	/** Host: her marks as the host has them now (false if she has none yet). */
	bool HostBody(const ADITruck* Truck, DeadIronSim::FBodyWet& Out);
	/** Host: whether a roof is over her (no rain on her: the shed, a barn), as her marks were last stepped. */
	bool HostCovered(const ADITruck* Truck) const;
	/**
	 * Host: the pressure washer's jet on her (Washer/, Docs/Washer.md): each band's dirt no more than Dirt (her
	 * wash map's), and she's wet where it's been.
	 */
	bool HostWashed(ADITruck* Truck, const std::array<double, DeadIronSim::WetBands>& Dirt);
	/** Host: the jet on her at UpToM (m up from her ground line): she's wet to there, her dirt as it was. */
	bool HostSoaked(ADITruck* Truck, double UpToM);
	/** Host, for the tests: her bands' dirt set (a truck just in from the mud), dry. */
	bool HostSetDirt(ADITruck* Truck, const std::array<double, DeadIronSim::WetBands>& Dirt);

private:
	struct FHostTruck
	{
		DeadIronSim::FBodyWet Body;
		FVector LastAt = FVector::ZeroVector;
		bool bHasLast = false;
		bool bCovered = false;
		double CoverClock = -1.0;
	};
	struct FDrawnTruck
	{
		DeadIronSim::FBodyWetWire Wire;
		bool bApplied = false;
		bool bBlank = true;
		TMap<TWeakObjectPtr<UStaticMeshComponent>, FTransform> Placed;
		TArray<DeadIronSim::FTyreWet> Tyres;
	};

	bool IsHost() const;
	void HostStep(float Dt);
	void HostTruck(ADITruck* Truck, FHostTruck& H, float Dt, double Dh);
	void ApplyFloods();
	void UpdateFords();
	void DrawTrucks(float Dt);
	void DrawMarks(ADITruck* Truck, FDrawnTruck& D, bool bForce);
	void Tracks(float Dt);
	void SetCollection();
	double DryRate() const;
	double ClockHour() const;
	double WaterAt(const FVector& Foot, FVector2D* Current = nullptr, double* Clean = nullptr) const;
	void PuddleStep(float Dt);

	UPROPERTY() TObjectPtr<ADIWetState> State;
	UPROPERTY() TObjectPtr<UTexture2D> TrackTex;
	UPROPERTY() TObjectPtr<UMaterialParameterCollection> Collection;

	DeadIronSim::FSpate SpateState;
	double Floods[(int32)DeadIronSim::EWaterClass::Count] = {0, 0};
	double LastGameHours = -1.0;
	double BodyClock = 0.0, BodyHours = 0.0;
	bool bFloodsSet = false;
	double Fill = 1.0 / 3.0;
	// The water gathering in the ruts round the viewer, stepped off the game thread (WaterTask); only touched here
	// while no step runs. Drawn and asked from what it last gave out.
	TUniquePtr<DeadIronSim::FPuddleWater> Water;
	UE::Tasks::FTask WaterTask;
	double WaterHours = -1.0, WaterClock = 0.0, WaterGameDt = 0.0, WaterSoakClock = 0.0;
	TArray<DeadIronSim::EFordLevel> FordLevels;
	double FordClock = 0.0;
	TMap<TWeakObjectPtr<ADITruck>, FHostTruck> Hosted;
	TMap<TWeakObjectPtr<ADITruck>, FDrawnTruck> Drawn;
	TUniquePtr<DeadIronSim::FWetTracks> WetTracks;
	bool bTexRegistered = false;
	// (The ways' old tread prints handed to the tracks once the level has its worn ways: Sim/Map/WornWays.)
	const DeadIronSim::IWornGround* WornSet = nullptr;
	bool bSaidHello = false;
};
