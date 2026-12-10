// Trucks on Chaos: a parked truck stays put on the estate's own ground (Docs/TruckPhysics.md "Parked";
// Tools/park_test.ps1), with -DIParkTest. 9 Dec: a Ranger stood 9 m in front of the player for the cargo
// test, handbrake on, nobody in her, rolled away and was still speeding up at 3.7 m/s after 40 s. The
// drive test parks on its hard pad, so nothing caught it. Each kind (-DIParkKinds=ranger,scout) is stood,
// handbrake on, out of gear, engine off, nobody in her seat:
//   park:<kind>:flat   9 m in front of the player, as the cargo test stands her: still (under 5 cm/s and
//                      1 deg/s for a second) within 15 s, and after that she moves under 30 cm in 10 s
//   park:<kind>:slope  on the nearest ground within 150 m that slopes 6 to 12 degrees, nose downhill:
//                      the same (a handbrake holds a laden truck on 1 in 5)
//   park:<kind>:pause  then, on the flat, handbrake off (awake), the game paused 1.5 s and unpaused: she must
//                      not bob (0.13.0, the person: "hitting esc and then esc again makes the scout bounce")
//   park:<kind>:bolt   handbrake on again and resting, one nut of her first wheel undone: she must not jump
//                      (0.13.0: "physics really jumps the scout when i remove a wheel bolt")
//   park:<kind>:open   resting again, a player stood a metre from the first part of hers that swings open
//                      (a door, a locker lid), and it opened (9 Dec: a battery locker door dropping open beside
//                      a player threw a Ranger 4 m up)
//   park:<kind>:winch  resting again, her winch hook taken and carried once right round her in 8 s (the line
//                      across her bonnet, cab and body), then dropped (0.15.1 playtest: handling the winches
//                      "sometimes ... throws a vehicle in the air"); she must also move under 10 cm
//                      Each: her root's height within 3 cm of before, and under 8 cm/s up or down, for 3 s.
// Every second a "park test:" line: her speed, turn, drift, pitch, roll, resting, and each wheel's contact,
// load, spin, slip, brush, sink and the ground's softness, so a runaway can be read from the log.
// Each step logs "DI TEST PASS <step>" or "DI TEST FAILED <step>: why"; "DI TEST PASS park" at the end. Then it quits.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIParkTest.generated.h"

class ADITruck;

UCLASS(NotPlaceable, Transient)
class ADIParkTest : public AActor
{
	GENERATED_BODY()

public:
	ADIParkTest();
	virtual void Tick(float DeltaSeconds) override;
	static bool IsAsked();

	static constexpr double Timeout = 600.0;

private:
	enum class EStage : uint8 { Wait, Stand, Watch, Kick, Done };
	EStage Stage = EStage::Wait;
	TArray<FName> Kinds;
	int32 KindAt = 0;
	int32 Spot = 0;   // 0 flat, 1 slope
	double Age = 0, StageAt = 0, StillFor = 0, StillAt = -1, NextLog = 0, SlopeDeg = 0;
	FVector StillPos = FVector::ZeroVector;
	FVector From = FVector::ZeroVector, Fwd = FVector::ForwardVector;
	bool bAllOk = true, bJudged = false;
	// The kicks (pause, bolt): which, where she was before it, when it was done, the worst seen since.
	int32 KickStep = 0;
	double KickAt = -1, BaseZ = 0, WorstRise = 0, WorstVz = 0, WorstSpeed = 0, PausedFor = 0;
	bool bKickBusy = false;
	// (The winch kick: which winch, where she stood, how far out and from which angle the hook is carried round.)
	static constexpr int32 LastKick = 3;
	static constexpr double WinchWalk = 8.0;
	int32 WinchWhich = -1;
	FVector WinchFrom = FVector::ZeroVector;
	double WinchRound = 0, WinchStart = 0;
	bool bWinchDropped = false;
	double WinchSaid = -1;
	void TickKick(ADITruck* T, double In, float DeltaSeconds);
	TWeakObjectPtr<ADITruck> Truck;

	// What her body touches (Chaos hits on her root, all her welded parts): per thing, this second.
	struct FTouch { int32 N = 0; double Impulse = 0; FVector Normal = FVector::ZeroVector, Local = FVector::ZeroVector; FString Mine; };
	TMap<FString, FTouch> Touches;
	UFUNCTION()
	void OnHit(UPrimitiveComponent* HitComp, AActor* Other, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);
	bool FindSlope(FVector& At, float& YawDeg, double& Deg) const;
	double GroundZ(const FVector& At) const;
	void LogNow(double In);
	void LogState(double In) const;
	void Next();
	FString Step() const;
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
};

UCLASS()
class UDIParkTestSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
};
