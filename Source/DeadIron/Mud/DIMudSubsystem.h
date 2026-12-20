// FLUNG MUD AND THE MUD ON THE TRUCKS (Docs/Mud.md). One per game world, on every machine that draws
// (not a dedicated server). The mud itself is the GPU's: the Niagara system NS_DIMudFling (ADIFlungMud,
// Tools/mud/niagara_mud.hlsl) throws it, flies it, splats it on the trucks where it strikes them and keeps
// their coats in /Game/Mud/RT_MudCoat (2048 square, 16 tiles of 512, one a truck). Each frame, after the
// trucks are drawn, this tells it:
//   - every wheel of every truck: its hub, spin, the ground's softness and water at its foot, and how many
//     clods, globs and flecks of spray its tread lets go this step (FMudFling, Sim/Mud/MudFling.h);
//   - every truck: her design frame, her tile, her coat box (from her part meshes' boxes, built again when a
//     part comes off or goes on);
//   - every tile: what the water did to her coat by her replicated dirt bands (Docs/Wet.md: where a band's
//     dirt dropped, a ford or rain, the coat there drops with it), how thick each band may get (her band's
//     dirt: the same on every machine, so co-op players see about as much mud on her while the splats
//     themselves land where each machine's mud struck), drying, and a full wash;
//   - the pressure washer's jet (its spots, and the mud it knocks off) and the tests' daubs.
// Her part meshes get custom primitive data 25-34 telling their material where they are on her coat
// (Tools/mud/coat.hlsl); her wheels' meshes theirs on her wheel tile (her tile + 8: each wheel its own 64
// rows, its coat turning with it), set the same way (PlaceWheels):
//         25-28  MudCoatX   her x (across) as a covector of the part's frame, 0..1 across her coat box
//         29-32  MudCoatZ   her z (along) likewise
//         33     MudCoatTile her tile, 1..8 (0: no coat); on a wheel 17 + 8 x (her tile - 1) + its slot
//         34     MudCoatH   her coat box's height, cm (heights come from the wet marks' WetPlane, 10-13,
//                           which this sets too, so a dry clean truck's parts have it)
// For the checks and the washer, her tile is read back from the GPU now and then (CoatVolume, ThickAt).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Mud/MudBody.h"
#include "Sim/Mud/MudFling.h"
#include "Sim/Wet/BodyWet.h"
#include "Mud/DIFlungMud.h"
#include "DIMudSubsystem.generated.h"

class ADIFlungMud;
class ADIBike;
class ADITruck;
class UStaticMeshComponent;
class UTextureRenderTarget2D;
struct FMudFeed;

