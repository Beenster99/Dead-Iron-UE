// Her lamps (Docs/VehicleSim.md "Lamps"): the headlamps' beams and lit glass, the tail lamps and the brake
// lamps. Added to every ADITruck by her Build (both sides: every machine draws them from her controls as
// they arrive, ADITruck::ShownControls).
//
//   Headlamps   the Lights key (L; pad LB + X; the LAMPS switch in her cab) with her master switch on:
//               two spot lights from her headlamps, dipped, and their glass lit (the lamp_lens slots of
//               lampL / lampR, and of her wings or grille where a kind carries them there). A headlamp
//               off her (the teardown) is dark.
//   Tail lamps  lit dimly with the headlamps: her red glass (the lamp_red slots of every part but her
//               dashboard's fixtures).
//   Brake lamps the same red glass, bright, while her foot brake is down with her master switch on
//               (Dead Iron's trucks had none: the person, 30 Nov 2026).
// A trailer's lamps follow the truck that tows her (her plug), as the truck's own do.
//
//   Upgrades    (V4, Docs/VehicleUpgrades.md) spot lamps, flood lamps, a roof lamp bar on her lamps switch,
//               rear work lamps on her work lamps switch: each lamp a spot light from its place on the
//               upgrade's part (ADITruck::UpgradeBeams, from vehicle.json), shining while the part is on
//               her and working (UDIVehicleUpgradeSubsystem::WorkingParts), its lamp_lens glass lit with it.
//
//   Searchlight on its own switch (the dash's, the upgrade brings it): its yoke and lamp turn, at a motor's
//               pace, to where its driver looks (FDITruckControls SearchYaw / SearchTilt, from ADITruck::
//               SearchAimFrame), its beam with them.
//   Beacons     amber beacons on their own switch: a lamp and mirror going round in each dome (a narrow amber
//               beam sweeping round, BeaconRevs a second), the dome flashing as the mirror faces you; and a
//               marker on every player's screen where a truck's beacons turn (DrawBeacons, ADIHUD).
//
// The glass glows through the vehicle look's own "Lit" parameter (Tools/ue_build_vehicle_materials.py,
// bare.hlsl: glow = colour x Lit x 6), on a dynamic instance of each lamp slot's material.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DITruckLamps.generated.h"

class ADITruck;
struct FDITruckControls;
class UMaterialInstanceDynamic;
class USpotLightComponent;
class UStaticMeshComponent;
class APlayerController;
class UCanvas;
class UFont;

UCLASS(ClassGroup = (DeadIron))
class UDITruckLamps : public UActorComponent
{
	GENERATED_BODY()

public:
	UDITruckLamps();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// As drawn now (for the hands-off checks): her headlamps shining, her tail lamps lit, her brake lamps lit.
	bool HeadLit() const { return bHead; }
	bool TailLit() const { return bTail; }
	bool BrakeLit() const { return bBrake; }
	// How many lamp glasses and beams she has (0 beams: a kind with no headlamps, or not drawn yet).
	int32 Beams() const { return Spots.Num(); }
	// (V4) How many of her upgrades' lamps shine now, and of those on her work lamps switch.
	int32 UpgradeBeamsLit() const;
	int32 WorkBeamsLit() const;
	int32 Glasses() const { return Glass.Num(); }
	// Her searchlight's trunnions (world), if she has one drawn; where it is turned now (degrees, as
	// FDITruckControls), and whether it shines.
	bool SearchPivot(FVector& Out) const;
	float SearchYawShown() const { return SYaw; }
	float SearchTiltShown() const { return STilt; }
	bool SearchLit() const;
	// Her amber beacons turning now (on her, working, switched on with her master switch).
	bool BeaconsLit() const { return bBeacons; }
	// Every player's HUD: a flashing amber marker over each truck whose beacons turn, further than 40 m off,
	// with how far (ADIHUD::DrawHUD).
	static void DrawBeacons(UCanvas* Canvas, const APlayerController* PC, UFont* Font);

