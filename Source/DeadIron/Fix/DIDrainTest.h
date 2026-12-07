// The hands-off check of oil changes and coolant flushes (Docs/OilChange.md), for Tools/drain_test.ps1 on
// the PC: the game alone on a map, -DIDrainTest. A Ranger is ordered to the bay with spent oil and coolant.
// Each step logs "DI TEST PASS drain:<step>" or "DI TEST FAILED drain:<step>: why"; it ends
// "DI TEST PASS drain" and quits.
//
//   models    her sump plug is drawn, her radiator's tap is drawn shut, the dipstick's oil says change it
//   tub       a drain tub (as the parts book delivers it: empty) carried and put down at the orange square
//             on the floor under her sump plug, as a player does; it settles where it was put
//   undo      the sump plug undone with the torque wrench: her oil runs out, a stream is drawn
//   caught    she drains dry into the tub, every litre caught, nothing spilt
//   refill    the plug done up, fresh oil poured in: her oil is clean
//   tip       the tub in the player's hands, tipped into the waste drum (the real hands' call): the drum has it
//   van       the drum by the delivery spot: the parts van takes the waste
//   spill     her radiator's tap opened by hand with no tub under it: coolant runs out and is spilt
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIDrainTest.generated.h"

class ADICharacter;
class ADIDrainTub;
class ADIKitItem;
class ADITruck;
class UDIFixComponent;

UCLASS(NotPlaceable, Transient)
class ADIDrainTest : public AActor
{
	GENERATED_BODY()

public:
	ADIDrainTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	int32 Step = 0;
	double StepAge = 0.0;
	bool bDone = false, bAll = true, bSawStream = false, bLaid = false;
	int32 Tries = 0;
	bool bStepped = false;   // drain:tub: this spot's one step nearer or further taken
	double BestOff = 1e9;   // drain:tub: the nearest the square came to the plug, and from where
	FString BestFrom;
	FVector TubLaidAt = FVector::ZeroVector;
	float OilWas = 0.f, TubHad = 0.f;
	TWeakObjectPtr<ADITruck> Ranger;
	TWeakObjectPtr<ADIDrainTub> Tub, Drum;

	ADICharacter* Player() const;
	UDIFixComponent* Fix() const;
	// The ground under a point (world, cm), or the point itself if there's none.
	FVector Ground(const FVector& Above) const;
	// Lays a kit thing at rest standing on the floor there.
	void StandOn(ADIKitItem* K, const FVector& Floor) const;
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
};
