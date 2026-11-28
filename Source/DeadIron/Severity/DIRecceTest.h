// The recce and carrying check, hands off, two players on one PC (Tools/recce_test.ps1; Docs/Severity.md,
// Docs/Cargo.md). Each copy logs "DI TEST PASS recce:<step>" or "DI TEST FAILED recce:<step>: why" and quits.
//
//   -DIRecceTest=host    the host spawns this (replicated) when the world begins. It stands a Ranger and makes
//                        her a job of class 2 (carried parts), checks her class; the guest reports her a crane
//                        job, then carried parts; the host sees the report and that it is right; moves her
//                        found place away and checks the report stands; puts her right and sees the good
//                        report paid. Then it lays a door off a Ranger by the guest, who picks it up and puts
//                        it in the Ranger's bed (J's server call), sees it ride there, takes it out again; and
//                        puts it in a box trailer stood behind her with a door open. The host checks each
//                        step's state and the weight on the truck sim.
//   -DIRecceTest=guest   the guest's copy: everything it does goes through its own hands' server calls (the
//                        report through UDISeverityHands, the part through the workshop's and the cargo's
//                        hands), as its keys and the board's buttons send them, and it checks what it sees
//                        replicated.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIRecceTest.generated.h"

class ADILoosePart;
class ADITruck;
class APawn;

UCLASS(NotPlaceable, Transient)
class ADIRecceTest : public AActor
{
	GENERATED_BODY()

public:
	ADIRecceTest();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Host: spawns one if the command line asks (-DIRecceTest=host on a listen server).
	static void StartIfAsked(UWorld* World);

private:
	UPROPERTY(Replicated)
	int32 Phase = 0;
	UPROPERTY(Replicated)
	TObjectPtr<ADITruck> Truck;
	UPROPERTY(Replicated)
	TObjectPtr<ADITruck> Trailer;
	UPROPERTY(Replicated)
	TObjectPtr<ADILoosePart> Part;

	bool bHost = false, bGuest = false, bDone = false, bFailed = false;
	double Age = 0.0;

	struct FStep
	{
		FString Name;
		TFunction<bool(float)> Do;
		float Timeout = 30.f;
	};
	TArray<FStep> Steps;
	float StepAge = 0.f;
	void Add(const FString& Name, TFunction<bool(float)> Do, float Timeout = 30.f);
	void Wait(float Seconds);
	void RunSteps(float Dt);
	void Pass(const FString& Step);
	void Fail(const FString& Step, const FString& Why);
	void Quit();

	void HostSteps();
	void GuestSteps();
	APawn* HostPawn() const;
	APawn* GuestPawn() const;
	APawn* Me() const;
	// Host: stands the guest at a place (world, cm), facing it from where it was.
	void HostStandGuest(const FVector& At);
};