	static constexpr float BeaconRevs = 1.5f;       // a turn and a half a second (90 flashes a minute)
	static constexpr float SearchSlew = 60.f;       // degrees a second its motor turns it
	static constexpr float BeaconGlowBase = 600.f;  // its dome as the mirror looks away (nits)
	static constexpr float BeaconGlowPeak = 40000.f;   // and as it faces you
	// The brightest her head / red glass is drawn now (the material's Lit), for the checks.
	float HeadGlow() const;
	float RedGlow() const;

	// The look (Lit for the glass, in nits: Tools/vehicle_look/bare.hlsl draws a lens Colour x Lit; the sun is
	// real since Q2, so these are a real lit lens's brightness: a sealed beam's lens through its flutes, a 5 W
	// tail bulb and a 21 W brake bulb behind red glass, whose colour passes about a fifth of it). The beams are
	// the sealed_beam_dipped fitting (Data/Lights/photometry.json): real candela, the dipped cut-off, both
	// casting shadows.
	static constexpr float HeadLitGlow = 30000.f;
	static constexpr float TailLitDim = 1500.f;
	static constexpr float BrakeLitBright = 7000.f;
	static FName HeadFixture() { return FName(TEXT("sealed_beam_dipped")); }

private:
	ADITruck* Truck() const;
	bool Setup();
	bool bSetUp = false;
	float SetupWait = 0.f;
	bool bHead = false, bTail = false, bBrake = false;

	struct FGlass
	{
		TWeakObjectPtr<UStaticMeshComponent> Part;
		int32 Slot = 0;
		bool bRed = false;
		TWeakObjectPtr<UMaterialInstanceDynamic> Look;
		float Shown = -1.f;
		FName Upgrade;     // (V4) an upgrade part's lamp glass: lit with its beams ("" her own)
		bool bWork = false;
		bool bSearch = false, bBeacon = false;
	};
	TArray<FGlass> Glass;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Looks;   // (kept alive)
	struct FSpot
	{
		TWeakObjectPtr<UStaticMeshComponent> Lamp;   // the headlamp part it shines from
		TWeakObjectPtr<USpotLightComponent> Light;
		FName Upgrade;     // (V4) an upgrade part's lamp ("" her own headlamps)
		bool bWork = false;
		FName Fixture;     // (Q2) the fitting it is (Lights/DILightProfiles)
		double Lumens = -1.0;   // its lumens (-1: the fitting's own)
		bool bSearch = false, bBeacon = false;
		float Yaw = 0.f, Dip = 0.f;   // (a beacon's) its own way round, and down
	};
	// (V4) Her upgrade parts that work now (on her, and not lacking what they need), asked twice a second.
	TSet<FName> Working;
	float WorkingWait = 0.f;
	bool bWorkSwitch = false;   // her cab has a work lamps switch (else rear work lamps run off her lamps switch)
	bool UpgradeLit(FName Part, bool bWork, bool bSearch, bool bBeacon, const FDITruckControls* C) const;
	// The searchlight's turning meshes, at rest (her root's frame), and how it stands now.
	TWeakObjectPtr<UStaticMeshComponent> Yoke, Head;
	FName SearchPart;
	FTransform YokeRest, HeadRest;
	float SYaw = 0.f, STilt = 0.f, TiltMin = -20.f, TiltMax = 15.f;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Turning;   // (kept alive)
	void TurnSearch(float Dt, const FDITruckControls* C);
	bool MakeSearch(ADITruck* T, FName Part);
	// The beacons' mirrors' turn (degrees) and whether they go round now.
	float BeaconTurn = 0.f;
	bool bBeacons = false;
	TArray<FSpot> Spots;
	UPROPERTY(Transient)
	TArray<TObjectPtr<USpotLightComponent>> Lights;   // (kept alive)
	void SetGlow(FGlass& G, float Lit);
};