UCLASS()
class UDIMudSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIMudSubsystem* Get(const UObject* WorldContext);
	// The wash test's cost breakdown only (-DIWashTest, ADIWashTest::Profile): no coat read back unless one is in flight.
	static bool bProfileNoReadBack;

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** All the mud off her (a full wash, a new truck). */
	void CleanTruck(const ADITruck* Truck);
	/** The pressure washer's jet on her (Washer/): her coat is read back while it is, for the washer and the checks. */
	void Watch(const ADITruck* Truck);
	/**
	 * The pressure washer's water jet, this frame (all of it Niagara's: NS_DIMudFling's drops): JetDropsPerS drops a
	 * second from the nozzle along Dir, spread to RadiusM where it meets something (a narrow pencil when it meets
	 * nothing), each traced on the GPU against what it really meets: on her (her body, under her arches, her wheels)
	 * it clears her coat where it strikes, at Rate of a full coat a second over that patch, and knocks the mud
	 * there off her as flecks and globs; otherwise it bounces back off the face as fine spray. Where each struck
	 * comes back from the GPU (TakeJetHitsOn, JetMistShown).
	 */
	void JetWater(const FVector& Nozzle, const FVector& Dir, bool bHit, const FVector& At, const FVector& Normal, double RadiusM, double Rate, float Dt);
	static constexpr double JetDropsPerS = 1800.0;
	/** The jet's drops thrown, and its spray bounced back where drops struck (the GPU's), in the last half second (for the tests). */
	int32 JetDropsShown() const { return JetDropsRecent; }
	int32 JetMistShown() const { return JetMistRecent; }
	/** The jet's drops whose rays met something since the start: bOnTruck, only those on a truck (they scrub). */
	int64 JetStruck(bool bOnTruck) const { return JetStrikes[bOnTruck ? 1 : 0]; }
	/** Bits of mud whose rays met something since the start (the GPU's, told back; at most 256 a frame): 0 anything else, 1 a truck, 2 a wheel. */
	int64 MudStruck(int32 What) const { return MudStrikes[FMath::Clamp(What, 0, 2)]; }
	/** Where the jet's drops struck her (world), as the GPU found them, since last asked; forgotten once taken. False: no GPU here (a dedicated server), none to tell. */
	bool TakeJetHitsOn(const ADITruck* Truck, TArray<FVector>& Out);
	/** For the tests: her sides and ends plastered with Globs daubs of mud (as off her wheels), on this machine. False if she has no coat box yet. */
	bool Plaster(const ADITruck* Truck, int32 Globs);
	/** For the tests: a thick daub of mud on her at a world point on the face looking Normal (on this machine). */
	bool Daub(const ADITruck* Truck, const FVector& WorldAt, const FVector& WorldNormal);

	// ---- Her coat as last read back from the GPU (a few frames old; -1 when there is none yet) ----------
	/** How thick (0..1) her coat is at a world point on the face looking Normal, as her material reads it. */
	double ThickAt(const ADITruck* Truck, const FVector& WorldAt, const FVector& WorldNormal);
	/** How much of her band mud the pressure washer has washed off there (0..1). */
	double WashedAt(const ADITruck* Truck, const FVector& WorldAt, const FVector& WorldNormal);
	/** The mud on her coat, m³ (thickness 1 is 3 cm). */
	double CoatVolume(const ADITruck* Truck);
	/** Of the texels of a face's layer whose b (0..1 up the face) lies in [B0, B1): the share at least Over thick. */
	double Cover(const ADITruck* Truck, int32 Face, int32 Layer, double B0, double B1, double Over = 0.15);
	/**
	 * Of her wheel I's coat (as last read back), the share at least Over thick: Part 0 its tread, 1 its outer
	 * wall, 2 its rim's dish (the outer face inside 0.6 of its radius), 3 its inner wall. -1 if none yet.
	 */
	double WheelCover(const ADITruck* Truck, int32 I, int32 Part, double Over = 0.15);
	// How wet the mud on that part of that wheel is (its coat's G, 0..1, over the texels with mud on: R at least Over); -1 none.
	double WheelWet(const ADITruck* Truck, int32 I, int32 Part, double Over = 0.07);
	/** Seconds (this world's) since her coat was last read back; a large number if never. */
	// Her coat tile (0: none: more trucks than tiles), and how many times her coat has started again (for the tests' word).
	int32 TileOf(const ADITruck* Truck) const;
	int32 CoatRestarts(const ADITruck* Truck) const;
	double ReadAge(const ADITruck* Truck);

	/** Bits thrown since the start (clods and globs, and all of them, the jet's included). */
	int64 GlobsThrown() const { return TotalGlobs; }
	int64 BitsThrown() const { return TotalBits; }
	/** Bits of bow wave thrown up off her wheels' fronts since the start (deep mud, puddles). */
	int64 BowsThrown() const { return TotalBows; }
	// (M1) Bits the motorbikes' tyres have thrown (their roost and spray), all told.
	int64 BikeBitsThrown() const { return BikeBits; }
	// [Bikes M8] The bike's coat tile (0: none) and whether its box is built (the bike test's "coat" step).
	int32 BikeTileOf(const ADIBike* Bike) const
	{
		const FBikeMud* M = BikeCoats.Find(const_cast<ADIBike*>(Bike));
		return M && M->bHasBox ? M->Tile : 0;
	}
	/** About how many bits are in the air now (what was thrown in the last second and a half). */
	int32 InAir() const;
	/** A wheel's tread (her wheel I): how much mud it carries, 0..1. */
	double TreadLoad(const ADITruck* Truck, int32 I) const;
	/** A wheel's fling so far: bits let go (clods, globs, spray) and how fast they leave it (m/s, the tread's
	 *  speed off the hub plus the throw's kick, relative to the ground), last frame. False: no such wheel. */
	bool WheelFling(const ADITruck* Truck, int32 I, int32& Bits, double& ExitMs);
	/** Bits flying now, as the GPU counts them (-1 none drawn). */
	int32 LiveBits() const;
	bool DrawnByNiagara() const;

	static constexpr int32 AtlasSize = DeadIronSim::MudCoatLayout::AtlasSize;
	static constexpr int32 TileSize = DeadIronSim::MudCoatLayout::TileSize;
	static constexpr int32 Tiles = (AtlasSize / TileSize) * (AtlasSize / TileSize);

