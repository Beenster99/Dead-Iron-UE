// A truck's crane or boom (Docs/VehicleUpgrades.md "Cranes and lifting", plan stage V5): the shed's
// overhead hoist (Hoist/DIOverheadHoist) with its runway made a boom. Its column turns on her (the slew),
// its boom runs out in stages (the hoist's trolley along its runway is the hook's reach from the column),
// and its hook goes up and down on its chain. Worked as the shed's hoist is, by its remote, which rests on
// her by the crane's base: taken out of its rest with her stood still, her stabiliser legs (if she has
// them) run out and let down onto the ground; put back, they come up.
//
//   Up / Down arrows (RT / LT)               held: the hook up / down
//   Left / Right arrows (LB + LT / RT)        held: the crane turns, its hook toward your left / right
//   Page Up / Page Down (LB + D-pad down /
//   LB + left stick click)                    held: the boom out / in
//   Left mouse (A)                            what the hook can do (an engine's lifting eye, a part, and on
//                                             a crane that rigs, a truck's bumper)
//
// What it lifts falls off with reach, and is less with no legs down (Sim/VehicleUpgrades/TruckCrane: the
// hoist's overload limiter refuses more). What hangs on the hook pulls her down where it hangs, through
// her own sim, so she leans; her legs down push her up at their feet.
//
// Made by the host's UDIVehicleUpgradeSubsystem for each crane upgrade on a truck, gone when it comes
// off. Its meshes are her upgrade's own moving meshes (vehicle.json `moving`, ADITruck::UpgradeRigs).
#pragma once

#include "CoreMinimal.h"
#include "Hoist/DIOverheadHoist.h"
#include "Sim/VehicleUpgrades/TruckCrane.h"
#include "DITruckCrane.generated.h"

class ADILoosePart;
class ADITruck;
class UStaticMeshComponent;

UCLASS()
class ADITruckCrane : public ADIOverheadHoist
{
	GENERATED_BODY()

public:
	ADITruckCrane();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	// Host: on Truck, the crane upgrade whose place is Part ("upg_loadingCrane").
	void HostMount(ADITruck* InTruck, FName InPart);
	ADITruck* Truck() const { return MountTruck; }
	FName Part() const { return MountPart; }

	// Its slew (degrees from straight back, + toward her right), the hook's reach (m from the column),
	// how far her legs are out and down (0 up .. 1 on the ground).
	float SlewDeg() const { return Slew; }
	float ReachM() const { return TrolleyX() / 100.f; }
	float LegsOut() const { return Legs; }
	bool LegsDown() const { return Legs >= 0.999f; }
	bool HasLegs() const { return bHasLegs; }
	// What it lifts where the hook is now (kg), and why it won't lift Kg there ("" if it will).
	float RatedNow() const { return RatedKg; }
	FString Refusal(float Kg) const;

	// (The hands-off check, ADIVehicleUpgradeTest) Its boom and hook set where asked at once.
	void HostTestSet(float InReachM, float InSlewDeg, float InChainM);
	// (The same) A loose part hung on its hook by its eye, as the hook's Use would; its legs wanted down
	// as if its controls were out of their rest.
	FString HostTestHang(ADILoosePart* L);
	void HostTestLegs(bool bDown) { bTestLegs = bDown; }

	// ADIOverheadHoist
	virtual void HostControl(int8 Travel, int8 Lift, int8 Turn = 0) override;
	virtual bool IsCrane() const override { return true; }
	virtual FVector TurnDir() const override;
	virtual bool CanRigTruck(const ADITruck* T) const override;
	virtual bool RemoteRest(FTransform& Out) const override;
	virtual void AddPulls(ADITruck* InTruck, DeadIronSim::TruckState& S, std::vector<DeadIronSim::OutsideForce>& Out) override;

protected:
	virtual void OnRep_Setup() override;
	virtual void BuildLook() override;
	virtual void Place() override;

private:
	UPROPERTY(ReplicatedUsing = OnRep_Mount)
	TObjectPtr<ADITruck> MountTruck;
	UPROPERTY(ReplicatedUsing = OnRep_Mount)
	FName MountPart;
	UPROPERTY(Replicated)
	float Slew = 0.f;
	UPROPERTY(Replicated)
	float Legs = 0.f;
	UPROPERTY(Replicated)
	float RatedKg = 0.f;
	UPROPERTY(Replicated)
	bool bHasLegs = false;

	UFUNCTION()
	void OnRep_Mount();

	// Its numbers (the upgrade's row) and her rig (what is on her, how worn).
	DeadIronVehicleUpgrades::CraneSpec Crane;
	DeadIronVehicleUpgrades::CraneRig Rig;
	FName LegsPart;
	double SlewV = 0.0;
	int8 TurnIn = 0;
	double TurnAge = 0.0;
	// Her legs' feet (her design frame about her centre of mass) run out, and where each was let down to
	// (world y, m): set as they reach the ground.
	std::vector<DeadIronSim::V3> Feet;
	std::vector<double> Heads;

	// The meshes that move: the column, boom and head turn with it (on this actor, at rest about its pin
	// with the crane straight back), the stages run out along the boom, the legs out from her and their
	// feet down (on her).
	struct FMover
	{
		TObjectPtr<UStaticMeshComponent> C;
		FTransform Rest;
		int32 Stage = 0;     // 0 fixed, 1.. a stage, -1 the head (with the last stage)
		int32 Side = 0;      // legs: +1 her left, -1 her right
		bool bFoot = false;
	};
	TArray<FMover> Movers, LegMovers;
	bool bMounted = false;
	bool bTestLegs = false;
	float Run = 0.f;   // the stages run out (m), as drawn
	// (Her own crane, the Drover's: no upgrade row, its numbers from her vehicle.json.) Its row as an
	// upgrade's for her rig's sums, its rest's slew, its boom's rise (degrees), whether its meshes are drawn
	// run out, and its falls' drop from the head as drawn.
	DeadIronVehicleUpgrades::Upgrade OwnRow;
	bool bOwn = false;
	double Stow = 0.0, PitchDeg = 0.0;
	bool bModelOut = false;
	double DrawnDrop = 0.0;

	void Mount();
	FTransform RestOnHer(double SlewDeg) const;   // this actor's place on her (relative to her)
	void HostRigNow();
	void HostLegs(float Dt);
	void PlaceMovers();
	void SpawnOwnRemote();
};
