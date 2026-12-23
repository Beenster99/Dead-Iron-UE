// The motorbikes' ride check (Docs/Bikes.md "Tests"), on the estate (Tools/bike_test.ps1):
//
//   -DIBikeTest
//
// The player's own body gets on a bike (the lean-to's, stood first on a clear run of ground near them), starts it
// and rides it as a rider would, through the same inputs the keys give (ADIBike::TestInput):
//   leanto   as the lean-to stands it: upright, its parts from the floor to bike height (logged where and how);
//   board    on, possessed;                        engine   it starts;
//   ride     on the estate's own ground, half throttle for 5 s: going, still on;
//   bog      rolled off to BogInMs on the brakes, then the ground for 40 m round made a bog (softness 0.86, ground
//            type bog), stood up on the pegs and flat out for 5 s: the back wheel sinks in, still on;
//   roost    its wheels threw mud (UDIMudSubsystem::BikeBitsThrown);   stand   the rider was up on the pegs;
//   stop     both brakes: stopped;                 leave    off it, on foot again;
//   fps      the frame time while it rode, logged.
// "DI TEST PASS|FAILED bike:<step>" for each, "BIKE TEST: PASS|FAILED" at the end; the run quits when done.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Vehicle/Ground.h"
#include "DIBikeTest.generated.h"

class ADIBike;

UCLASS(NotPlaceable, Transient)
class ADIBikeTest : public AActor
{
	GENERATED_BODY()

public:
	ADIBikeTest();
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	static void StartIfAsked(UWorld* World);

	static constexpr double BogSoft = 0.86, BogRadius = 40.0;

private:
	double Age = 0.0, StepAt = 0.0;
	int32 Step = 0, Tried = 0;
	bool bFailed = false;
	TWeakObjectPtr<ADIBike> Bike;
	TWeakObjectPtr<APawn> Walker;
	double MostSpeed = 0.0, MostSink = 0.0, RideTime = 0.0;
	int32 RideFrames = 0;
	TArray<FVector> Road;
	int32 RoadAt = 0;
	FString Samples;
	// Previous world tick, in milliseconds. Only populated for the Shipping ride probe.
	double WorldStart = 0, ActorsStart = 0, ActorsEnd = 0, WorldEnd = 0, GCStart = 0, GCElapsed = 0;
	double FrameBegin = 0, FrameEnd = 0, TailMs = 0, GapMs = 0, LeadMs = 0;
	double BeforeMs = 0, ActorMs = 0, AfterMs = 0, OutsideMs = 0, GCMs = 0;
	void WatchRide();
	int64 BitsAtBog = 0;
	bool bStoodUp = false, bAskedStart = false, bLookedAtLeanTo = false, bSlowing = false;
	double SlowAt = 0.0;
	static constexpr double BogInMs = 7.0;   // it rolls off to this before the bog (not flat out over whatever crest it's at)
	// The bog: the ground it had, softer and bog within BogRadius of where it went in (sim's x, z).
	struct FBog final : DeadIronSim::ITerrain
	{
		const DeadIronSim::ITerrain* Inner = nullptr;
		double X = 0, Z = 0;
		bool In(double Px, double Pz) const { return (Px - X) * (Px - X) + (Pz - Z) * (Pz - Z) < BogRadius * BogRadius; }
		double Height(double Px, double Pz) const override { return Inner->Height(Px, Pz); }
		DeadIronSim::V3 Normal(double Px, double Pz) const override { return Inner->Normal(Px, Pz); }
		double Softness(double Px, double Pz) const override { return In(Px, Pz) ? FMath::Max(BogSoft, Inner->Softness(Px, Pz)) : Inner->Softness(Px, Pz); }
		int Surface(double Px, double Pz) const override { return In(Px, Pz) ? int(DeadIronSim::SurfaceEarth) : Inner->Surface(Px, Pz); }
		int GroundType(double Px, double Pz) const override { return In(Px, Pz) ? 4 : Inner->GroundType(Px, Pz); }
		double GripScale(double Px, double Pz) const override { return Inner->GripScale(Px, Pz); }
		double Lumps(double Px, double Pz, bool* Hard) const override { return In(Px, Pz) ? 0.0 : Inner->Lumps(Px, Pz, Hard); }
		bool SnowAt(double Px, double Pz, DeadIronSim::SnowPatch& Out) const override { return Inner->SnowAt(Px, Pz, Out); }
		void ObstaclesNear(double Px, double Pz, double R, std::vector<DeadIronSim::Obstacle>& Out) const override { Inner->ObstaclesNear(Px, Pz, R, Out); }
	};
	FBog Bog;
	bool bBog = false;
	void SetBog(bool bOn);
	bool ClearRun(const FVector& At, float YawDeg) const;
	void Ride(float Throttle, float Front = 0.f, float Rear = 0.f);
	void Pass(const FString& What, const FString& Note = FString());
	void Fail(const FString& What, const FString& Why);
	void Next() { ++Step; StepAt = Age; }
	void Quit();
	// (Trace) The bike's frames from 0.5 s before the bog to the end of it, and every Chaos hit on its shapes.
	void TraceFrame(const TCHAR* Where);
	UFUNCTION()
	void OnBikeHit(UPrimitiveComponent* Mine, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit);
	bool bHitsBound = false;
};
