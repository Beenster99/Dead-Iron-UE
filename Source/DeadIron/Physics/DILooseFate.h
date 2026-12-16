// What happens to loose things as Chaos bodies besides moving (Docs/Physics.md "Breakage" and "Floating").
//
// Every loose workshop part and piece of kit lying as a Chaos body is watched here (ADILoosePart and ADIKitItem
// call Watch when they start lying and Unwatch when they're picked up, hung, fitted or gone):
//
// - BREAKAGE (host): each hard contact is judged by Sim/Physics/Breakage (Data/Physics/breakage.json): its
//   strength is the change of speed it gave the thing. What it did goes to the thing (ADILoosePart::HostKnocked:
//   a dent, a cracked casing, smashed glass; ADIKitItem::HostKnocked: a battery's charge, a can that runs out),
//   with a sound where it happened. A split can runs out here, a little every frame.
// - FLOATING (every machine: the others simulate their copy too, steered onto the host's): a thing at or in the
//   game's water (UDIWaterSubsystem's IWater, the water the trucks wade in) is pushed by Sim/Physics/Float
//   (Data/Physics/floating.json) inside Chaos's own step, before every substep, as the trucks are
//   (FDILooseFloatCallback, like DITruckPhysics's). It floats, drifts with the current or sinks. Going in
//   makes a ring on the water (ADIWaterRipples) and a splash.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Physics/Breakage.h"
#include "Sim/Physics/Float.h"
#include "DILooseFate.generated.h"

class UPrimitiveComponent;
class FDILooseFloatCallback;

namespace DeadIronSim
{
class IWater;
}

// What a watched thing is, as breakage.json and floating.json see it.
struct FDILooseWhat
{
	FName Kit;        // its kit id (NAME_None for a workshop part)
	FName Part;       // its place (NAME_None for kit)
	FName Material = TEXT("steel");
	float Litres = 0; // a can's room (kit capacity)
};

UCLASS()
class UDILooseFateSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDILooseFateSubsystem* Get(const UObject* WorldContext);
	static const DeadIronPhysics::BreakTable& Breakage();
	static const DeadIronPhysics::FloatTable& Floating();

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UDILooseFateSubsystem, STATGROUP_Tickables); }

	// Body is lying as a Chaos body now (it simulates): watch it. Knocks count only after breakage.json's grace.
	void Watch(UPrimitiveComponent* Body, const FDILooseWhat& What);
	// Picked up, hung, fitted, gone.
	void Unwatch(UPrimitiveComponent* Body);

	// Host: a can whose seam split, running out at LitresPerSec until it's empty or picked up.
	void HostLeak(AActor* Can, float LitresPerSec);

	// (Tests) How many watched things are in the water now, and what the last knock did.
	int32 WetCount() const;
	FString LastKnock() const { return Last; }

	// Physics thread (FDILooseFloatCallback): every wet thing's push, before each substep.
	void PhysicsSubstep(double Dt);

private:
	struct FWatched
	{
		TWeakObjectPtr<UPrimitiveComponent> Body;
		FDILooseWhat What;
		const DeadIronPhysics::BreakClass* Class = nullptr;
		double Since = 0, LastKnockAt = -1;
		DeadIronPhysics::FloatBody Float;
		FVector BoxMidLocal = FVector::ZeroVector;   // cm, its own frame
		FVector LastVel = FVector::ZeroVector;       // cm/s, as the last frame ended (the speed it came in at)
		// A knock being felt: a landing takes a few frames to stop a heavy thing, so it is judged a moment on, on
		// the whole change of speed since it came in (its fall over that moment taken out).
		bool bKnocking = false;
		double KnockAt = 0, KnockMost = 0;           // s; m/s
		FVector KnockFrom = FVector::ZeroVector, KnockPoint = FVector::ZeroVector, KnockInto = FVector::ZeroVector;
		bool bWet = false;
	};
	TArray<FWatched> List;
	FWatched* Find(const UPrimitiveComponent* Body);
	void Weigh(FWatched& W, double Kg);

	UFUNCTION()
	void OnHit(UPrimitiveComponent* HitComp, AActor* Other, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);
	void Knock(FWatched& W, double DeltaV, const FVector& At, const FVector& Into);

	struct FLeak
	{
		TWeakObjectPtr<AActor> Can;
		float Rate = 0;
	};
	TArray<FLeak> Leaks;

	// The wet ones handed to the physics thread: their Chaos handles and float bodies, swapped under a lock.
	struct FFloatJob
	{
		void* Proxy = nullptr;   // Chaos::FSingleParticlePhysicsProxy*
		DeadIronPhysics::FloatBody Float;
		FVector BoxMidLocal = FVector::ZeroVector;
	};
	FCriticalSection JobsLock;
	TArray<FFloatJob> Jobs;
	const DeadIronSim::IWater* Water = nullptr;
	FDILooseFloatCallback* Callback = nullptr;
	double CheckIn = 0;
	FString Last;
};
