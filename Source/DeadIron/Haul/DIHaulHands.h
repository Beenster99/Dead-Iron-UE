// A player's hands at a lorry's ramps, on foot (Docs/Haul.md): added to every ADICharacter by
// UDIHaulSubsystem. The owner's machine finds the ramps they stand at and says what the Work key does
// there; the host checks they are near and does it (UDIHaulSubsystem::HostToggleRamps).
//
//   Work at her ramps' control box on her right side, empty-handed: its green UP button folds them up, its
//                       red DOWN button lets them down (12 s; hydraulic ramps quicker). One click on the
//                       button looked at; not with a truck on them.
//
//   Work at a truck's front (her tow points), empty-handed, with a tow truck's underlift or winch bar
//                       backed up to it: put her on it, or let her down off it (Sim/Vehicle/Hitch.h
//                       TowToggle). One click.
//
// What the deck says (a truck too heavy for her, home at the headboard, the winch stalled) is told to
// each player within reach of her as it happens.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DIHaulHands.generated.h"

class APlayerController;
class UDIKitComponent;
class UDITruckRamps;
class ADITruck;

UCLASS(ClassGroup = (DeadIron))
class UDIHaulHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIHaulHands();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// How near (cm) you stand to her ramps' control for the Work key; how near the host wants you; how
	// near you hear what her deck says.
	static constexpr float AtControl = 200.f;
	static constexpr float HostNear = 450.f;
	static constexpr float Hear = 2000.f;
	// The owner's machine: the ramps they stand at now (null: none).
	UDITruckRamps* At() const { return Aim.Get(); }

private:
	APlayerController* LocalPC() const;
	UDIKitComponent* Kit() const;
	void Local();
	TWeakObjectPtr<UDITruckRamps> Aim;
	TMap<TWeakObjectPtr<UDITruckRamps>, int32> Heard;
	bool bKitFirst = false;

	UFUNCTION(Server, Reliable)
	void ServerToggle(UDITruckRamps* Ramps);
	UFUNCTION(Server, Reliable)
	void ServerTow(ADITruck* Truck);
	// The owner's machine: a truck's front they look at with a tow kit behind it (false: none).
	bool LocalTow(APlayerController* PC, UDIKitComponent* K);
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);
};
