// Stage 3's exit test, hands off, two players on one PC (Tools/fix_test.ps1): the host and a guest find,
// fix and start a truck in each of the yard's three conditions and after a ford, then drive her out. Each copy logs
// "DI TEST PASS <step>" or "DI TEST FAILED <step>: why" and quits at the end.
//
//   -DIFixTest=host    the host spawns this (replicated) when the yard begins. For each condition in turn
//                      (batteries, fuel, stop, forded) it deals the first truck that condition, puts both players
//                      by her, and on foot opens her bonnet, draws the dipstick and looks in the radiator
//                      (oil and water are sound in all three); gets in and shows she won't start; then
//                      hands her to the guest and waits. In the first round it also lets her front left tyre
//                      down with the foot pump's release (fix:pump:let-down) and pumps it back (fix:pump:pumped-up). When the guest says she's fixed, it starts her,
//                      and on the last drives her out 8 m or more.
//   -DIFixTest=guest   the guest's copy of it diagnoses from what it can see and hear of her, through its
//                      own hands, as a player would (the multimeter on her terminals, the bleed screw
//                      cracked and the primer pumped), says what it found, fixes it with the bench's
//                      things (the booster pack; a jerry can and bleeding the line; penetrating oil on the
//                      stop lever and working it free; after a ford the dispersant on her starter, the
//                      bowl drained, bled, her injectors cracked for the host to turn her over, then done
//                      up) and tells the host.
//
// Everything the guest does goes through its own hands' and kit's server calls, the same as its keys
// send, so the host checks each as it would a player's.
#pragma once

#include "CoreMinimal.h"
#include "Fix/DIFixTypes.h"
#include "GameFramework/Actor.h"
#include "DIFixTest.generated.h"

class ADIKitItem;
class ADITruck;
class APawn;
class UDIFixComponent;
class UDIFixHands;
class UDIKitComponent;

UCLASS(NotPlaceable, Transient)
class ADIFixTest : public AActor
{
	GENERATED_BODY()

public:
	ADIFixTest();
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Host: spawns one if the command line asks (-DIFixTest=host on a listen server).
	static void StartIfAsked(UWorld* World);
	// Host: the guest says what it found and that she is fixed (UDIFixHands::ServerTestReport).
	void HostReport(int32 InRound, const FString& Found);

	static const TCHAR* const Conditions[4];
	static constexpr int32 Rounds = 4;

private:
	// ---- replicated ----
	// The round (0..3: Conditions), 4 when all are done; and whether she is the guest's to work on now.
	UPROPERTY(Replicated)
	int32 Round = -1;
	UPROPERTY(Replicated)
	bool bGuestsTurn = false;
	// The forded round's second leg: 1 once the host has turned her over with the injectors cracked.
	UPROPERTY(Replicated)
	int32 Leg = 0;

	double Age = 0.0, PhaseAge = 0.0;
	bool bFailed = false, bQuitting = false;
	void Pass(const FString& Step);
	void Fail(const FString& Step, const FString& Why);
	void Quit();

	// A list of steps, each run every frame until it says it is done.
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
	// The host at her battery locker: the door, the meter's screen and probes (R 0).
	void MeterOnBatteries(const FString& Tag);
	void Call(const FString& Name, TFunction<void()> Do);
	void RunSteps(float Dt);

	// ---- host ----
	int32 Reported = -1;
	FString GuestFound;
	bool bHostBusy = false;
	FVector DriveFrom = FVector::ZeroVector;
	void TickHost();
	void HostRound(int32 R);
	void HostPlace();
	APawn* HostPawn() const;
	APawn* GuestPawn() const;

	// ---- guest ----
	int32 Started = -1;
	float GuestVolts = 0.f;
	// Her front left tyre's pressure before the foot pump let it down (the pump steps).
	float PumpWas = 1.f;
	EDIBleedSeen GuestBleed = EDIBleedSeen::Hard;
	uint16 LastStrokes = 0;
	float Clock = 0.f;
	void TickGuest();
	void GuestRound(int32 R);
	void GuestFix(int32 R, const FString& Found);

	ADITruck* TheTruck() const;
	UDIFixComponent* Fix() const;
	APawn* Me() const;
	UDIFixHands* Hands() const;
	UDIKitComponent* Kit() const;
	ADIKitItem* Nearest(FName Kind) const;
	// Host: a cap of hers off, taken in hand and screwed back on (Fix/DIFillerCap).
	void HostCapOn(EDIServicePoint P);
	// What a pour showed (the can tipped over the filler, the stream into it): Kit/DIFluidCan.
	bool bSawPour = false, bSawStream = false;
};
