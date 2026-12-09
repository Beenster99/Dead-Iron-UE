// The hands-off check of the Scout's diesel conversion (Docs/DieselConversion.md), for Tools/diesel_test.ps1
// on the PC: the game alone on a map, -DIDieselTest. A Scout is ordered to the bay. Each step logs
// "DI TEST PASS diesel:<step>" or "DI TEST FAILED diesel:<step>: why"; it ends "DI TEST PASS diesel" and quits.
//
//   models     the conversion's parts are drawn (diesel engine, injection pump, four glow plugs, diesel lift
//              pump and filter), off her as she comes; she is a petrol four to the sim and the fixing
//   refused    a glow plug won't go in while her spark plug is in that hole (one in instead of the other)
//   convert    the diesel engine and its parts in her (as a saved game's converted truck is put back): her
//              own engine, carburettor, spark plugs and petrol pumps off, drawn so
//   tuning     her sim is now a diesel four with glow plugs and an injection pump; the fixing agrees
//   runs       she starts on the diesel and runs: the conversion contract's goal holds
//   wrongfuel  a glow plug out, a spark plug offered to that cylinder is refused (the other fuel's); the glow
//              plug back in and done up, the goal holds again
//   back       her own petrol engine back in: a petrol four again
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIDieselTest.generated.h"

class ADILoosePart;
class ADITruck;
class UDITeardownComponent;

UCLASS(NotPlaceable, Transient)
class ADIDieselTest : public AActor
{
	GENERATED_BODY()

public:
	ADIDieselTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	int32 Step = 0;
	double StepAge = 0.0;
	bool bDone = false, bAll = true;
	bool bBackSet = false;   // (her own engine put back, at the "back" step)
	TWeakObjectPtr<ADITruck> Scout;

	UDITeardownComponent* Teardown() const;
	ADILoosePart* NewPart(FName Place, float Kg);
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
};
