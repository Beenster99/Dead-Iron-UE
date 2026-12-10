// LEAKS YOU CAN SEE (Docs/Leaks.md). One per game world, on every machine.
//
// Host:
//   - reads each truck's leaks off her sim (Sim/Leak RatesOf: the very rates her oil and water levels
//     fall by; her fuel filter's drain tap when it is open) and sends them (ADILeakState::Trucks);
//   - gathers what drips a drop at a time and lands it where it falls (straight down from where she
//     leaks, carried on by her speed): a puddle that grows while she stands, a trail of spots when she
//     drives (Sim/Leak PuddleField); puddles soak in and dry (slower in the rain), and are saved;
//   - takes anything else spilt (HostSpill: a drained sump with no tub under it, a tub poured out).
// Every machine (not a dedicated server):
//   - draws the puddles and each leak's bead and falling drops, from what the host sent, with the hand-authored
//     Niagara system NS_DIDrip (Docs/WorkshopFx.md): the bead and the drops let go are sent each frame, Niagara
//     flies, stretches and splashes them; the puddles are its spreading decals. Drops only near the camera.
//
// The hands-off check: -DILeakTest (Tools/leak_test.ps1) stands a Ranger with a weeping sump plug and a
// leaking radiator in front of the player, and checks the drops fall and the puddles grow under her
// engine and under her nose, at what they cost in frame time.
#pragma once

#include "CoreMinimal.h"
#include "Leak/DIOilLook.h"
#include "Sim/Leak/Drips.h"
#include "Sim/Leak/Puddles.h"
#include "Subsystems/WorldSubsystem.h"
#include "DILeakSubsystem.generated.h"

class ADILeakState;
class ADITruck;
class AActor;
class UNiagaraComponent;
class UMaterialInterface;

UCLASS()
class UDILeakSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDILeakSubsystem* Get(const UObject* WorldContext);
	// The numbers (Data/Leaks/leaks.json), loaded once.
	static const DeadIronLeak::LeakSpec& Spec();

	// Host only: Litres of a fluid spilt from From (world, cm): it falls straight down to the ground or the
	// floor (passing through Ignore, usually her truck) and runs into the puddle there, or makes one.
	// False off the host, or with no ground within 10 m below.
	static bool HostSpill(const UObject* WorldContext, const FVector& From, float Litres, DeadIronLeak::EFluid Fluid, const AActor* Ignore = nullptr);

	// Every machine: where a fluid leaves her (world, cm): the bottom of her sump (her engine without one),
	// of her radiator, of her fuel filter's bowl. False if she has no such place drawn.
	static bool LeakFrom(const ADITruck* Truck, DeadIronLeak::EFluid Fluid, FVector& Out);
	// Every machine: her leaks as the host sent them (litres a second).
	DeadIronLeak::LeakRates RatesOf(const ADITruck* Truck) const;
	// Every machine (Docs/OilLeaks.md): where her oil drips from, the foot of the run of the leak dripping
	// hardest (world, cm). False when none of her six oil leaks is dripping (her sump is then used).
	bool OilDripAt(const ADITruck* Truck, FVector& Out);
	// Every machine: the oil on her engine as the host sent it.
	DeadIronLeak::OilWet OilOn(const ADITruck* Truck) const;
	// Host: the rag on one of her engine's pieces (every run of oil over it wiped clean), the degreaser over
	// her whole engine. False if there was nothing on it.
	bool HostWipe(ADITruck* Truck, FName Part);
	bool HostDegrease(ADITruck* Truck);

	// Every machine: the puddles as sent (count; litres of a fluid lying within RadiusCm of a point).
	int32 NumPuddles() const;
	float LitresNear(const FVector& At, float RadiusCm, DeadIronLeak::EFluid Fluid) const;
	// Drops and beads drawn this frame, and drops let go in all (the check and the log).
	int32 DropsShown() const { return DropsNow; }
	// The authored system drawing them (null when it's missing).
	UNiagaraComponent* DripSystem() const { return DripFx; }
	int32 DropsReleased() const { return int32(Released); }

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// The save: the host's puddles as text, and back.
	FString HostSaveText() const;
	void HostLoad(const FString& Text);

