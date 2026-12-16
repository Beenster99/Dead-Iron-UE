// FLUNG MUD AND THE MUD COAT, ON THE GPU (Docs/Mud.md): the Niagara system /Game/Mud/NS_DIMudFling
// (Tools/mud/niagara_mud.hlsl) throws the mud off the tyres, flies it, traces a ray along each bit's every
// step against the scene's own triangles (the hardware ray tracing scene), splats it on the trucks' coats and keeps those coats (taking the frame's splats, drying,
// washing, runs, a pressure washer's jet) in /Game/Mud/RT_MudCoat, which their materials read.
// UDIMudSubsystem says what it needs each frame (FMudFeed); this holds the system and hands it over. One
// per machine that draws, spawned by UDIMudSubsystem; never replicated.
//
// The system, its meshes (/Game/Mud/SM_MudGlob0..2, SM_MudFleck) and their material are made by
// Tools/ue_build_mud.py; without the system nothing is flung or coated, and the packaged game's check
// (-DIPropCheck, UDIMudSubsystem) fails.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NiagaraDataInterfaceExport.h"
#include "Mud/DIMudStuck.h"
#include "Mud/DIMudClumps.h"
#include "DIFlungMud.generated.h"

class UNiagaraComponent;
class UTextureRenderTarget2D;

/** A frame's work for the system (the user parameters niagara_mud.hlsl lists; cm and cm/s, from Origin). */
struct FMudFeed
{
	FVector Origin = FVector::ZeroVector;
	float Dt = 0.f;
	float Frame = 0.f;           // counts frames (0..4095): the coat's rounding at random
	int32 Throws = 0;            // every wheel's bits, then the jet's, then a spare
	int32 WheelCount = 0, ShedStart = 0, ShedCount = 0, TruckCount = 0, SpotCount = 0;
	TArray<FVector4f> Wheels;    // seven a wheel
	TArray<FVector4f> Sheds;     // two a bit knocked off by the jet
	TArray<FVector4f> Trucks;    // five a truck
	TArray<FVector4f> Tiles;     // seven a tile of the atlas
	TArray<FVector4f> Spots;     // two a jet's spot or a daub
};

/** Where one of the washer's drops struck, as the GPU found it (its ray's hit), handed back a frame or two late. */
struct FMudJetHit
{
	FVector At = FVector::ZeroVector;     // world
	FVector Normal = FVector::UpVector;   // the face it met, looking back at the drop
	float Scrub = 0.f;                    // the share of the coat it took off there; 0: it struck no truck
	// (A bit of mud's strike: Scrub -1 - what it met (0 anything, 1 a truck, 2 a wheel); or, struck on something to
	// stick to (a wall, a post), Scrub -10 - its kind - its size m x 5 and Vel its velocity, cm/s: FDIMudStuck.)
	FVector Vel = FVector::ZeroVector;
};

UCLASS(NotPlaceable, Transient)
class ADIFlungMud : public AActor, public INiagaraParticleCallbackHandler
{
	GENERATED_BODY()

public:
	ADIFlungMud();
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** The system's Export: where the washer's drops struck this frame (the GPU's, read back). */
	virtual void ReceiveParticleData_Implementation(const TArray<FBasicParticleData>& Data, UNiagaraSystem* NiagaraSystem, const FVector& SimulationPositionOffset) override;
	/** The drops' hits handed back since the last call (and forgotten here). */
	TArray<FMudJetHit> TakeJetHits();

	/** Starts the system, writing her coats into Atlas (nullptr: none, the system isn't started). */
	void Start(UTextureRenderTarget2D* Atlas);
	/** This frame's work. */
	void Feed(const FMudFeed& In);

	static constexpr int32 GlobShapes = 3;
	/** For the packaged game's check: the system and its meshes. */
	FString Describe() const;
	// Bits flying now (the GPU's count, read back a frame or two late).
	int32 Live() const;
	/** Triangles in glob shape 0..GlobShapes-1, or the fleck (GlobShapes). */
	int32 Triangles(int32 Which) const;
	bool DrawnByNiagara() const { return Fx != nullptr; }
	/** The mud stuck on walls, posts and buildings (decals on this actor). */
	FDIMudStuck& Stuck() { return StuckMud; }
	const FDIMudStuck& Stuck() const { return StuckMud; }
	/** The mud that gathers as lumps: in her arches and packed in her treads (instanced on the trucks). */
	FDIMudClumps& Clumps() { return ClumpMud; }
	const FDIMudClumps& Clumps() const { return ClumpMud; }

private:
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> Fx;
	double LastSaid = -100.0;
	bool bSaidErrors = false;
	int32 RayGroup = -1;          // its ray tracing collision group: its own bits, which its rays pass
	TArray<FMudJetHit> JetHits;
	FDIMudStuck StuckMud;
	FDIMudClumps ClumpMud;
};
