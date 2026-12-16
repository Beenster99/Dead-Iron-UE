// The pressure washer's hands-off check (Docs/Washer.md), for Tools/washer/wash_test.ps1 on the PC: the game alone
// on a map with a shed, -DIWashTest. Each step logs "DI TEST PASS wash:<step>" or "DI TEST FAILED wash:<step>: why";
// it ends "DI TEST PASS wash" and quits.
//
//   washer   the wash bay upgrade granted: a washer stands with the machine, its 3-pin plug on its hook, its gun in
//            its holster, its plug, gun and sounds loaded; a ranger brought up in front of it, muddy (her bands and
//            her coat)
//   find     looked at anywhere on its body unplugged it offers its plug (with power, its gun); a look a hand's breadth off
//            the plug or the gun still finds them
//   nopower  the gun taken from the holster (hands busy); the trigger held unplugged: no jet
//   plug     the plug taken and put into a wall socket: power
//   aim      stood close (a solid panel found along either side), the look on her side about 1 m up: the jet meets her there, and 2 s of it takes the mud off
//            there (her coat and her band mud) and not 0.3 m up her; her bands untouched and she isn't made wet all
//            over (0.8.0 and 0.9.0: it washed her wheels, not her body)
//   jet      the trigger held on her side: the jet runs (the motor drawing RunW), drawn as streaks with a mist cloud,
//            it meets her, her coat comes off where it hits and the mud is thrown off her
//   clean    her sides and ends swept with the jet, a little at a time: her clean share rises; at 80% the rest
//            comes off by itself: every band as clean as it gets, her coat gone, in a fair time
//   again    the jet on her again: she's clean already
//   hose     walked 25 m off with the gun: its hose won't reach, it's back in its holster
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIWashTest.generated.h"

class ADICharacter;
class ADIPressureWasher;
class ADITruck;
class UDIWasherHands;

UCLASS(NotPlaceable, Transient)
class ADIWashTest : public AActor
{
	GENERATED_BODY()

public:
	ADIWashTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	int32 Step = 0;
	double StepAge = 0.0;
	bool bDone = false, bAll = true;
	TWeakObjectPtr<ADITruck> Truck;
	TWeakObjectPtr<ADIPressureWasher> Washer;
	// The sweep: which side (0 her left, 1 her right, 2 her ends), how far along it, and the last word sent.
	int32 Side = 0;
	double Sweep = 0.0, SinceSent = 0.0, WashedFor = 0.0;
	double CoatAtStart = 0.0, PlasteredAt = -1.0;
	int32 LastPct = 0;
	bool bSawMist = false, bSawMud = false, bSawCoatOff = false, bSawHer = false;
	// The aim step: where the look met her up her side and low down, and the mud daubed there.
	FVector AimAt = FVector::ZeroVector, AimN = FVector::ZeroVector, LowAt = FVector::ZeroVector, LowN = FVector::ZeroVector;
	double AimThick0 = 0.0, LowThick0 = 0.0, AimUp = 1.0;
	int32 CoatRestarts0 = 0;   // her coat's restarts when the daubs were read (Mud/ CoatRestarts)
	double SideX = 0.0;   // how far out her side is where the aim met it (m, her design frame); the sweep aims there
	int32 JetTicks = 0, JetOnHer = 0;   // step 7: ticks swept, and how many the jet's aim really met her
	// Step 7: places on her the jet's aim met (her body, not a tyre: their coats are their own), with the coat
	// there then, to see it come off where the jet has been.
	struct FJetMark { FVector At, N; double Thick0 = 0.0, When = 0.0; };
	TArray<FJetMark> JetMarks;
	int32 JetMarksOff = 0;
	double JetMostThick = -1.0;
	double SweepFrames = 0.0, SweepSeconds = 0.0, SlowestFrame = 0.0;   // step 8: how fast it drew
	// Step 8's start: what the washing costs a frame, part by part (0.17.0, the person: "the fps dropped a lot when
	// i used it"). Phases: the jet off, all on, then each part off in turn (ADIPressureWasher::ProfileOff), visited in
	// turn 3 rounds over, so the PC's own drift spreads over every phase instead of landing on the last.
	int32 ProfVisit = 0;
	double ProfAge = 0.0, ProfSent = 0.0;
	double ProfMs[3][5] = {}, ProfGpu[3][5] = {};
	int32 ProfN[3][5] = {};
	FVector ProfAim = FVector::ZeroVector;
	FString CostFailed;
	bool Profile(float Dt);
	double BandsAtStart[8] = {};

	ADICharacter* Player() const;
	UDIWasherHands* Hands() const;
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	void StandPlayer(const FVector& At, float Yaw);
	// The player looking at a world point.
	void LookAt(const FVector& At);
	// A point on her in her design frame (m: x across, y up, z along) in the world.
	FVector OnHer(double X, double Y, double Z) const;
	// Looking at At, whether the washer's hands offer W's gun (bWantGun) or its plug; empty if so, else why not.
	FString Finds(ADIPressureWasher* W, const FVector& At, bool bWantGun);
	// Why the jet from From along Dir doesn't meet her: what the washer's look-up has of her (for the word on a miss).
	FString MissWhy(ADIPressureWasher* W, const FVector& From, const FVector& Dir) const;
	double CoatNow() const;
	// One frame of the sweep: the player stood off her side, the look on the next point of a zigzag down her, the
	// trigger's word sent as held left mouse sends it. False when the side is done.
	bool SweepStep(float Dt);
};
