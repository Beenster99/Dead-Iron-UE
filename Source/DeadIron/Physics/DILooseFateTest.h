// Breakage and floating, hands off, alone (Tools/physics/loose_fate_test.ps1; Docs/Physics.md "Breakage" and
// "Floating"). -DILooseFateTest on the Estate; it logs "DI TEST PASS fate:<step>" or "DI TEST FAILED fate:<step>:
// why" and quits. -RenderOffScreen needs no screen.
//
//   drop     beside the player: a Ranger's lamp dropped from 1.5 m, her door from 2.5 m, her engine from 3 m, a
//            charged pair of batteries from 2 m, a full jerry can of diesel thrown down from 5 m, and a lamp put
//            down from 10 cm
//   broken   the dropped lamp is smashed (and won't go back on), the door dented, the engine's casing cracked
//            (an oil leak), the batteries lost charge, the jerry can's seam split and it is running out; the lamp
//            put down gently is whole
//   ford     the player taken to the yard's ford; a plank, an empty jerry can, a Ranger's wheel and her gearbox
//            dropped in from 1 m above the water, upstream of the ford's middle
//   float    after 20 s: the plank, the can and the wheel ride at the surface and the plank and can have drifted
//            downstream (where the water runs); the gearbox lies on the bed within 1.5 m of where it went in
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "DILooseFateTest.generated.h"

class ADIKitItem;
class ADILoosePart;
class ADITruck;

UCLASS(NotPlaceable, Transient)
class ADILooseFateTest : public AActor
{
	GENERATED_BODY()

public:
	ADILooseFateTest();
	virtual void Tick(float DeltaSeconds) override;
	static bool IsAsked();

private:
	int32 Step = 0;
	double StepAge = 0.0, Age = 0.0;
	bool bDone = false, bAll = true;
	TWeakObjectPtr<ADITruck> Truck;
	TWeakObjectPtr<ADILoosePart> Lamp, GentleLamp, Door, Engine, Wheel, Gearbox;
	TWeakObjectPtr<ADIKitItem> Batteries, Jerry, Plank, EmptyCan;
	float BatteriesWas = 0.f, JerryWas = 0.f;
	FVector FordAt = FVector::ZeroVector, Downstream = FVector::ZeroVector, GearboxIn = FVector::ZeroVector;
	FVector PlankIn = FVector::ZeroVector, CanIn = FVector::ZeroVector;
	double SurfaceZ = 0.0, CurrentMs = 0.0;
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	ADILoosePart* Part(FName Name, const FVector& Mid, float Kg);
	bool FindFord();
};

UCLASS()
class UDILooseFateTestSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
};
