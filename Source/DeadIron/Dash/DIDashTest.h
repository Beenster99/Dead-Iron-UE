// The cab dials' and driving panel's hands-off check (-DIDashTest; Tools/dash/dash_test.ps1), in the packaged
// game or the editor as a game, on the estate. It plays the player's own character:
//   dash:fitted    a Ranger stood beside him has her five dials and three lamps on her dash
//   dash:panel     in her seat, the HUD's panel is in the middle at the bottom and says N, HIGH, 2WD, OPEN, ON
//   dash:switches  her range, front axle, diff lock and handbrake thrown: it says LOW, 4WD, LOCKED, OFF
//   dash:mouse     the range lever held with the mouse and dragged back: LOW; the wheel held and dragged right: steering right
//   dash:door      looking at her driver's door from the seat, a click opens it and the next shuts it (Docs/CabDoors.md)
//   dash:volts     the master switch on: the faces lit, the volts needle up (a healthy 24 V)
//   dash:revs      started: the rev counter's and oil gauge's needles up off their stops, in the cab
//   dash:outside   from behind her: the panel still says what she is in, still centred
//   dash:chase     the camera turned round her comes back behind her a few seconds after it is left
// Pictures go to Saved/DashTest (the dash from the seat, master on and running; the panel from behind).
// Each step logs "DI TEST PASS <step>" or "DI TEST FAILED <step>: why"; "DI TEST PASS dash" at the end.
// Started by UDIDashSubsystem when -DIDashTest is on the command line (host or standalone).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIDashTest.generated.h"

class ADICharacter;
class ADITruck;

UCLASS(NotPlaceable, Transient)
class ADIDashTest : public AActor
{
	GENERATED_BODY()

public:
	ADIDashTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);
	static constexpr double Timeout = 150.0;

private:
	enum class EStep : uint8 { Settle, Truck, Seat, Panel, Switches, Mouse, Levers, Door, Volts, Revs, Outside, Chase, Done };
	EStep Step = EStep::Settle;
	double Age = 0.0, StepAge = 0.0;
	bool bDone = false, bShot = false;
	TWeakObjectPtr<ADICharacter> Me;
	TWeakObjectPtr<ADITruck> Truck;

	void Next(EStep S);
	void Pass(const FString& Name);
	void Fail(const FString& Name, const FString& Why);
	void Quit();
	void Shot(const FString& Name);
	// The panel's cells as said, and whether they hold each of these.
	bool PanelSays(const TArray<FString>& Want, FString& Why) const;
	bool PanelCentred(FString& Why) const;
	void LookAtDial(int32 Dial);
	void LookAtDesign(const FVector& World);
	int32 Sub = 0;
	// Her levers' meshes' turn before they were worked (Levers step), and the range lever's before the mouse took it.
	TMap<FString, FQuat> LeverBefore;
	FQuat RangeBefore = FQuat::Identity;
	bool bRangeLever = false;
	// How far (rad) her lever's mesh has swung from Before (-1: no such lever).
	float Swung(const class ADITruck* T, const FString& Id, const FQuat& Before) const;
};
