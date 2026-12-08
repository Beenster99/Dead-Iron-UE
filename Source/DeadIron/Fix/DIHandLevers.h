// Her levers worked by hand outside the cab, drawn as their own pieces that turn about their pivots when
// they are worked (0.5.0, the person: "the levers that I click on should move ... the levers were also
// those found on the side of an engine ... and the front of the winch"):
//   the lift pump's priming lever: strokes down and back up for every stroke of the primer;
//   the injection pump's stop lever: lies at run or stop as she has it, and rocks as a seized one is worked;
//   her winch's own control box at her front (Data/Fix/works.json winchBox): its lever goes back as she
//   winds in and forward as she pays out, whoever works it (the box, the cab's winch lever or U and Y).
// The swings are Sim/Fix/HandLevers (SimTest hand_levers_test); the bay test checks them on her
// (Vehicle/DIBayTest bay:engine-levers, bay:winch-box). On every machine but a dedicated server.
// Each is a modelled fitting (Look/DIFittings, Tools/fittings/blender_fittings.py: primerLever, stopLever,
// winchBox, winchBoxLever), its origin on its pivot and its arm along its z, turned about its y. Docs/Fix.md.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DIHandLevers.generated.h"

class UStaticMeshComponent;
class UDIFixComponent;
class ADITruck;

UCLASS(ClassGroup = (DeadIron))
class UDIHandLevers : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIHandLevers();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// How each stands now as drawn: the primer's and stop lever's swing (0..1, down), the winch box
	// lever's tilt (rad, + back for in).
	float PrimerSwing() const { return float(Primer.Swing); }
	float StopSwing() const { return float(Stop.Swing); }
	float WinchTilt() const { return float(BoxTilt); }
	// The knob of the winch box's lever, to look at and click (world, cm). False if she has no box.
	bool WinchKnob(FVector& Out) const;
	// The knob of the primer (true) or the stop lever (false) as drawn (world, cm).
	bool EngineKnob(bool bPrimer, FVector& Out) const;
	// The lever on her winch box as a hand on this machine holds it (-1, 0, 1), before the host says so.
	void SetLocalWinch(bool bHeld, int32 Dir)
	{
		bLocalHeld = bHeld;
		LocalDir = Dir;
	}

private:
	struct FArm
	{
		UStaticMeshComponent* Lever = nullptr;
		FVector Knob = FVector::ZeroVector;   // its knob's middle as drawn (world, cm)
		double Swing = 0;
	};
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Made;
	FArm Primer, Stop, BoxArm;
	UStaticMeshComponent* Box = nullptr;
	bool bBuilt = false;
	uint16 StrokesSeen = 0;
	uint8 WorksSeen = 0;
	double StrokeAge = -1, RockLeft = 0, RockPhase = 0;
	double BoxTilt = 0;
	bool bLocalHeld = false;
	int32 LocalDir = 0;
	bool bFirst = true;

	UDIFixComponent* Fix() const;
	void Build(ADITruck* T);
	UStaticMeshComponent* Shape(ADITruck* T, const TCHAR* Mesh);
	// The lever from Pivot along Dir (world unit), turning about Axis, its knob LengthCm out, as the arm stands.
	static void Pose(FArm& A, const FVector& Pivot, const FVector& Dir, const FVector& Axis, float LengthCm);
};
