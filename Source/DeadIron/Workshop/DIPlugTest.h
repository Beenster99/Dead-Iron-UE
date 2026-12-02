// The hands-off check of spark and glow plugs (Docs/SparkPlugs.md), for Tools/plug_test.ps1 on the PC: the
// game alone on a map, -DIPlugTest. A Scout (petrol) and a Ranger (diesel) are ordered to the bay. Each step
// logs "DI TEST PASS plugs:<step>" or "DI TEST FAILED plugs:<step>: why"; it ends "DI TEST PASS plugs" and quits.
//
//   models      the Scout has four spark plugs and her carburettor, the Ranger six glow plugs, all drawn
//   screwout    one of the Scout's plugs, fouled, screwed out with the torque wrench: the sim knows it's out
//   takeoff     lifted off as a loose part that carries its fault ("Spark plug (fouled)"); her hole is clean
//   fitnew      a new plug from the parts book (no record) in the player's hands; looking at her engine, one
//               left mouse click puts it in the empty hole (the real hands, as a person would)
//   screwdown   screwed down with the torque wrench: every plug in and none fouled
//   glow        the same on the Ranger's glow plug, from one kind's to another's hole (the host's calls)
#pragma once

#include "CoreMinimal.h"
#include "Game/DIKeys.h"
#include "GameFramework/Actor.h"
#include "DIPlugTest.generated.h"

class ADICharacter;
class ADILoosePart;
class ADITruck;
class UDITeardownComponent;
class UDIWorkshopHands;

UCLASS(NotPlaceable, Transient)
class ADIPlugTest : public AActor
{
	GENERATED_BODY()

public:
	ADIPlugTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	int32 Step = 0;
	double StepAge = 0.0;
	bool bDone = false, bAll = true;
	TWeakObjectPtr<ADITruck> Scout, Ranger;
	TWeakObjectPtr<ADILoosePart> Part;
	TWeakObjectPtr<ADILoosePart> Lead;   // (plug 1's lead, pulled off its plug first: Docs/EngineFaults.md)
	TSet<EDIKey> Held;
	TArray<TPair<EDIKey, int32>> Taps;

	ADICharacter* Player() const;
	UDIWorkshopHands* Hands() const;
	static UDITeardownComponent* TeardownOf(ADITruck* T);
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	void Key(EDIKey K, bool bDown);
	void Tap(EDIKey K);
	// Stands the player beside her engine, looking at Place.
	bool LookAtPlace(ADITruck* T, FName Place, FString& Why);
};
