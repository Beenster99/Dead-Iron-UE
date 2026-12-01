// The hands-off check of the special machines' faults (fault-finding stage D5, Docs/Diagnosis.md "Special
// machines (D5)"), for Tools/machine_test.ps1 on the PC: the game alone on a map, -DIMachineTest. A Thane,
// a Ranger and a Sixty are ordered to the bays; on each a fault is set on her part, seen as a player sees it
// (Fix/DIMachineLook's readings, never her fault list), and mended through the player's own hands
// (Fix/DIMachineHands' host calls, as their clicks ask). Each step logs "DI TEST PASS machines:<step>" or
// "DI TEST FAILED machines:<step>: why"; it ends "DI TEST PASS machines" and quits.
//
//   (Each truck is sent away before the next is ordered: the shed's yard on the Estate has room for few.)
//   models     every spare has its own model (Data/Tools/<id>, Tools/tools/blender_machine_spares.py), and
//              the fault sounds are imported (the extra layers: the old sounds aren't touched)
//   thane      a Thane in a bay, her tracks on and tight, her sprockets square
//   sprocket   a worn sprocket's teeth seen hooked; a sprocket ring carried to it and fitted: square
//   tensioner  a leaking tensioner weeps and her track hangs slack; a new one fitted and taken up with the
//              torque wrench: a few centimetres of sag
//   thrown     a thrown track seen off in one piece; its tensioner slackened with the torque wrench
//   wheels     a seized road wheel's hub hot; penetrating oil from the oil can into that side's hubs
//   winch      a Ranger with a sheared shear pin: her drum stands still; a new pin fitted: it turns
//   trailer    a Sixty with green pins: her lamps don't pass; a new plug fitted: they do; a worn towing
//              eye clunks, a new one is tight
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIMachineTest.generated.h"

class ADICharacter;
class ADITruck;
class UDIMachineLook;

UCLASS(NotPlaceable, Transient)
class ADIMachineTest : public AActor
{
	GENERATED_BODY()

public:
	ADIMachineTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	int32 Step = 0;
	double StepAge = 0.0;
	bool bDone = false, bAll = true;
	TWeakObjectPtr<ADITruck> Thane, Ranger, Sixty;

	ADICharacter* Player() const;
	// The player stood by a place of hers (a metre out from it, facing it).
	bool StandBy(UDIMachineLook* L, FName Place);
	// A spare into the player's hands, and fitted at Place through their hands: the hands' answer.
	FString Fit(UDIMachineLook* L, FName Item, FName Place);
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
};
