// The shed's air compressor and the impact wrench's air line (the person, 3 Dec 2026: "Better air compressor
// model - then add startup switches, needs to be plugged in"; "The impact wrench needs to be plugged in to the air
// compressor and then the speed is 4x for bolt removal").
//
// The machine is the "compressor" upgrade's prop (Prop:air_compressor, Tools/upgrades/blender_kit_models.py);
// this actor goes with it (the host spawns one once the prop is in the level: UDIBenchHands) and adds what makes
// it work:
//
//   - its UK 3-pin plug and mains lead, as the work lights', welder's and pressure washer's (Lights/DIWorkPower:
//     a wall socket, or a generator's outlet). Its motor draws Air::MotorW while it runs;
//   - its red switch, and its tank (Sim/Bench/Air: pumped up to 8 bar, the motor cutting in again at 6); a dial
//     over the switch reads the bar;
//   - the impact wrench's air hose (the "impact_wrench" upgrade's reel, Prop:impact_reel on the wall over it, fed
//     by the compressor): take the impact wrench in hand (the "impactWrench" tool, once the upgrade is bought)
//     within HoseReachCm of the reel and the hose comes off the reel onto it; with air in the tank (Air::Works bar
//     or more) it undoes and runs in bolts (Workshop/UDIWorkshopHands, the upgrade's "boltOut" boost). Put away
//     or carried out of reach, the hose runs back onto the reel. The tyre pump is four times as fast on air.
//     (Until 0.13.0 the hose went into a coupler and the torque wrench went four times as fast: the person,
//     "we need an actual impact wrench which plugs into the compressor".)
//
// The kit points (Data/Upgrades/Models/kit_points.json air_compressor, cm: x across, y up, z out of its front)
// are on the prop as (x, z, y).
//
// The host owns it; its power, plug, switch, tank and hose replicate.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "DIAirCompressor.generated.h"

class ADILoosePart;
class ADIPartsWasher;
class APawn;
class APlayerController;
class FDISprayJob;
class UAudioComponent;
class UDIRopeComponent;
class UStaticMeshComponent;
class UTextRenderComponent;

UENUM()
enum class EDIAirHose : uint8
{
	Reel,      // on its reel on the wall
	Hand,      // its end in someone's hand
	Coupler,   // pushed into one of the compressor's couplers
	Tool       // on the impact wrench in someone's hand (0.13.0: the wrench works in the hand, on this hose)
};

UCLASS(NotPlaceable)
class ADIAirCompressor : public AActor
{
	GENERATED_BODY()

public:
	ADIAirCompressor();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	static ADIAirCompressor* Find(const UObject* WorldContext);
	// Host: one, once the compressor's prop is in the level.
	static ADIAirCompressor* HostEnsure(UWorld* World);
	// Whether the upgrades' air boosts work now (UDIUpgradeSubsystem::Boost): the tank has air, and for the
	// impact wrench its hose is on the wrench in a hand (or in a coupler: the upgrade check's way of filling it).
	static bool AirFor(const UObject* WorldContext, const FString& By);

	AActor* Prop() const;
	AActor* Reel() const;
	bool IsInUse() const;
	FString Label() const { return TEXT("compressor"); }

	// ---- points ----
	FVector OnProp(const FVector& KitPoint) const;   // a kit_points.json point (cm: x, up, front) in the world
	FVector SwitchAt() const;
	FVector CouplerAt(int32 I) const;
	FVector Middle() const;
	FVector HoseEnd() const;     // where the hose's end is now
	FVector ReelOut() const;     // where the hose leaves the reel

	// ---- power (Lights/DIWorkPower) ----
	bool HasPower() const { return bPowered; }
	uint8 PlugAt() const { return PlugState; }
	APawn* PlugHolder() const { return PlugHand; }
	int32 PlugSocket() const { return PlugWall; }
	AActor* PlugGenerator() const { return PlugGen; }
	int32 PlugOutlet() const { return PlugHole; }
	void PlugPlace(FVector& At, FRotator& Rot) const;
	FVector LeadOut() const;
	double DrawW() const;
	void HostFeed(AActor* Gen, bool bNewPowered);
	void HostTakePlug(APawn* Who);
	void HostPlugWall(int32 Socket, int32 Outlet);
	void HostPlugGenerator(AActor* Gen, int32 Outlet);
	void HostCoil();

	// ---- the switch and tank ----
	bool IsOn() const { return bOn; }
	bool MotorRunning() const { return bMotor; }
	float Bar() const { return TankBar; }
	bool HasAir() const;
	void HostSwitch();
	// Host: an air tool worked a moment (it takes air).
	void HostUseAir();
	// Host, for the upgrade check only: switched on, its tank full and the wrench's hose in a coupler.
	void HostTestFill();

