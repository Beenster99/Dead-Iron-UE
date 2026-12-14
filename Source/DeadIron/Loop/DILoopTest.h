// The hands-off check of the game loop's groundwork, stage L0 (Docs/Loop.md): a truck's history, what it can do,
// and the tags its parts carry, on the host and as a co-op friend sees them. For Tools/loop_test.ps1 on the PC.
//
//   -DILoopTest           one copy, alone: the steps below
//   -DILoopTest=host      hosts and does the steps; stays until the guest has gone (or two minutes)
//   -DILoopTest=guest     joined: reads the host's truck as a friend would
//
// The steps (host or alone):
//   origin    a Ranger ordered at the shed as a rough runner (or as the board stands one): its history says bought, rough
//   caps      its capabilities worked out: a front winch, a tow rating, a payload, a wading depth
//   kiton     its snorkel put on: it wades deeper
//   kitoff    its snorkel taken off again: back as it was
//   tag       a part of its own taken off: the loose part carries the truck it came off, not a wreck's
//   reused    put back: its history says that place is reused
//   renewed   a new part of that place from the parts book put on instead: renewed
//   save      its history saved (the "loop" section) and read back over a wiped one: the same history
//   window    (stage L5) a rumoured wreck dealt with a weather window; the weather made its worst: its card says
//             shut and its offer is held on the board; a dry spell: open again; a bog frozen: the best time; the
//             shed radio reads its outlook
// The guest:
//   seehistory  the Ranger's history reads bought, with the renewed place, as the host's does
//   seecaps     the capabilities sent by the host are what the guest's own machine works out for it
//   seewindow   a wreck job's card carries its weather outlook, as the host wrote it
//
// Logs "DI TEST PASS loop:<step>" / "DI TEST FAILED loop:<step>: why", then "DI TEST PASS loop" and quits.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Loop/Window.h"
#include "Sim/Weather/EstateWeather.h"
#include "DILoopTest.generated.h"

class ADITruck;
class UDITeardownComponent;
class UDITruckLoop;

UCLASS(NotPlaceable, Transient)
class ADILoopTest : public AActor
{
	GENERATED_BODY()

public:
	ADILoopTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	enum class EMode : uint8 { Solo, Host, Guest };
	EMode Mode = EMode::Solo;
	int32 Step = 0;
	double StepAge = 0.0, Age = 0.0;
	bool bDone = false, bAll = true;
	TWeakObjectPtr<ADITruck> Truck;
	FString WantCondition;
	double Wade0 = 0.0;
	FName Part;
	TArray<FName> Tried;
	FString SavedText;
	bool bSeenHistory = false, bSeenCaps = false;
	// Stage L5's steps.
	int32 WindowStep = 0, WindowTries = 0, WreckDeal = 0;
	DeadIronLoop::EWindow WreckKind = DeadIronLoop::EWindow::None;
	DeadIronSim::FWeatherState Before;
	double HeldFrom = 0.0;
	void WindowSteps();

	UDITeardownComponent* Teardown() const;
	UDITruckLoop* Loop() const;
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	void HostSteps();
	void GuestWatch();
	// A light part of hers that goes back on once stripped, and that the parts book sells as its first place.
	FName PickPart();
};
