// FLUNG MUD AND THE MUD ON THE TRUCKS (Docs/Mud.md). One per game world, on every machine that draws
// (not a dedicated server); none of it is sent: each machine flings its own from what it draws.
//
// Each frame, after the trucks are drawn:
//   - every wheel of every truck feeds FMudFling (Sim/Mud/MudFling.h): its hub, spin, the ground's
//     softness and water at its foot; the fling picks mud up, slings it off, moves it on;
//   - each truck is an FMudBody (Sim/Mud/MudBody.h): her shape from her part meshes' boxes (her wheels'
//     room cut out, built again when a part comes off or goes on), her coat, the mud that struck her;
//   - the coat washes where the wetness system's dirt bands drop (a ford, rain: Docs/Wet.md), and dries;
//   - each truck's coat goes to her tile of /Game/Mud/RT_MudCoat (2048 square, 16 tiles of 512), only
//     the cells that changed, and her part meshes get custom primitive data 25-34 telling their
//     material where they are on her coat (Tools/mud/coat.hlsl):
//         25-28  MudCoatX   her x (across) as a covector of the part's frame, 0..1 across her coat box
//         29-32  MudCoatZ   her z (along) likewise
//         33     MudCoatTile her tile, 1..16 (0: no coat)
//         34     MudCoatH   her coat box's height, cm (heights come from the wet marks' WetPlane, 10-13,
//                           which this sets too, so a dry clean truck's parts have it)
//   - ADIFlungMud draws what is in the air.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Mud/MudFling.h"
#include "DIMudSubsystem.generated.h"

class ADIFlungMud;
class ADITruck;
class UStaticMeshComponent;
class UTextureRenderTarget2D;

UCLASS()
class UDIMudSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIMudSubsystem* Get(const UObject* WorldContext);

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Her coat (nullptr if she has none yet): for the help pictures' checks and the console. */
	const DeadIronSim::FMudCoat* CoatOf(const ADITruck* Truck) const;
	/** All the mud off her (a full wash, a new truck). */
	void CleanTruck(const ADITruck* Truck);
	/**
	 * The pressure washer's jet on her (Washer/, Docs/Washer.md) at a world point on the face looking Normal: her
	 * coat within RadiusM keeps Keep of itself (all of that at the middle), soaked. Returns what it took off
	 * (full coat x m²); BandMudM2, her band mud it washed off there (m² x her band's dirt at that height). While the
	 * jet is on her, her coat isn't washed by her bands' drops as well.
	 */
	double ScrubAt(const ADITruck* Truck, const FVector& WorldAt, const FVector& WorldNormal, double RadiusM, double Keep, double* BandMudM2 = nullptr);
	/** Mud knocked off by the jet: a speck or a glob at a world point going Vel (m/s, Unreal's axes); falls, sticks to nothing. */
	void ShedAt(const FVector& WorldAt, const FVector& VelMs, bool bGlob);
	/** For the tests: her sides and ends plastered with Globs of mud (as off her wheels), on this machine. False if she has no shape yet. */
	bool Plaster(const ADITruck* Truck, int32 Globs);
	/** For the tests: a thick daub of mud on her at a world point on the face looking Normal (on this machine). */
	bool Daub(const ADITruck* Truck, const FVector& WorldAt, const FVector& WorldNormal);
	/** How thick (0..1) her coat is at a world point on the face looking Normal, as her material reads it (-1: no coat). */
	double ThickAt(const ADITruck* Truck, const FVector& WorldAt, const FVector& WorldNormal) const;
	/** How much of her band mud the pressure washer has washed off there (0..1; -1: no coat). */
	double WashedAt(const ADITruck* Truck, const FVector& WorldAt, const FVector& WorldNormal) const;
	const DeadIronSim::FMudFling& Fling() const { return MudFling; }

	static constexpr int32 AtlasSize = 2048;
	static constexpr int32 TileSize = 512;
	static constexpr int32 Tiles = (AtlasSize / TileSize) * (AtlasSize / TileSize);

private:
	struct FTruckMud
	{
		TUniquePtr<DeadIronSim::FMudBody> Body;
		int32 Tile = 0;       // 1..Tiles, 0 none
		int32 PartsSeen = -1; // visible parts when her shape was built
		double ShapeClock = 0;
		bool bHasLast = false;
		FVector LastOrigin = FVector::ZeroVector;
		TArray<FVector> LastHubs;
		TArray<double> LastDirt; // the wet bands as last seen
		double ScrubClock = -100; // when the pressure washer's jet last scrubbed her (Clock)
		TMap<TWeakObjectPtr<UStaticMeshComponent>, FTransform> Placed;
		bool bPlaceAll = true;
		FVector4 LastArch = FVector4(-9, -9, -9, -9); // the wheels' places last set on her parts (custom primitive data 0-3)
	};

	void Begin();
	void BuildShape(ADITruck* Truck, FTruckMud& M);
	void FrameOf(ADITruck* Truck, FTruckMud& M, float Dt);
	void Wash(ADITruck* Truck, FTruckMud& M);
	void Upload(FTruckMud& M);
	void PlaceParts(ADITruck* Truck, FTruckMud& M);
	int32 FreeTile() const;
	// The packaged game's check (-DIPropCheck): four bog wheels spun in front of the eye, the fps with the pools full.
	void Check(UWorld* World, double Dt);

	UPROPERTY() TObjectPtr<ADIFlungMud> Drawn;
	UPROPERTY() TObjectPtr<UTextureRenderTarget2D> Atlas;

	DeadIronSim::FMudFling MudFling;
	TMap<TWeakObjectPtr<ADITruck>, FTruckMud> Trucks;
	bool bBegun = false;
	bool bSaidHello = false;
	double Clock = 0, LogClock = 0;
	DeadIronSim::FMudFlingStats Logged;
	double CheckAt = -1; // s of the check's verdict (<0: no check)
	double CheckClock = 0, QuietTime = 0, BusyTime = 0;
	int32 QuietFrames = 0, BusyFrames = 0, BusyBits = 0;
	bool bChecked = false, bShot = false;
};
