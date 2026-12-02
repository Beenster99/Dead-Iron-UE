// A special machine's faults as they show (fault-finding stage D5, Docs/Diagnosis.md "Special machines
// (D5)"): her tracks, her winch and its power take-off, her crane and legs, a trailer's coupling and plug,
// and the kit fitted to her as upgrades. Added to every truck and trailer by UDIFixSubsystem::FitOut.
//
// Host: steps the rules (Sim/Fix/MachineRules.h StepMachines: a leaking tensioner lets her track go slack
// again, a worn sprocket jumps a tooth pulling hard, an oiled road wheel wears free), and publishes what
// can be seen at each of her places a few times a second (Readings): only what a player would see, hear
// or feel there, never which fault she has. Also mends: a spare fitted, a tensioner slackened or taken up,
// oil on the road wheels (the hands ask, Fix/DIMachineHands).
//
// Every machine: plays each fault's sound as an extra layer over her own (the person: her own sounds, the
// start sounds most of all, are never replaced): the sprocket's clack, the towing eye's clunk on her own
// clunk, the slipping clutch's squeal on her winch's slip, a frayed cable's ping, the air line's hiss.
// The parts that can't work for a fault (a lamp kit with its fuse blown, the compressor with its coupling
// split) are named in DeadParts, which the upgrades' FittedOn reads, so lamps and horns agree everywhere.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Sim/Fix/MachineRules.h"
#include "DIMachineLook.generated.h"

class ADITruck;
class UAudioComponent;

// One place on her as it is seen (looked at with empty hands): its name, what is seen, and the board's
// answer id for it ("hooked"), which the board's own test write-in and the hands-off check read.
USTRUCT()
struct FDIMachineReading
{
	GENERATED_BODY()

	UPROPERTY()
	FName Place;      // "trackL", "tensionerR", "winch", "pto", "upg_loadingCrane", "coupling"...
	UPROPERTY()
	FString Title;    // "LEFT TRACK"
	UPROPERTY()
	FString Seen;     // "Off its sprocket, in one piece"
	UPROPERTY()
	FName Check;      // the board's check ("track-lying")
	UPROPERTY()
	FName Answer;     // its answer ("off-whole")
};

UCLASS(ClassGroup = (DeadIron))
class UDIMachineLook : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIMachineLook();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static UDIMachineLook* Of(const AActor* Truck);
	ADITruck* Truck() const;

	// Every machine: what is seen at her places now (the host's, a few times a second).
	const TArray<FDIMachineReading>& Readings() const { return Seen; }
	const FDIMachineReading* ReadingAt(FName Place) const;
	// The answer to a board check as seen on her now (None: she has no such place).
	FName AnswerTo(FName Check) const;
	// Where a place of hers is now (world, cm); false if she has none.
	bool PlaceAt(FName Place, FVector& Out) const;
	// Upgrade parts of hers that can't work for a fault ("upg_spotLamps": its fuse blown).
	const TArray<FName>& DeadParts() const { return Dead; }
	// Whether her trailer plug lets her tug's lamps through (a trailer: her lamps follow it).
	bool PlugPasses() const;

	// Host: the hands' work (each "" when done, else why not, in the hands' words).
	FString HostFit(FName Item, FName Place);
	FString HostTension(int32 Side, bool bTight);
	FString HostOil(int32 Side);
	// Host: the board's checks a look at Place answers, and their answers (board D2: written on her card).
	TArray<TPair<FString, FString>> HostAnswersAt(FName Place) const;
	// Host, the tests: publish now.
	void HostPublishNow() { HostPublish(); }

private:
	UPROPERTY(Replicated)
	TArray<FDIMachineReading> Seen;
	UPROPERTY(Replicated)
	TArray<FName> Dead;
	UPROPERTY(ReplicatedUsing = OnRep_Hiss)
	bool bHiss = false;
	UFUNCTION()
	void OnRep_Hiss();
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastMachine(int32 Events, int32 Side);

	DeadIronFix::Machine::MachineTick Ticks;
	float PublishClock = 0.f;
	FDelegateHandle TickedHandle, EventsHandle;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> HissLoop;

	void HostAfterTick(ADITruck* T);
	void HostPublish();
	void OnTruckEvents(int32 Events);
	void PlayLayer(const TCHAR* Name, int32 Variants, const FVector& At, float Volume);
	bool Electric() const;
	// Her own box (cm, her own frame): where her places are put when she has no part drawn for them.
	FBox LocalBox() const;
	mutable FBox CachedBox;
	mutable bool bBox = false;
};
