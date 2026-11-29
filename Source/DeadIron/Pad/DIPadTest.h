// The controller check, hands off, in the packaged game or the editor (-DIPadTest; Tools/pad_test.ps1).
// It plays with a pad the way a player would, sending a pad's sticks and buttons through the same door
// a real pad's come in by (the platform's message handler, into Slate, the viewport and the player's
// input), so it proves the whole way from a pad to the game except the pad's own wires:
//   pad:title        A on the title's menu does what a click does (and B goes back)
//   pad:walk, run    the left stick walks; pushed right over, runs
//   pad:look         the right stick turns the view
//   pad:jump         X jumps
//   pad:crouch       the right stick's click crouches, and again stands
//   pad:menu         Menu opens the Esc menu and B shuts it
//   pad:help         D-pad up opens the help and B shuts it
//   pad:board        Y at her door gets in (needs a truck within 100 m; skipped without one)
//   pad:pedal        RT is the accelerator
//   pad:handbrake    B is the handbrake
//   pad:gears        LB tapped is gear down, RB gear up
//   pad:lb-combo     LB + A held is the starter, and is not also gear down
//   pad:out          Y gets out
//   pad:playstation  a DualSense or DualShock 4 plugged in is being read (skipped when none is)
// Each logs "DI TEST PASS <step>" or "DI TEST FAILED <step>: why"; then "DI TEST PASS pad" or
// "DI TEST FAILED pad" and the game quits. Docs/Controller.md.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIPadTest.generated.h"

UCLASS(NotPlaceable, Transient)
class ADIPadTest : public AActor
{
	GENERATED_BODY()

public:
	ADIPadTest();
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	// Spawns one if -DIPadTest is on the command line (bTitle: the game mode shows the title).
	static void StartIfAsked(UWorld* World, bool bTitle);

private:
	bool bTitle = false;
	bool bDone = false, bAnyFailed = false;
	int32 Phase = 0;
	double Age = 0.0, T = 0.0;        // since start, since this phase began
	FString TitlePage;
	float Yaw0 = 0.f, Pitch0 = 0.f, MaxSpeed = 0.f;
	bool bCab0 = false;
	int32 Gear0 = 0;
	bool bHand0 = false, bSawStarter = false;
	TWeakObjectPtr<class ADITruck> Truck;
	// Pad controls held down by the check, let go at the end whatever happens.
	TMap<FName, float> Sticks;
	TSet<FName> Down;

	void Next();
	void Pass(const FString& Step);
	void Fail(const FString& Step, const FString& Why);
	void Finish();
	// The pad, as the platform sends a real one's.
	void Press(const FName& Key);
	void Release(const FName& Key);
	void Tap(const FName& Key);       // down now, up after a few frames
	void Stick(const FName& Axis, float V);
	void LetGoAll();
	TArray<TPair<FName, int32>> Taps;  // keys to let go of, and in how many frames
	void SendHeld();
};
