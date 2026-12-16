// One truck's batteries, fuel, oil and water as hands and tools find them (Stage 3; Docs/Fix.md), added to
// every ADITruck by UDIFixSubsystem.
//
// Host: deals how she was found (Sim/Fix DealCondition) and keeps the few quantities of Dead Iron's
// that only the fixing needs (FixState); runs the rules when a player's hands ask (UDIFixHands calls
// the Host* functions after checking they are near), and after each of her sim ticks (the booster's
// leads pulled off by driving away). It writes only what the truck sim reads (TruckState::Systems,
// her tyres' pressures), so every symptom is the sim's.
// Every machine: what can be seen of her (FDIFixView, replicated), where her worked places are in
// the world, her cab's dials (drawn for whoever drives her), the smoke at her stack and her engine's
// sound (Exhaust/DIExhaustComponent, DIEngineAudio).
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Fix/DIFixTypes.h"
#include "DIFixComponent.generated.h"

class ADIKitItem;
class ADITruck;
class AHUD;
class UCanvas;
class UDIEngineAudio;
class UDIFillerLook;
class UDIDrainLook;
class UDIBatteryLocker;
class UDITruckSound;
class UDIExhaustComponent;
struct FDIExhaustFeed;
class UDITeardownComponent;
struct FDIKindFix;

namespace DeadIronFix
{
struct FixState;
struct HerLook;
}

