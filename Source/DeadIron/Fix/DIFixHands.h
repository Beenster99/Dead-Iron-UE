// A player's hands at a truck's batteries, fuel, oil and water, on foot (Stage 3; Docs/Fix.md): added to
// every ADICharacter by UDIFixSubsystem. The owner's machine looks where they look (the places on her of
// Data/Fix/works.json, as UDIFixComponent::PointAt puts them in the world), says what is there and what
// they can do with what is in their hands (the kit's tool, or the thing they carry), and asks the host;
// the host checks they are near and runs the rule (UDIFixComponent's Host* functions).
//
// What is in the hands is the kit's (Kit/UDIKitComponent: the hot bar, 1 empty hands, Tab the backpack).
// The kit and the workshop yield to a place on her that is nearer than what they are looking at
// (UDIKitComponent::ClaimAim; this ticks before both).
//
// Keys (mouse and keyboard):
//   Left mouse, empty hands   a cap off or on, the locker's door open or shut; the dipstick out or in; hold at the
//                             primer to pump it (a stroke every FixSpec PrimeBeat); hold at the stop
//                             lever to work it; at the terminals with the booster on, its leads off
//   E                         the same as a left click at a cap, lid or dipstick
//   Left mouse (hold), tools  spanner: crack the bleed screw open or do it up; oil can: penetrating oil
//                             on the stop lever; foot pump: pump the tyre up; multimeter: just look at
//                             the terminals (the reading shows); torch: held in the LEFT hand, on (Kit/DIKitComponent TorchInLeft), the right hand free
//   Right mouse (hold), foot   the chuck's release on her tyre's valve: let it down (soft ground). The pump's
//   pump                      gauge reads the tyre live at the reticle in her own psi (Sim/Vehicle Tyre.RoadPsi).
//   Left mouse, carried       a can at its own filler (hold): pour; the booster pack at the terminals:
//                             clamp it on; the charged pair at the terminals: fit them; a drain tub at
//                             the waste drum (hold): tip it into the drum's funnel
//   Left mouse, empty hands   at her radiator's drain tap: open or shut it
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Fix/DIFixTypes.h"
#include "DIFixHands.generated.h"

class ADIDrainTub;
class AHUD;
class APawn;
class APlayerController;
class UCanvas;
class UDIFixComponent;
class UDIKitComponent;
class USpotLightComponent;
class UStaticMeshComponent;
class UTextRenderComponent;

UCLASS(ClassGroup = (DeadIron))
class UDIFixHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIFixHands();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// How far a hand reaches (cm); how near the host wants you to the place (cm).
	static constexpr float Reach = 200.f;
	static constexpr float HostNear = 400.f;
	// How much nearer than it is a place on her claims the look (cm): its pivot lies inside the part it is on.
	static constexpr float ClaimLead = 30.f;

	// The multimeter in this machine's player's hand: what its screen shows now ("24.6", "0.0") and whether it
	// is drawn on the meter's glass (for the tests).
	FString MeterLcd() const { return MeterShown; }
	bool MeterLcdShown() const { return MeterScreen != nullptr; }

	// The owner's machine: the place on a truck being looked at now (None: nothing).
	EDIServicePoint Aimed() const { return AimPoint; }
	UDIFixComponent* AimedTruck() const { return AimFix.Get(); }

