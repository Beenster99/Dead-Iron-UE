// The physical cargo check, hands off, alone (Tools/cargo/cargo_test.ps1; Docs/Cargo.md "Loose on her" and
// "Ratchet straps"). -DICargoTest on the Estate; it logs "DI TEST PASS cargo:<step>" or "DI TEST FAILED
// cargo:<step>: why" and quits. -RenderOffScreen needs no screen.
//
//   stand    a Ranger stood in front of the player, settled on her wheels (a Chaos body)
//   load     two doors off a Ranger put in her bed (the cargo's packing), each a Chaos body lying loose on it,
//            its weight on her through Chaos (none on her sim's Cargo)
//   strap    the player given a ratchet strap; the second door strapped down: a Chaos joint to her body, the
//            strap out of the pack
//   shunt    she is shoved forward at 6 m/s from rest (as a hard tow or a crash would): the loose door slides on
//            her bed (15 cm or more, or off her) and the strapped one stays where it was strapped (within 8 cm)
//   unstrap  the strap undone: back in the player's pack, the joint gone
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "DICargoTest.generated.h"

class ADILoosePart;
class ADITruck;

UCLASS(NotPlaceable, Transient)
class ADICargoTest : public AActor
{
	GENERATED_BODY()

public:
	ADICargoTest();
	virtual void Tick(float DeltaSeconds) override;
	static bool IsAsked();

private:
	int32 Step = 0;
	double StepAge = 0.0, Age = 0.0, StillFor = 0.0;
	bool bDone = false, bAll = true;
	TWeakObjectPtr<ADITruck> Truck;
	TWeakObjectPtr<ADILoosePart> Loose, Strapped;
	FVector LooseWas = FVector::ZeroVector, StrappedWas = FVector::ZeroVector;   // (in her frame)
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	ADILoosePart* Door(const FVector& At, FName Part);
	FVector OnHer(const AActor* A) const;
	// On screen: a camera beside her bed looking down at the strapped door (the strap's look, Docs/Cargo.md).
	void LookAtBed();
};

UCLASS()
class UDICargoTestSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
};
