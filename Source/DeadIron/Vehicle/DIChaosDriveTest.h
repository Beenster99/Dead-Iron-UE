// Trucks on Chaos: the hands-off drive check (Docs/TruckPhysics.md; Tools/chaos_drive_test.ps1), alone, on
// the estate, with -DIChaosDriveTest. Every drivable kind in turn is stood on open ground in front of the
// player and, with nobody in her seat (her controls set as the host applies a driver's), put through:
//   chaos:<kind>:body    her root is a simulating Chaos body with her mass, and her part shapes welded to it
//   chaos:<kind>:rest    5 s after she is stood: on all her wheels, still (under 5 cm/s), not bobbing
//                        (her height moves under 1.5 cm over the last second), not sunk through the ground
//   chaos:<kind>:start   master switch and starter until her engine runs (15 s at most)
//   chaos:<kind>:drive   12 s, handbrake off, foot down, changing up near her governed revs: she moves off,
//                        changes up at least once, gets over 15 km/h; her Chaos body's speed agrees with her
//                        sim's (within 10 %), so it is Chaos moving her, not her sim drawing her
//   chaos:<kind>:brake   foot off, brakes on until she stops: she stops within 6 s and her nose dips
//   (a trailer, the Sixty: only body, rest and tip)
//   chaos:<kind>:turn    out of gear (started again if she stalled), then 8 s on a steady lock at part throttle in first: she turns over 45 degrees, leans
//                        out of the turn, and stays on her wheels (her up never under 0.8)
//   chaos:<kind>:bump    stood back where she started, a Ranger parked 14 m ahead of her nose and she driven
//                        slowly into it: the two never come closer than their own lengths allow (no passing
//                        through each other) and the Ranger is shoved or she is stopped by it
//   chaos:<kind>:tip     laid on her roof: she stays down (Chaos holds her there, nothing rights her alone);
//                        RightHer stands her up again on her wheels within 4 s
// All on a test pad: a flat hard slab 240 m by 100 m laid 30 m over the ground in front of the player (the
// estate's soft fields bog trucks in whatever moves them: the ground's own tests judge that). Order: body,
// rest, start, drive and brake down the pad, turn and bump where she stopped, tip and right (righting
// stands her on the real ground under the pad). The throttle is eased while her wheels spin; she changes
// up when they don't.
// Throughout: never under the ground, never faster than 60 m/s or spinning over 15 rad/s (an explosion).
// A screenshot of each while she drives goes to Saved/Screenshots/chaos_<kind>.png.
// Each step logs "DI TEST PASS <step>" or "DI TEST FAILED <step>: why", with a "chaos test:" line of the
// numbers; "DI TEST PASS chaos" at the end. Then it quits. Runs off screen too (-RenderOffScreen).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIChaosDriveTest.generated.h"

class ADITruck;

UCLASS(NotPlaceable, Transient)
class ADIChaosDriveTest : public AActor
{
	GENERATED_BODY()

public:
	ADIChaosDriveTest();
	virtual void Tick(float DeltaSeconds) override;
	static bool IsAsked();

	static constexpr double Timeout = 900.0;

private:
	enum class EStage : uint8 { Wait, Place, Rest, Start, Restart, Turn, BumpSet, Bump, Home, Drive, Coast, Brake, Tip, Right, Next, Done };
	EStage Stage = EStage::Wait;
	TArray<FName> Kinds;
	int32 KindAt = -1;
	double Age = 0, StageAt = 0;
	bool bAllOk = true, bKindOk = true;
	FVector Home = FVector::ZeroVector;
	float HomeYaw = 0.f;
	bool bHome = false;
	TWeakObjectPtr<ADITruck> Truck, Parked;
	// numbers kept within a stage
	double BrakeFromKmh = 0, ZMin = 0, ZMax = 0, TopKmh = 0, PitchAt = 0, PitchMost = 0, RollMost = 0, UpLeast = 1, YawFrom = 0, Turned = 0, NearestCm = 1e9, GapLeastCm = 1e9, BumpPitchMost = 0, BumpRiseMost = 0, BumpZFrom = 0, InsideMost = 0, ParkedYawFrom = 0, ParkedFrom = 0;
	int32 Shifts = 0, LastGear = 0, AgreeBad = 0, AgreeAll = 0;
	double ShiftAt = -10.0;
	double CoastFromKmh = 0;   // (15 Dec, 0.17.0: "the Carrier grinds to a halt" in a gear change's pause on a road)   // when the last change up was made (a change is let settle before the next)
	double RunFor = 0;   // (start: how long her engine has run on its own)
	bool bShot = false;
	bool bEntered = false;   // (a stage's first tick done: off screen a frame can be longer than any small window)
	FVector ParkedAt = FVector::ZeroVector;
	TWeakObjectPtr<AActor> Pad;   // the test pad
	FVector PadFwd = FVector::ForwardVector;   // along its length
	static constexpr double PadLenCm = 24000.0, PadWideCm = 10000.0, PadUpCm = 3000.0;
	double EasedThrottle(double Want) const;   // a driver's foot: eased off while her wheels spin

	// Her filler caps, necks and dipstick while she drives: each one's place in her own frame, read after every
	// actor has ticked (as it is drawn), frame to frame; the most any moved (cm). (0.17.0, the person: "all of the
	// caps (Petrol, water, oil) move about when I drive the vehicle".)
	TMap<TWeakObjectPtr<const USceneComponent>, FVector> CapWas;
	double CapMostCm = 0;
	int32 CapPieces = 0, CapFrames = 0;
	FString CapWorst;
	FDelegateHandle CapHook;
	void CapsAfterTick(UWorld* W, ELevelTick Kind, float Dt);

	UFUNCTION()
	void OnParkedGone(AActor* Gone);
	void Go(EStage Next);
	void NextKind();
	void Controls(float Throttle, float Brake, float Steer, int32 Gear, bool bHandbrake, bool bStarter = false);
	bool Watch();   // false: she fell through or flew apart (failed and moved on)
	void PutHer(const FVector& At, const FQuat& Rot);
	void OntoPad(ADITruck* T, const FVector& NoseWant);   // a truck just made (stood on the estate's ground) lifted onto the pad   // through her state, as righting does
	bool Flat(const FVector& At, float YawDeg) const;   // level open ground for her there
	double Pitch() const;
	double Roll() const;
	double Up() const;
	double Yaw() const;
	double Length(const ADITruck* T) const;
	FBox Footprint(const ADITruck* T) const;   // her part meshes' box in her own frame
	double Gap2D(const ADITruck* A, const ADITruck* B) const;   // seen from above: cm between their boxes, < 0 = into each other
	int32 PointsInside(const ADITruck* A, const ADITruck* B, double InsetCm) const;   // A's outline points, pulled in, inside B's parts
	double GroundZ(const FVector& At) const;
	FString Step(const TCHAR* What) const;
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
};

UCLASS()
class UDIChaosDriveTestSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
};
