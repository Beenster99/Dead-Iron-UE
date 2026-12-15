// Her cab light, her windscreen wipers and the rain on her screen (Docs/CabLightsWipers.md; the person, 7 Dec
// 2026: "Please add internal cabin lights and a switch for each vehicle. Add rain effects on the windscreen and
// working windscreen wipers"). Added to every ADITruck by her Build; every machine draws it from her controls as
// they arrive (ADITruck::ShownControls), so everyone sees her light and her wipers.
//
//   Cab light  a small pressed steel dome lamp under her cab roof over the seats (Data/Vehicles/cab_lights.json,
//              from Tools/vehicles/cab_lights.py; the model Tools/fittings/blender_fittings.py cabLamp), lit by
//              its CAB LIGHT switch on her dash with her master switch on: a warm point light filling her cab and
//              its lens glowing.
//   Switches   CAB LIGHT and WIPERS on her dash (Data/Vehicles/cabs.json) are her own dash's moving switches
//              (lever_cabLight, lever_wipers: Docs/CabInteriors.md, drawn by ADITruck::DrawLevers); a left
//              click throws each (ADITruck::PressCabControl).
//   Wipers     wiperL and wiperR (parts of their own: Tools/vehicles/wipers.py, Data/Vehicles/_wipers) swing
//              to and fro about their spindles while the WIPERS switch and her master switch are on; switched
//              off, they finish the stroke and park. A wiper taken off her (the teardown) is just not there.
//   Rain       out in the rain her screen gets wet in seconds (under a roof it dries off), drops landing on it
//              (Tools/vehicle_look/screen_rain.hlsl on her glass); each blade sweeps a clean fan that fills
//              again, quicker the harder it rains and the faster she goes. Only trucks near the camera.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Sim/Vehicle/CabKit.h"
#include "DITruckCab.generated.h"

class ADITruck;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

UCLASS(ClassGroup = (DeadIron))
class UDITruckCab : public UActorComponent
{
	GENERATED_BODY()

public:
	UDITruckCab();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// As drawn now (for the hands-off checks).
	bool LightLit() const { return bLit; }
	bool WipersRunning() const { return Motor.bRunning; }
	float WiperSwing() const { return Swung; }   // 0 parked .. 1 at the top of the stroke
	int32 Wipers() const { return Defs.Num(); }
	float ScreenWet() const { return float(Wet); }
	// The inside of her cab, for what must not fall in it (the rain's splashes: her glass isn't in the scene's depth):
	// the foot and the head of her windscreen in the middle and behind her hindmost seat, in the world. False with
	// no windscreen in.
	bool Inside(FVector& Foot, FVector& Head, FVector& Back) const;
	// The front of her roof's top, in the world, while her roof is on (her rain roof's: a cab-forward truck's roof
	// reaches past her windscreen's head, and the rain must not fall inside it there either). False with no roof.
	bool RoofFront(FVector& Front) const;
	bool HasLamp() const { return Lamp != nullptr; }

	static constexpr float LightLumens = 10.f;       // (an old cab's dome lamp: what a 5 W festoon bulb gets out past its housing and an old lens)
	static constexpr float LightKelvin = 4000.f;     // (as it looks with the eye half used to it, in a picture white at 6,500 K)
	static constexpr float LightReachCm = 320.f;
	static constexpr float ShowWithinCm = 6000.f;    // the rain is drawn on trucks this near the camera

private:
	ADITruck* Truck() const;
	bool Setup();
	bool bSetUp = false;
	float SetupWait = 0.f;
	bool bLit = false;
	float Swung = -1.f;

	// The lamp.
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Lamp;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> LampLens;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Light;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LensLook;

	// The wipers.
	struct FWiper
	{
		DeadIronSim::WiperDef Def;
		FName Part, Pane;
		FQuat Rest = FQuat::Identity;   // its part's rotation as placed
		bool bRest = false;
	};
	TArray<FWiper> Defs;
	DeadIronSim::CabKit::Motor Motor;
	void ShowWipers(ADITruck* T, bool bRun, float Dt);

	// The rain on her glass: each screen pane's glass slot.
	struct FPane
	{
		FName Part;
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		int32 Slot = INDEX_NONE;
		TWeakObjectPtr<UMaterialInstanceDynamic> Look;
	};
	TArray<FPane> Panes;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Looks;   // (kept alive)
	double Wet = 0.0;
	// (Snow, Docs/Weather.md) Mist inside her glass and snow on it, 0..1 (Sim/Vehicle/CabKit).
	double Mist = 0.0, ScreenSnow = 0.0;
	bool bColdShown = false;
	bool bCovered = false;
	float CoverWait = 0.f;
	bool bRainShown = false;
	void ShowRain(ADITruck* T, float Dt);

	// Her roof to the rain: a thin box on the top of her roof part, answering only to Visibility traces (the
	// weather's cover picture comes down with one, ADIWeatherFx::TickCover), on while her roof is. Her parts ignore
	// Visibility (ADITruck::PartFilter), so the cover picture found only her Body box, whose top is her body's
	// touching points' (Data/Sim/Vehicles/<kind>.json body.points), 15 to 20 cm under her outer roof on the Carrier,
	// Ranger, Gunner, Colossus, Drover and Wayfarer: the rain fell inside her roof, between its skin and its lining,
	// and showed through the lining's rust holes (the Carrier, 15 Dec 2026).
	UPROPERTY(Transient) TObjectPtr<class UBoxComponent> RainRoof;
	TWeakObjectPtr<UStaticMeshComponent> RainRoofOf;
	void MakeRainRoof(ADITruck* T);
	void ShowRainRoof();

	// A design-frame point or direction (cabs.json: x right, y up, -z forward) in her root's frame, and a glTF
	// (vehicle.json) one in the world.
	FVector Local(const DeadIronSim::V3& Design) const;
	FVector GltfWorld(const DeadIronSim::V3& P) const;
	FVector GltfWorldDir(const DeadIronSim::V3& D) const;
};