UCLASS(ClassGroup = (DeadIron))
class UDIFixComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// Every sound of her beyond the recorded engine (null on a dedicated server, or before she is drawn).
	UDITruckSound* TruckSound() const { return Sound; }
	// Her filler caps: drawn on her, and the ones off her kept by the host (Fix/DIFillerLook).
	UDIFillerLook* FillerLook() const { return Fillers; }
	// Her radiator's drain tap drawn on her, what runs out of her drawn, and caught or spilt (Fix/DIDrainLook).
	UDIDrainLook* DrainLook() const { return Drains; }
	UDIBatteryLocker* BatteryLocker() const { return Locker; }
	UDIFixComponent();
	// (Defined where FixState is whole, for the TUniquePtr: the generated vtable helper uses this one.)
	UDIFixComponent(FVTableHelper& Helper);
	~UDIFixComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Host, before she is fitted out: how she is found ("" for one of the yard's three at random).
	FString Condition;
	// (V3 M9) Host, before she is dealt: a rumoured wreck's lie ("barn", "flood" ... Sim/Wreck) and its deal's luck.
	// The pilot, its mech switch on, then gets a wreck story's faults (Sim/V3/Arrival PickWreck) instead of the
	// arrival's random extras; WreckStory is that story's history ("Long dry storage"), for the survey.
	FString WreckLie;
	uint32 WreckLuck = 0;
	FString WreckStory;

	ADITruck* Truck() const;
	const FDIFixView& View() const { return Seen; }
	const FDIKindFix* KindFix() const;

	// ---- both sides ----
	// Where one of her worked places is now (world, cm), as she is drawn. False if she has no such place
	// (a tyre she hasn't got, or her kind not loaded yet).
	bool PointAt(EDIServicePoint P, FVector& Out) const;
	// Whether a place can be got at now: under the bonnet with it open, the terminals with the locker open,
	// her radiator still on her. Empty if it can; else why not, in words.
	FString Reachable(EDIServicePoint P) const;
	// A wheel's place for the foot pump (Tyre0..), or -1.
	static int32 WheelOf(EDIServicePoint P);
	// Her winch's own control box outside her (world, cm): where it stands, the way it looks out and up.
	// False if her winch has none (worked from the cab or a crane box). Fix/DIHandLevers draws it.
	bool WinchBoxAt(FVector& At, FVector& Out, FVector& Up) const;
	// Where her oil runs out of her sump with its plug out (bOil), or her coolant out of her radiator's
	// drain tap (world, cm). False if she has none (Data/Fix/drains.json).
	bool DrainAt(bool bOil, FVector& Out) const;
	// The stack's mouth (world, cm).
	FVector ExhaustAt() const;
	// What her exhaust smoke, radiator steam and heat haze are drawn from now (Exhaust/DIExhaustComponent).
	FDIExhaustFeed ExhaustFeed(float Rpm) const;

	// ---- host: the hands' work (each says what happened, in words, or "" for nothing) ----
	FString HostSetCap(EDIServicePoint P, bool bOpen);
	FString HostPrime(float Amount);
	FString HostSetBleed(bool bOpen);
	FString HostOilStop();
	FString HostWorkStop(float Amount);
	// A carried can poured at its filler for Seconds: what went in (litres); the can's Amount goes down.
	float HostPour(ADIKitItem* Can, float Seconds);
	// The booster pack's leads on her terminals (it sits by the locker), or taken off.
	FString HostBoosterOn(ADIKitItem* Booster);
	ADIKitItem* HostBoosterOff();
	ADIKitItem* Booster() const { return BoosterItem; }
	// The charged pair in place of hers: the carried item is used up (destroyed).
	FString HostFitBatteries(ADIKitItem* Pair);
	// Her pair lifted out of the open locker with empty hands, as a "batteries" thing at her charge (to charge
	// on the bench); null and Why if it can't come out. A pair carried to her empty locker goes in at its own
	// charge (HostFitBatteries).
	ADIKitItem* HostTakeBatteries(FString& Why);
	// After a ford: her injectors cracked or done up (the spanner), the bowl's drain tap (hands),
	// water dispersant on her starter for Seconds.
	FString HostSetInjectors(bool bOpen);
	FString HostSetDrain(bool bOpen);
	// Her radiator's drain tap opened or shut by hand (Docs/Fix.md "Oil changes and coolant flushes").
	FString HostSetRadTap(bool bOpen);
	// The spanner held on her bleed nipple for Seconds (Docs/RunningGear.md "Topping up and bleeding").
	FString HostBleedBrakes(float Seconds);
	FString HostDryStarter(float Seconds);
	FString HostInflate(int32 Wheel, float Seconds);
	// The foot pump's release held on a tyre's valve (Sim/Fix/Service Deflate).
	FString HostDeflate(int32 Wheel, float Seconds);
	// Deals her a condition afresh (DI.Fault, the tests): she is made as found. Says what was dealt.
	FString HostDeal(const FString& InCondition);
	// What is wrong with her, by Dead Iron's fault ids (the tests and DI.Faults only).
	FString HostFaultsText() const;
	TArray<FString> HostFaults() const;
	// For the job classes (Severity/DISeveritySubsystem): whether she has been dealt how she was found (her
	// first host tick), what the fixing keeps of her, and her view sent again after a fault is dealt on top.
	bool HostReady() const { return bDealt && F.IsValid(); }
	DeadIronFix::FixState* HostFixState() const { return F.Get(); }
	void HostRepublish() { HostPublish(); }

private:
	// ---- replicated ----
	UPROPERTY(ReplicatedUsing = OnRep_Seen)
	FDIFixView Seen;
	UFUNCTION()
	void OnRep_Seen();
	UPROPERTY(Replicated)
	TObjectPtr<ADIKitItem> BoosterItem;

	// ---- host ----
	TUniquePtr<DeadIronFix::FixState> F;
	bool bDealt = false;
	FDelegateHandle TickedHandle;
	void HostAfterTick(ADITruck* T);
	void HostPublish();
	bool BonnetOpen() const;
	UDITeardownComponent* Teardown() const;

	// ---- every machine ----
	UPROPERTY(Transient)
	TObjectPtr<UDIExhaustComponent> Smoke;
	UPROPERTY(Transient)
	TObjectPtr<UDIEngineAudio> Audio;
	UPROPERTY(Transient)
	TObjectPtr<UDIFillerLook> Fillers;
	UPROPERTY(Transient)
	TObjectPtr<UDIDrainLook> Drains;
	UPROPERTY(Transient)
	TObjectPtr<UDIBatteryLocker> Locker;
	// (Host) What ran out of her on the last tick, litres a second.
	float OilRunning = 0.f, WaterRunning = 0.f;
	// Every sound of her beyond the recorded engine: pipes, engine bay, horn, tools, ground and body.
	UPROPERTY(Transient)
	TObjectPtr<UDITruckSound> Sound;
	FDelegateHandle EventsHandle, HudHandle;
	uint16 StrokesHeard = 0;
	void OnEvents(int32 Events);
	void DrawDials(AHUD* Hud, UCanvas* Canvas);
	// The driver's own machine: how long she has been cranked since she last ran (s), whether she has run
	// since they got in, and how far she has been driven (cm): what the start hint says next.
	float CrankedFor = 0.f;
	bool bRanSinceBoarded = false;
	float DrivenCm = 0.f;
	bool bWasDriven = false;
	FVector LastAt = FVector::ZeroVector;

public:
	// "What's wrong with her?" (F1 in her or beside her): her faults (replicated in the view), water and oil
	// as the help's cheat page sees them, whether there's anything for it to say, and the page as a help
	// topic file's text (Sim/Fix/Diagnosis, Docs/Diagnosis.md). Every machine.
	DeadIronFix::HerLook HerFaultsLook() const;
	bool HerTrouble() const;
	FString HerTopicText() const;
	// The cab's hint for her driver, step by step (master, stop, starter, then the gears); empty once
	// she is under way. Drawn in the band above the hot bar (UI/DIPrompts.h); the start test reads it.
	FString StartHint() const;
};
