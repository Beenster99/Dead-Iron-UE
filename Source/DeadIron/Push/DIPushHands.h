// A player's hands on a vehicle they push (Docs/Push.md): added to every ADICharacter by UDIPushSubsystem.
//
// The owner's machine: the Push key (P, a controller's LB + D-pad down) facing a vehicle near enough to
// touch, hands empty, leans them on her; the key again (or walking off, getting in, taking something in
// hand) stops. While they lean on her, walking into her pushes (the host works out the shove: the
// rules are Sim/Push). The prompt says how it goes: her handbrake on, in gear, wants another pair of
// hands, heavy going on soft ground.
// The host: where their hands meet her (a level trace along the way they face, from their chest) and how
// hard they walk into her, each frame, for UDIPushSubsystem's shove on her truck sim.
// Every machine: they lean in (Lean), which the avatar shows (Avatar/DIAvatarComponent: FAvatarIn.PushLean),
// and they walk at a pushing pace.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DIPushHands.generated.h"

class ADICharacter;
class ADITruck;
class APlayerController;
class UDIKitComponent;

// What the host tells the pusher (owner only): why she doesn't go, how many push her and want to.
USTRUCT()
struct FDIPushShown
{
	GENERATED_BODY()

	UPROPERTY() uint8 Why = 0;     // DeadIronPush::EWhy, or NotTouching
	UPROPERTY() uint8 Team = 0;    // how many are leaning on her now
	UPROPERTY() uint8 Want = 0;    // how many she wants (0: never)
	UPROPERTY() uint8 Place = 0;   // DeadIronPush::EPlace where she stands
	UPROPERTY() uint8 Speed = 0;   // her speed, cm/s
	static constexpr uint8 NotTouching = 10;
	bool operator==(const FDIPushShown& O) const { return Why == O.Why && Team == O.Team && Want == O.Want && Place == O.Place && Speed == O.Speed; }
	bool operator!=(const FDIPushShown& O) const { return !(*this == O); }
};

UCLASS(ClassGroup = (DeadIron))
class UDIPushHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIPushHands();

	static UDIPushHands* Of(const AActor* Owner);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	// ---- every machine ----
	// The vehicle they lean on, or null.
	ADITruck* Pushing() const { return Target; }
	// How far they lean in (0 none .. 1 shoving hard), for the avatar.
	float Lean() const { return LeanNow; }
	// The owner's machine (and the host): how it goes.
	const FDIPushShown& Shown() const { return Status; }

	// Where their hands go to touch her: the trace from their chest along the way they face, at a few
	// heights over their feet (115, 90, 140 cm), as far as Reach past their capsule.
	static constexpr float Reach = 55.f;
	// How far the host lets them be from her before they let go (cm, their feet from her nearest point).
	static constexpr float LetGoAt = 250.f;
	// Walking while leaning on her: this share of a walk.
	static constexpr float Pace = 0.45f;
	// Where they touch her (world), facing (unit, level), along a trace from Owner; null if nothing of hers.
	static bool Touch(const AActor* Owner, const ADITruck* Only, FVector& OutAt, FVector& OutDir, ADITruck** OutTruck = nullptr);

	// ---- host ----
	// Lean on her (or let go: null). Refused with why (said to them) if they can't.
	FString HostPush(ADITruck* Truck);
	// This frame's pusher for the subsystem: their hands on her (world cm), facing, effort 0..1. False if not touching.
	bool HostPusher(FVector& At, FVector& Dir, float& Effort) const;
	void HostSetShown(const FDIPushShown& S);
	// (The hands-off check's stand-in second person, Push/DIPushTest: a character with no controller of its
	// own, walked by the test, that keeps leaning on her.)
	void HostMakeStandIn() { bStandIn = true; }

	// ---- the owner's machine ----
	// The vehicle the Push key would lean them on now (facing her, near enough), or null (the tests look).
	ADITruck* CanPush() const { return Facing.Get(); }

private:
	APlayerController* LocalPC() const;
	ADICharacter* Character() const;
	UDIKitComponent* Kit() const;
	void Local();
	void HostTick(float DeltaTime);
	void ApplyPace();
	FString Line() const;

	UPROPERTY(ReplicatedUsing = OnRep_Target)
	TObjectPtr<ADITruck> Target;
	UPROPERTY(Replicated)
	uint8 LeanByte = 0;
	UPROPERTY(Replicated)
	FDIPushShown Status;

	UFUNCTION()
	void OnRep_Target();
	UFUNCTION(Server, Reliable)
	void ServerPush(ADITruck* Truck);
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);

	TWeakObjectPtr<ADITruck> Facing;
	float LeanNow = 0.f;
	float Away = 0.f;          // (host) seconds out of touch
	bool bAsked = false;       // (owner) a push asked of the host, not yet seen back
	bool bStandIn = false;
	float AskedFor = 0.f;
};