private:
	struct FCoatRead
	{
		TArray<uint8> Px;            // her tile, RGBA8 rows of TileSize
		double Got = -1000.0;        // Clock when read
		bool bPending = false;
		TSharedPtr<struct FMudReadback, ESPMode::ThreadSafe> Rb;
	};
	struct FTruckMud
	{
		int32 Tile = 0;       // 1..Tiles, 0 none
		int32 Restarts = 0;   // times her coat started again (her box moved)
		int32 PartsSeen = -1; // visible parts when her box was built
		bool bBoxByWheels = false; // her box's width was held to her wheels' outside (they were drawn)
		double ShapeClock = 0;
		bool bHasBox = false;
		DeadIronSim::V3 Lo, Hi; // her coat box (m, her frame, y from her ground line)
		FVector LastOrigin = FVector::ZeroVector;
		bool bHasLast = false;
		FVector Vel = FVector::ZeroVector; // cm/s
		TArray<FVector> LastHubs;
		TArray<double> LastDirt; // the wet bands as last seen (each half second)
		double DirtClock = -1e9;
		double ScrubClock = -100; // when the pressure washer's jet last scrubbed her (Clock)
		bool bCleanNow = true;    // her tile washed clean at the next frame (a new truck's starts clean)
		double WatchClock = -100; // when her coat was last asked about (read back while asked)
		FCoatRead Read;
		FCoatRead WheelRead; // her wheel tile
		// Her wheels' meshes (by her drawn wheel), their slot in her wheel tile (-1 none), the line square to
		// each one's axle that turns with it (its mesh's frame), and whether its axle points out of her.
		TArray<TWeakObjectPtr<UStaticMeshComponent>> WheelMesh;
		TArray<int32> WheelSlot;
		TArray<FVector> WheelRef;
		TArray<bool> WheelOut;
		TArray<int32> WheelBits;   // let go by each wheel so far
		TArray<double> WheelExit;  // how fast its bits left it last frame, m/s
		TMap<TWeakObjectPtr<UStaticMeshComponent>, FTransform> Placed;
		bool bPlaceAll = true;
		FVector4 LastArch = FVector4(-9, -9, -9, -9); // the wheels' places last set on her parts (custom primitive data 0-3)
	};
	// [Bikes M8] A bike's coat (Docs/Bikes.md "It gets dirty"): its own tile of the atlas, like a truck's body coat,
	// in a box round its frame, forks and swingarm (not its wheels, which turn), fixed in its own frame.
	struct FBikeMud
	{
		int32 Tile = 0;
		bool bHasBox = false, bCleanNow = true, bPlaceAll = true;
		DeadIronSim::V3 Lo, Hi;   // m: x across it (its right), y up from its floor, z along it (forward)
		double FloorCm = 0;       // its floor, actor frame z (cm): the lowest of its parts when the box was built
		FVector LastOrigin = FVector::ZeroVector;
		bool bHasLast = false;
		FVector Vel = FVector::ZeroVector;
		TMap<TWeakObjectPtr<UStaticMeshComponent>, FTransform> Placed;
	};
	void BikeCoat(ADIBike* Bike, double Dt, FMudFeed& Feed);
	void DropBikeTile(FBikeMud& M);

	struct FSpot
	{
		int32 Tile = 0, Region = 0;
		float A = 0, B = 0, RA = 0, RB = 0, Keep = 1, Add = 0;
	};

	void Begin();
	// One of her parts her coat box is built round (and the count that says when to build it again).
	static bool CoatPart(const ADITruck* Truck, const UStaticMeshComponent* C, const FTransform& Design, FBox* OutBox = nullptr);
	void BuildBox(ADITruck* Truck, FTruckMud& M);
	void TileFrame(ADITruck* Truck, FTruckMud& M, double Dt, FVector4f* Out, FVector4f* WheelOut);
	void PlaceParts(ADITruck* Truck, FTruckMud& M);
	void PlaceWheels(ADITruck* Truck, FTruckMud& M);
	int32 FreeTile() const;
	/** The atlas has a coat tile for 8 trucks; a yard holds more. The tiles go to the trucks nearest the eye:
	 *  the nearest without one takes the farthest one's (that truck's coat is lost; 0.13.0: a Scout spawned
	 *  after eight others had none at all, no mud on her body, tyres or arches). */
	void ShareTiles(const TArray<TObjectPtr<ADITruck>>& All, const FVector& Eye);
	void GiveTile(FTruckMud& M, int32 Tile);
	void DropTile(FTruckMud& M);
	FTruckMud* Find(const ADITruck* Truck);
	/** Her frame (m, the sim's axes) for a world point and normal: the (face, layer, a, b) of her coat there. */
	bool Where(const ADITruck* Truck, const FTruckMud& M, const FVector& WorldAt, const FVector& WorldNormal, int32& Face, int32& Layer, double& A, double& B) const;
	/** Her texel there, as last read back (RGBA 0..1); false if none. */
	bool Texel(const ADITruck* Truck, const FVector& WorldAt, const FVector& WorldNormal, FVector4& Out);
	void ReadBack(FTruckMud& M);
	void ReadTile(FCoatRead& R, int32 Tile);
	void Spot(const FTruckMud& M, int32 Face, int32 Layer, double A, double B, double RadiusM, double Keep, double Add);
	// The packaged game's check (-DIPropCheck): four bog wheels spun in front of the eye, the fps with the mud flying.
	void Check(UWorld* World, double Dt, FMudFeed& Feed);

	UPROPERTY() TObjectPtr<ADIFlungMud> Drawn;
	UPROPERTY() TObjectPtr<UTextureRenderTarget2D> Atlas;

	DeadIronSim::FMudFling MudFling;
	TMap<TWeakObjectPtr<ADITruck>, FTruckMud> Trucks;
	TMap<TWeakObjectPtr<ADIBike>, FBikeMud> BikeCoats;   // [Bikes M8]
	TArray<FSpot> Spots;            // waiting to be sent (at most 32 a frame)
	TArray<FVector4f> WaterDue;     // the jet's water waiting to be thrown (two float4 each, world places)
	TArray<FMudJetHit> JetHits;     // where its drops struck, from the GPU, waiting to be taken (a second or so at most)
	int64 JetStrikes[2] = {};       // the jet's drops the GPU found strike something: all, and those on a truck
	int64 MudStrikesInBox = 0;      // of those that met anything else, how many were inside a truck's coat box
	int64 MudStrikes[3] = {};       // bits of mud the GPU found strike something (its rays): anything else, her, a wheel
	double JetDropsOwed = 0;
	int32 JetDropsRecent = 0, JetMistRecent = 0, JetDropsHalf = 0, JetMistHalf = 0;
	double JetClock = 0;
	TArray<TPair<double, int32>> Recent; // (Clock, bits thrown) for InAir
	int64 TotalGlobs = 0, TotalBits = 0, TotalBows = 0;
	int64 BikeBits = 0;
	TMap<int64, FVector> BikeHubs;   // (M1) each bike wheel's hub last frame (world cm), for its velocity
	bool bBegun = false;
	bool bSaidHello = false;
	double TileClock = -1e9; // when the coat tiles were last shared out by distance (ShareTiles)
	double Clock = 0, LogClock = 0;
	int64 LoggedBits = 0;
	double CheckAt = -1; // s of the check's verdict (<0: no check)
	double CheckClock = 0, QuietTime = 0, BusyTime = 0;
	int32 QuietFrames = 0, BusyFrames = 0;
	int64 BusyBits = 0;
	bool bChecked = false, bShot = false;
};