	// ---- the impact wrench's hose ----
	EDIAirHose Hose() const { return HoseState; }
	APawn* HoseHolder() const { return HoseHand; }
	int32 Coupler() const { return HoseCoupler; }
	void HostTakeHose(APawn* Who);
	bool HostCouple(int32 I);
	void HostReel();

	// The reel's air hose: how far from the reel the impact wrench works on it (cm).
	static constexpr double HoseReachCm = 1000.0;
	// Where the hose goes on the wrench in a hand (its nipple under the grip), or the hand.
	static FVector WrenchNipple(const APawn* Who);

	static const FName PlugBusyName;
	static const FName HoseBusyName;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Plug;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDIRopeComponent> Lead;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> HoseTip;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDIRopeComponent> AirLine;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UTextRenderComponent> Dial;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MotorVoice;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> HissVoice;
	bool bWasOn = false;
	bool bWasTool = false;
	void PlayOnce(const TCHAR* Name, float Volume = 1.f);
	// (Host) the hose onto a wrench taken in hand near the reel, off it when it's put away or carried too far.
	void HostHoseToWrench();

	UPROPERTY(Replicated)
	bool bPowered = false;
	UPROPERTY(Replicated)
	TObjectPtr<AActor> Feed;
	UPROPERTY(Replicated)
	uint8 PlugState = 0;
	UPROPERTY(Replicated)
	TObjectPtr<APawn> PlugHand;
	UPROPERTY(Replicated)
	int32 PlugWall = -1;
	UPROPERTY(Replicated)
	TObjectPtr<AActor> PlugGen;
	UPROPERTY(Replicated)
	int32 PlugHole = 0;
	UPROPERTY(Replicated)
	bool bOn = false;
	UPROPERTY(Replicated)
	bool bMotor = false;
	UPROPERTY(Replicated)
	float TankBar = 0.f;
	UPROPERTY(Replicated)
	EDIAirHose HoseState = EDIAirHose::Reel;
	UPROPERTY(Replicated)
	TObjectPtr<APawn> HoseHand;
	UPROPERTY(Replicated)
	int32 HoseCoupler = -1;

	// (Host) how long an air tool goes on taking air without another word.
	float UsingFor = 0.f;
	float SentBar = -1.f;
	bool bWasMotor = false;
	mutable TWeakObjectPtr<AActor> PropFound, ReelFound;
	void Follow();
	void Draw();
};

// Every player's hands on the bench machines (left click): the compressor's plug, red switch and the impact
// wrench's hose; the parts washer's tray, pump switch and brush (Bench/DIPartsWasher). They tick before the
// workshop's hands, so a click on a part in the washer's tray scrubs it rather than picking it up.
UCLASS(ClassGroup = (DeadIron))
class UDIBenchHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIBenchHands();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	static constexpr float Reach = 260.f;
	static constexpr float HostNear = 450.f;
	static const FName Claim;

	// What the clicks do, sent to the host (the tests call these too).
	UFUNCTION(Server, Reliable)
	void ServerTakePlug();
	UFUNCTION(Server, Reliable)
	void ServerPlug(int32 Socket, AActor* Gen);
	UFUNCTION(Server, Reliable)
	void ServerCoil();
	UFUNCTION(Server, Reliable)
	void ServerSwitch();
	UFUNCTION(Server, Reliable)
	void ServerTakeHose();
	UFUNCTION(Server, Reliable)
	void ServerCouple(int32 Coupler);
	UFUNCTION(Server, Reliable)
	void ServerReel();
	UFUNCTION(Server, Reliable)
	void ServerLayInTray();
	UFUNCTION(Server, Reliable)
	void ServerPump();
	UFUNCTION(Server, Reliable)
	void ServerScrubbed(ADILoosePart* L, float Share);
	// The tyre changer (Bench/ADITyreChanger): the carried wheel laid on its turntable; a button clicked (Held 0) or
	// held a while longer (Held seconds, sent every quarter second while held).
	UFUNCTION(Server, Reliable)
	void ServerLayOnChanger();
	UFUNCTION(Server, Reliable)
	void ServerChangerButton(int32 Button, float Held);
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);

	// The share of the part in the washer's tray scrubbed on this machine (-1: not scrubbing one).
	float ScrubShare() const;

private:
	APlayerController* LocalPC() const;
	void Local();
	// The parts washer's part of it; true if it took the look (and the click).
	bool Washer(APlayerController* PC, float Dt);
	// The tyre changer's; true if it took the look (and the click).
	bool Changer(APlayerController* PC, float Dt);
	float ChangerHeld = 0.f;
	double ChangerSendAt = 0.0;
	TSharedPtr<FDISprayJob> Scrub;
	TWeakObjectPtr<ADILoosePart> Scrubbing;
	float ShareSent = 0.f;
	double SendAt = 0.0;
	float LastDt = 0.f;
	AActor* GeneratorLookedAt(const FVector& Eye, const FVector& Dir, float& Dist) const;
	bool bBound = false;
	double NextEnsure = 0.0;
};