private:
	bool IsHost() const;
	void FindState();
	void HostStep(float Dt);
	void HostPublish();
	bool HostLand(const FVector& From, const FVector& Velocity, float Litres, DeadIronLeak::EFluid Fluid, const AActor* Ignore);
	bool GroundBelow(const FVector& From, const AActor* Ignore, FHitResult& Hit) const;
	void MakeFx();
	void DrawPuddles();
	void DrawDrops(float Dt);
	bool EyeAt(FVector& Out) const;
	void TestStep(float Dt);
	void DrawOil(float Dt);
	void HostGiveHands();
	void OilTestStep(float Dt);

	UPROPERTY() TObjectPtr<ADILeakState> State;
	UPROPERTY() TObjectPtr<AActor> Drawn;
	UPROPERTY() TObjectPtr<UNiagaraComponent> DripFx;
	int32 PuddlesDrawn[DeadIronLeak::FluidCount] = {0, 0, 0, 0};

	// ---- host ----
	TUniquePtr<DeadIronLeak::PuddleField> Field;
	struct FHostTruck
	{
		double Gathered[DeadIronLeak::FluidCount] = {0, 0, 0, 0};
		// (Docs/RunningGear.md) Gear oil from a half shaft's seal or a damper, and brake fluid from a hose,
		// gathered at each wheel until a drop falls.
		double GearOil[6] = {0, 0, 0, 0, 0, 0}, BrakeFluid[6] = {0, 0, 0, 0, 0, 0};
		// Water on her body after rain or a ford (litres) running off her once out of the rain, gathered until
		// a drop falls, and which of her drip spots it falls from next.
		double Water = 0, WaterGathered = 0, WaterRate = 0;
		int32 WaterSpot = 0;
	};
	// Host: the water still on her body and running off it (Docs/Leaks.md "Water off a wet truck").
	double HostBodyWater(ADITruck* T, FHostTruck& H, float Dt);
	// Every machine: the spots under her where water runs off her body (behind each wheel, the arch's lip).
	static int32 WaterSpots(const ADITruck* T, TArray<FVector>& Out);
	TMap<TWeakObjectPtr<ADITruck>, FHostTruck> Hosted;
	double DryClock = 0, PublishClock = 0, LogClock = 0;
	uint32 PublishedVersion = ~0u;

	// ---- every machine ----
	struct FDripping
	{
		DeadIronLeak::DripSource Source[DeadIronLeak::FluidCount];
		float GroundZ[DeadIronLeak::FluidCount] = {0, 0, 0, 0};
		float GroundClock = 0;
	};
	TMap<TWeakObjectPtr<ADITruck>, FDripping> Dripping;
	uint32 DrawnRevision = ~0u;
	FBox PuddleBox = FBox(EForceInit::ForceInit); // around the puddles last drawn (world, cm)
	int32 DropsNow = 0, DropsDrawnLast = 0;
	uint32 Released = 0;
	bool bSaidHello = false;

	// ---- the oil on her engines (Docs/OilLeaks.md) ----
	TMap<TWeakObjectPtr<ADITruck>, FDIOilDrawn> OilDrawn;
	double LastClockHours = -1.0;
	FDelegateHandle SpawnedHandle;
	TArray<TWeakObjectPtr<AActor>> Arrived;

	// ---- the check (-DILeakTest) ----
	bool bTest = false, bTestDone = false, bTestOk = true;
	double TestAge = 0, TestDealtAt = -1;
	FVector TestFuelAt = FVector::ZeroVector;
	TWeakObjectPtr<ADITruck> TestTruck;
	TArray<float> TestTimes;
	int32 TestMostDrops = 0;
	// (-DIOilTest: a weeping rocker cover drawn wet down her engine, wiped by the rag, cleaned by the degreaser.)
	bool bOilTest = false, bOilTestDone = false, bOilTestOk = true;
	double OilTestAge = 0;
	int32 OilTestStage = 0;
	TWeakObjectPtr<ADITruck> OilTestTruck;
};
