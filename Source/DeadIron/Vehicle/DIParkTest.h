// Trucks on Chaos: a parked truck stays put on the estate's own ground (Docs/TruckPhysics.md "Parked";
// Tools/park_test.ps1), with -DIParkTest. 9 Dec: a Ranger stood 9 m in front of the player for the cargo
// test, handbrake on, nobody in her, rolled away and was still speeding up at 3.7 m/s after 40 s. The
// drive test parks on its hard pad, so nothing caught it. Each kind (-DIParkKinds=ranger,scout) is stood,
// handbrake on, out of gear, engine off, nobody in her seat:
//   park:<kind>:flat   9 m in front of the player, as the cargo test stands her: still (under 5 cm/s and
//                      1 deg/s for a second) within 15 s, and after that she moves under 30 cm in 10 s
//   park:<kind>:slope  on the nearest ground within 150 m that slopes 6 to 12 degrees, nose downhill:
//                      the same (a handbrake holds a laden truck on 1 in 5)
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
	enum class EStage : uint8 { Wait, Stand, Watch, Done };
	EStage Stage = EStage::Wait;
	TArray<FName> Kinds;
	int32 KindAt = 0;
	int32 Spot = 0;   // 0 flat, 1 slope
	double Age = 0, StageAt = 0, StillFor = 0, StillAt = -1, NextLog = 0, SlopeDeg = 0;
	FVector StillPos = FVector::ZeroVector;
	FVector From = FVector::ZeroVector, Fwd = FVector::ForwardVector;
	bool bAllOk = true, bJudged = false;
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
