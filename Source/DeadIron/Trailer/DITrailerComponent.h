// A trailer's own side in Unreal (Docs/Trailer.md): on every ADITruck whose kind is a trailer (the box
// trailer), added by the host's UDITrailerSubsystem and replicated.
//
//   - What every machine sees of her coupling: which truck tows her, and how far her jockey wheel is
//     wound up (its part is drawn that much higher). The hitch itself is the truck sim's
//     (Sim/Vehicle/Hitch.h, stepped by UDITruckSubsystem on the host).
//   - Her load: things of the kit (a jerry can, the booster pack, planks, the shovel...) loaded through
//     her open rear doors ride on her floor, fitted to her (they move with her and don't slide about),
//     each in the next free place from the front; their weight is on her where they lie (the sim's
//     TruckState.Cargo and CargoAt), so a laden trailer is heavier to pull, stop and turn. Taken out
//     again from the doors, the nearest first.
//   - Walked about by hand (0.5.0, the person: "i wanted to push the trailer"): standing alone, a player
//     who clicks the Work key at her drawbar has her (the next click lets her go); her head is drawn to their hands (Sim/Vehicle/Hitch.h,
//     HitchState.Hand), so walking pulls her, walking into her pushes her, turning steers her.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DITrailerComponent.generated.h"

class ADIKitItem;
class ADITruck;
class APawn;

UCLASS(ClassGroup = (DeadIron))
class UDITrailerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDITrailerComponent();

	static UDITrailerComponent* Of(const AActor* Truck);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	ADITruck* Trailer() const;
	// Both sides.
	ADITruck* Tug() const { return TowedBy; }
	const TArray<TObjectPtr<ADIKitItem>>& Load() const { return Loaded; }
	// Where her coupling head is (world, cm), and the middle of her open doors at standing height.
	FVector CouplingAt() const;
	FVector DoorsAt() const;
	// Whether either rear door is open (or off): things go in and out only then.
	bool DoorsOpen() const;
	// A truck (not a trailer) whose tow hook is near enough her coupling to couple now, or null.
	ADITruck* HookInReach() const;
	// The loaded thing nearest her doors, or null.
	ADIKitItem* NearestToDoors() const;
	// What she carries (kg) and how much more she takes.
	float LoadKg() const;
	static constexpr float MostKg = 1200.f;

	// Host. Each returns an empty string when done, else why not (said to the player).
	FString HostHitch();
	FString HostLoadFrom(APawn* Who);
	FString HostUnloadTo(APawn* Who);
	// Take her by the drawbar (bHold) or let her go. Refused (with why) if she is coupled.
	FString HostHold(APawn* Who, bool bHold);
	// Who has her by the drawbar now (both sides), or null.
	APawn* HeldBy() const { return Holder; }
	// How far out ahead of the holder her head is drawn (cm).
	static constexpr float HandsOut = 90.f;

private:
	// A free place on her floor for a thing this size (design frame, metres), front first.
	bool FreePlace(const FVector& SizeCm, FVector& OutWorld) const;
	void HostTick();
	void DrawJockey();

	UPROPERTY(Replicated)
	TObjectPtr<ADITruck> TowedBy;
	UPROPERTY(Replicated)
	float JockeyUp = 0.f; // m
	UPROPERTY(Replicated)
	TArray<TObjectPtr<ADIKitItem>> Loaded;
	UPROPERTY(Replicated)
	TObjectPtr<APawn> Holder;

	bool bJockeyRest = false;
	FVector JockeyRest = FVector::ZeroVector;
};
