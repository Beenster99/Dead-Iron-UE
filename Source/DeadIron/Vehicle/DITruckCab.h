// Her cab light, her windscreen wipers and the rain on her screen (Docs/CabLightsWipers.md; the person, 7 Dec
// 2026: "Please add internal cabin lights and a switch for each vehicle. Add rain effects on the windscreen and
// working windscreen wipers"). Added to every ADITruck by her Build; every machine draws it from her controls as
// they arrive (ADITruck::ShownControls), so everyone sees her light and her wipers.
//
//   Cab light  a small square lamp under her cab roof over the seats (Data/Vehicles/cab_lights.json, from
//              Tools/vehicles/cab_lights.py), lit by its CAB LIGHT switch on her dash with her master switch
//              on: a warm point light filling her cab and its lens glowing.
//   Switches   CAB LIGHT and WIPERS on her dash (Data/Vehicles/cabs.json): a plate with a toggle that flips up
//              when on; a left click throws each (ADITruck::PressCabControl).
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
	bool HasLamp() const { return Lamp != nullptr; }

	static constexpr float LightLumens = 140.f;      // (an old cab's dome lamp: a 10 W festoon bulb)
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

	// The switches: plate and toggle each, the toggle leant about its hinge.
	struct FSwitch
	{
		FString Id;
		TWeakObjectPtr<UStaticMeshComponent> Toggle;
		FVector Foot = FVector::ZeroVector;     // where it stands on its plate (her root's frame)
		FVector Square = FVector::UpVector;     // square out of the plate, towards the driver
		FVector Hinge = FVector::ForwardVector;
		int8 Shown = -1;
	};
	TArray<FSwitch> Switches;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> SwitchMeshes;   // (kept alive)
	void AddSwitch(const FString& Id, const DeadIronSim::V3& At, const DeadIronSim::V3& Eye);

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

	// A design-frame point or direction (cabs.json: x right, y up, -z forward) in her root's frame, and a glTF
	// (vehicle.json) one in the world.
	FVector Local(const DeadIronSim::V3& Design) const;
	FVector GltfWorld(const DeadIronSim::V3& P) const;
	FVector GltfWorldDir(const DeadIronSim::V3& D) const;
};
