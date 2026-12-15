// Every truck's dials in her cab, working, and the driving HUD, centred (Docs/Dash.md).
//
// The person (30 Nov 2026): "There are no working dials in the cabin of the truck", "All vehicles should
// have working dials in the cabin (not in the HUD only) - properly aligned to the areas in the cabin (like
// Dead Iron original)", "The HUD in 1st person and third person should be in the centre", "both 1st person
// and 3rd person HUD should show me what gear I am in, if the handbrake is on or off, if I am in high or
// low ratio, if the diff lock is on or off and if I am in 2WD, 4WD or 6WD".
//
// In the cab: on every machine, each truck with a dash (Data/Fix/works.json) gets her five dial faces and
// three warning lamps as one mesh on her dash (Dead Iron's faces, painted once per kind by Sim/Dash into
// a texture; material /Game/Dash/M_DIDialFace from Tools/dash/ue_build_dash.py) and a needle on each,
// eased to what the gauge reads (Fix/DIFixComponent's view: oil, water, volts, fuel; her revs). The faces
// glow by the panel lamps with the master switch on; a warning lamp lights as Dead Iron's do.
//
// On the HUD, for the player driving: a panel in the middle at the bottom, in the cab and outside: her
// gear, high or low, 2WD / 4WD / 6WD, the diff lock and the handbrake, the five dials (the same faces)
// over it, and a warning while her air intake is under water. The prompts' band sits above it.
//
// Hands-off: -DIDashTest (Dash/DIDashTest, Tools/dash/dash_test.ps1) checks the dials are on her dash and
// move, and the HUD says what she is in.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Dash/Dash.h"
#include "Sim/Vehicle/SimJson.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIDashSubsystem.generated.h"

class ADITruck;
class AHUD;
class UCanvas;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class USceneComponent;
class UStaticMeshComponent;
class UTexture2D;

UCLASS()
class UDIDashSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIDashSubsystem* Get(const UObject* WorldContext);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// Hands-off checks: whether a truck has her dials on her dash (Why: what is missing), where her needle
	// stands now (0..1 of its scale), and whether her faces are lit.
	bool HasDials(const ADITruck* Truck, FString& Why) const;
	float NeedleShare(const ADITruck* Truck, int32 Dial) const;
	bool PanelLit(const ADITruck* Truck) const;
	// The needle's tip and its face's middle in the world (cm), for the check's look at it.
	bool NeedleWorld(const ADITruck* Truck, int32 Dial, FVector& Middle, FVector& Tip) const;
	// What the HUD's panel said when last drawn ("GEAR 2", "RATIO LOW", ...), and where it was (px).
	const TArray<FString>& LastCells() const { return Said; }
	// (V4 vehicle upgrades) The gauges her upgrade parts carry, drawn on their pods: how many are fitted,
	// and where a fitted one's needle stands (0..1 of its scale; -1 none fitted).
	int32 UpgradeGaugeCount(const ADITruck* Truck) const;
	float UpgradeGaugeShare(const ADITruck* Truck, int32 Dial) const;
	FBox2D LastPanel() const { return PanelBox; }
	// What her speedometer reads (mph): her back axle's turning, as its cable from the transfer box gives it.
	static double SpeedoOf(const ADITruck* Truck);

private:
	struct FRig
	{
		TWeakObjectPtr<UProceduralMeshComponent> Faces;
		TWeakObjectPtr<USceneComponent> Pivot[DeadIronDash::DialCount];
		FQuat Base[DeadIronDash::DialCount];
		float Now[DeadIronDash::DialCount] = {};
		TWeakObjectPtr<UMaterialInstanceDynamic> FaceLook, LampLook, NeedleLook;
		DeadIronDash::DashLayout Layout;
		// The lamps' section, kept to change its colours.
		TArray<FVector> LampPos, LampNormal;
		TArray<FVector2D> LampUv;
		int32 LitState = -1;   // the panel lamps and warning lamps as last coloured
		FString Kind;
		// (V4) Her upgrade gauges: one face mesh for them all and a needle each, fitted for the gauge parts
		// on her now (refitted when that changes), and which of them work (looked at every half second).
		struct FGauge
		{
			FName Part;
			DeadIronDash::EDial Id = DeadIronDash::Tilt;
			TWeakObjectPtr<USceneComponent> Pivot;
			FQuat Base = FQuat::Identity;
			float Now = 0.f;
		};
		TArray<FGauge> Gauges;
		TArray<FName> GaugeParts;
		TWeakObjectPtr<UProceduralMeshComponent> GaugeFaces;
		TWeakObjectPtr<UMaterialInstanceDynamic> GaugeLook, GaugeNeedleLook;
		TArray<TWeakObjectPtr<USceneComponent>> GaugeBits;
		TSet<FName> GaugeWorking;
		float WorkingIn = 0.f;
	};
	TMap<TWeakObjectPtr<ADITruck>, FRig> Rigs;

	DeadIronDash::DashTuning Tuning;
	DeadIronSim::Json Works;
	bool bLoaded = false;
	// Each kind's faces as a texture (the cab's and the HUD's).
	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UTexture2D>> Faces;
	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInterface> FaceMaterial;
	// The needles' colour, as a picture for the faces' material (cream, solid): they are drawn in it too.
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> NeedleTex;
	UTexture2D* NeedlePaint();
	bool bWarnedMaterial = false;

	UTexture2D* FacesOf(const FString& Kind);
	void Fit(ADITruck* Truck);
	void Update(ADITruck* Truck, FRig& Rig, float Dt);
	void FitGauges(ADITruck* Truck, FRig& Rig, const TArray<FName>& Parts);
	void UpdateGauges(ADITruck* Truck, FRig& Rig, float Dt, bool bMaster);
	UProceduralMeshComponent* AddNeedle(ADITruck* Truck, USceneComponent* Pivot, const FString& Name, double Radius, double Length, UMaterialInterface* Look);
	// What her gauges read now (oil bar, water C, volts, fuel 0..1, revs, mph) and her lamps (bits 1, 2, 4).
	void Readings(const ADITruck* Truck, float Out[DeadIronDash::DialCount], uint8& Lamps, bool& bMaster) const;

	// The HUD's panel, for the player driving on this machine.
	FDelegateHandle HudHandle;
	void DrawPanel(AHUD* Hud, UCanvas* Canvas);
	TArray<FString> Said;
	FBox2D PanelBox = FBox2D(ForceInit);
	float HudNow[DeadIronDash::DialCount] = {};
	TWeakObjectPtr<ADITruck> HudTruck;
};