private:
	// (The hands-off test sends what a player's keys would.)
	friend class ADIFixTest;
	friend class ADIDrainTest;
	APawn* Pawn() const;
	APlayerController* LocalPC() const;
	UDIKitComponent* Kit() const;

	// ---- replicated ----
	// The torch's light on (from the kit's left hand, every machine).
	bool bTorch = false;
	void OnRep_Torch();
	UPROPERTY(Transient)
	TObjectPtr<USpotLightComponent> Torch;

	// ---- the owner's machine ----
	TWeakObjectPtr<UDIFixComponent> AimFix;
	EDIServicePoint AimPoint = EDIServicePoint::None;
	float AimDist = 1e9f;
	// A held use: what at, how long, and what has been sent of it.
	EDIServicePoint HoldOn = EDIServicePoint::None;
	float HoldFor = 0.f, SendClock = 0.f, Owed = 0.f;
	bool bHoldDone = false;
	bool bOrdered = false;
	TArray<FString> Inset;
	FString InsetTitle;
	// The multimeter's screen, drawn on its "Lcd" socket while it's in hand (the reading, then "V DC" under it).
	UPROPERTY(Transient) TObjectPtr<class UDILcdScreen> MeterScreen;
	TWeakObjectPtr<UStaticMeshComponent> MeterOn;
	FString MeterShown;
	void ShowMeter();
	FDelegateHandle HudHandle;
	void Local(float Dt);
	// Carrying a drain tub, looking at the waste drum: tip it in (true while the drum is looked at).
	bool AtWasteDrum(float Dt);
	void LookAlong();
	void Use(float Dt);
	void Describe();
	bool Pressed(const FKey& K) const;
	bool Down(const FKey& K) const;
	void DrawHud(AHUD* Hud, UCanvas* Canvas);

	// ---- host ----
	bool HostNearTo(UDIFixComponent* F, EDIServicePoint P) const;
	void HostSay(const FString& S);
	double LastPrime = -10.0, LastSaid = -10.0;
	// The tools' computed sounds (Dead Iron's toolkit.ts say()): which place the probes or the pump's chuck went on,
	// and the clocks of a held spray's breaths and the pump's strokes.
	TWeakObjectPtr<UDIFixComponent> ProbedOn;
	EDIServicePoint ProbedAt = EDIServicePoint::None;
	FName ProbedWith;
	float SprayFor = 0.f, StrokeFor = 0.f, LetClock = 0.f, HissFor = 0.f;
	// The tyre's air hissing out while the pump's release is held: one steady looping voice at the valve, its level,
	// note and brightness following the pressure left (16 Dec 2026, the person: overlapping one-shots "cycled"; "the
	// sounds should not have oscillation"). Wanted this frame, how much air is left (share), where.
	UPROPERTY(Transient) TObjectPtr<class UAudioComponent> HissVoice;
	bool bHissWanted = false, bHissFading = false;
	float HissLeft = 0.f, HissLevel = 0.f;
	FVector HissAt = FVector::ZeroVector;
	void UpdateHiss(float Dt);
	// The foot pump's gauge on a tyre's valve, drawn round the reticle: this frame's (bGauge), her road
	// pressure and the tyre's (psi, the drawn needle easing to the reading as it comes in), and which way
	// it is going (+1 pumping, -1 letting down).
	bool bGauge = false;
	float GaugeRoad = 0.f, GaugeTarget = 0.f, GaugeShown = -1.f;
	int32 GaugeDir = 0;
	TWeakObjectPtr<UDIFixComponent> GaugeOn;
	int32 GaugeWheel = -1;
	void DrawGauge(UCanvas* Canvas);
	UFUNCTION(Server, Reliable)
	void ServerCap(UDIFixComponent* F, EDIServicePoint P, bool bOpen);
	UFUNCTION(Server, Reliable)
	void ServerPrime(UDIFixComponent* F);
	UFUNCTION(Server, Reliable)
	void ServerBleed(UDIFixComponent* F, bool bOpen);
	UFUNCTION(Server, Reliable)
	void ServerOilStop(UDIFixComponent* F);
	UFUNCTION(Server, Reliable)
	void ServerInjectors(UDIFixComponent* F, bool bOpen);
	UFUNCTION(Server, Reliable)
	void ServerDrain(UDIFixComponent* F, bool bOpen);
	// Her radiator's drain tap, by hand (Docs/Fix.md "Oil changes and coolant flushes").
	UFUNCTION(Server, Reliable)
	void ServerRadTap(UDIFixComponent* F, bool bOpen);
	// The spanner held on her bleed nipple for Seconds (Docs/RunningGear.md "Topping up and bleeding").
	UFUNCTION(Server, Unreliable)
	void ServerBleedBrakes(UDIFixComponent* F, float Seconds);
	// The carried drain tub tipped into the waste drum's funnel for Seconds.
	UFUNCTION(Server, Unreliable)
	void ServerTipWaste(ADIDrainTub* Drum, float Seconds);
	UFUNCTION(Server, Unreliable)
	void ServerDry(UDIFixComponent* F, float Seconds);
	UFUNCTION(Server, Unreliable)
	void ServerWorkStop(UDIFixComponent* F, float Amount);
	UFUNCTION(Server, Unreliable)
	void ServerPour(UDIFixComponent* F, EDIServicePoint P, float Seconds);
	UFUNCTION(Server, Reliable)
	void ServerTerminals(UDIFixComponent* F);
	UFUNCTION(Server, Unreliable)
	void ServerInflate(UDIFixComponent* F, int32 Wheel, float Seconds);
	// The foot pump's release held on a tyre's valve for Seconds: it goes down (the person, 15 Dec 2026).
	UFUNCTION(Server, Unreliable)
	void ServerDeflate(UDIFixComponent* F, int32 Wheel, float Seconds);
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);
	// The hands-off test: the guest's word to the host (Fix/DIFixTest).
	UFUNCTION(Server, Reliable)
	void ServerTestReport(int32 Round, const FString& Found);
};
