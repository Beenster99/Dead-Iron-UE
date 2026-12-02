// A can of fluid (the jerry can of diesel, the big bottle of water, the bottle of engine oil): drawn
// see-through with its fluid in it, the level showing what's left and the fluid sloshing as it's carried
// (the person, 2026-11-30, "same as Torque Shed UE"; shapes in Sim/Kit/Fluids). Poured at a filler it
// tips over the neck and a stream runs in, seen on every machine (the host says where and while it
// pours: HostPourAt, from Fix/UDIFixHands::ServerPour). Its kit rows name this class (Data/Kit/items.json
// `actor`). Docs/Fix.md "Caps, cans and pouring".
//
// Its root is the kit item's box (hidden, for its collision and the put-down square); what is seen is
// the can built under Body, set where the box is (or tipped over the filler) every frame.
#pragma once

#include "CoreMinimal.h"
#include "Kit/DIFluidDraw.h"
#include "Kit/DIKitItem.h"
#include "DIFluidCan.generated.h"

class UProceduralMeshComponent;
class UStaticMeshComponent;

UCLASS()
class ADIFluidCan : public ADIKitItem
{
	GENERATED_BODY()

public:
	ADIFluidCan();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	// Host: it is being poured into the neck at At (world, cm) just now; it shows pouring for a moment
	// after each (the hands send every 0.2 s while the button is held).
	void HostPourAt(const FVector& At);
	// Pouring now, as every machine sees it.
	bool IsPouring() const;
	// How far it has tipped into its pour (0 carried upright .. 1 over the neck), and whether the stream
	// shows (for the tests).
	float PourBlend() const { return Blend; }
	bool StreamShown() const;
	// Its fluid's surface normal as drawn (world), the level shown (0..1), and whether the fluid is drawn
	// at all (the materials built): for the tests.
	FVector SurfaceNormal() const { return Liquid.Normal; }
	float LevelShown() const { return Liquid.Shown; }
	bool FluidDrawn() const { return Liquid.Mesh.IsValid(); }
	// The top of its neck as drawn (world, cm).
	FVector SpoutWorld() const;

protected:
	virtual void BuildShape() override;
	// The colour its fluid is drawn in (its kind's; a drain tub's is what it has caught: Kit/DIDrainTub).
	virtual FLinearColor LiquidColour() const;

private:
	UPROPERTY(Replicated)
	double PourUntil = -1.0;
	UPROPERTY(Replicated)
	FVector_NetQuantize10 PourTo = FVector::ZeroVector;

	// Time to its next glug while it pours (the soundscape's pour_glug_0..3, Data/Sounds/Workshop).
	float GlugIn = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Body;
	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> Shell;
	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> CapMesh;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Stream;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> StreamLook;
	const DeadIronFluid::Vessel* Vessel = nullptr;
	FVector Middle = FVector::ZeroVector; // the box's middle in the can's frame (cm)
	DIFluidDraw::FLiquid Liquid;
	float Blend = 0.f;
	FName DrawnFor;

	double Now() const;
	// Where the can is drawn: upright in its box, or tipped with its neck over the filler.
	FTransform RestPose() const;
	FTransform PourPose() const;
};
