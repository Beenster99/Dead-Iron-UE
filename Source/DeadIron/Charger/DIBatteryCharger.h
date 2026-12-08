// The battery charger on the shed's bench (the "Battery charger" upgrade; Docs/Fix.md "Battery charger"). The
// person, 0.11.0: "Battery charger doesn't have any interaction points to be able to charge a flat battery - we
// need to be able to pick up the cable ends and plug them onto the battery and have a switch to switch it on -
// have the display on the charger actually show the state of charge".
//
// ADIBatteryCharger stands on the upgrade's prop (the model, Tools/upgrades/make_upgrade_models.py
// battery_charger) and draws what the model can't: its two clamps (red and black) on their leads, hung on the
// hooks on its sides, in a player's hands, or on a pair of batteries (the kit thing "batteries"); and its
// display's reading. The host owns it and it replicates. Switched on with its clamps on a pair, the pair charges
// (Sim/Fix/Charger.h: its kit amount is how flat it is).
//
// UDIChargerHands, on every player (added beside the work lights' hands), is the left mouse click: on the red
// switch under the display, on the clamps where they hang (taken in hand, with empty hands), on a pair of
// batteries with the clamps in hand (clamped on), on the clamps on a pair (hung back on the charger). Every
// prompt goes through the kit's prompt line.
#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIBatteryCharger.generated.h"

class ADIKitItem;
class APawn;
class APlayerController;
class UDIRopeComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UTextRenderComponent;

UENUM()
enum class EDIChargerClamps : uint8
{
	Parked,    // hung on the charger's hooks
	Hand,      // in a player's hands
	Battery,   // on a pair of batteries
};

UCLASS(NotPlaceable)
class ADIBatteryCharger : public AActor
{
	GENERATED_BODY()

public:
	ADIBatteryCharger();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	// The one in the world (null: none yet). Host: makes it once the level has the charger's prop.
	static ADIBatteryCharger* Find(const UObject* WorldContext);
	static ADIBatteryCharger* HostEnsure(UWorld* World);
	// A pair of batteries' charge (per cent), and set (host).
	static float ChargeOf(const ADIKitItem* Pair);
	static void HostSetCharge(ADIKitItem* Pair, float Pct);
	static bool IsPair(const ADIKitItem* It);

	// The charger's prop while the team owns the upgrade (null: not bought, or not in this level).
	AActor* Prop() const;
	// In the world: its switch, its display's middle, and where each clamp is now (0 red, 1 black).
	FVector SwitchAt() const;
	FVector DisplayAt() const;
	FVector ClampAt(int32 Which) const;
	FVector Middle() const;

	EDIChargerClamps Clamps() const { return ClampState; }
	APawn* ClampHolder() const { return Holder; }
	ADIKitItem* Charging() const { return Pair; }
	bool IsOn() const { return bOn; }
	// What its display reads now ("OFF", "- -", "37%", "FULL").
	FString Reading() const;

	// Host.
	void HostSwitch();
	bool HostTakeClamps(APawn* Who);
	bool HostClampOn(ADIKitItem* OnPair);
	void HostPark();

	// What the kit is told has the hands busy while someone holds its clamps.
	static const FName ClampBusyName;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> ClampRed;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> ClampBlack;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDIRopeComponent> LeadRed;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDIRopeComponent> LeadBlack;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UTextRenderComponent> Screen;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RedLook;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BlackLook;

	UPROPERTY(Replicated)
	EDIChargerClamps ClampState = EDIChargerClamps::Parked;
	UPROPERTY(Replicated)
	TObjectPtr<APawn> Holder;
	UPROPERTY(Replicated)
	TObjectPtr<ADIKitItem> Pair;
	UPROPERTY(Replicated)
	bool bOn = false;

	mutable TWeakObjectPtr<AActor> PropFound;
	FString Shown;
	bool bLooksMade = false;
	// A point of the charger's own (cm: x across, y out of its front, z up from its base) in the world.
	FVector OnProp(const FVector& Local) const;
	void Draw();
};

UCLASS(ClassGroup = (DeadIron))
class UDIChargerHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIChargerHands();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	static constexpr float Reach = 260.f;
	static constexpr float HostNear = 450.f;
	static const FName Claim;

	// What the clicks do, sent to the host (the tests call these too).
	UFUNCTION(Server, Reliable)
	void ServerSwitch();
	UFUNCTION(Server, Reliable)
	void ServerTakeClamps();
	UFUNCTION(Server, Reliable)
	void ServerClampOn(ADIKitItem* OnPair);
	UFUNCTION(Server, Reliable)
	void ServerPark();
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);

private:
	APlayerController* LocalPC() const;
	void Local();
	bool bBound = false;
	double NextEnsure = 0.0;
};
