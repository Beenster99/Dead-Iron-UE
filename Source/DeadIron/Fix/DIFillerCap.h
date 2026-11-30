// A truck's filler cap off her (the tank's, the radiator's, the oil filler's): a thing in the hands like
// any other (the person, 2026-11-30: "When I remove a cap from a radiator or the engine oil I need to see
// it animate, the cap will be in hand and I need to put it down somewhere, then I can fill with water or
// oil"). Taken off with a left click at the cap (Fix/UDIFixHands), it unscrews where it sat on her and
// comes up into the hand; one left click puts it down at the orange square, one picks it up again
// (Gear/DICarryHands, the one rule); carried back to her open filler, a left click screws it on. With the
// cap in hand the can can't be carried, so it is put down before she is filled.
//
// The host spawns it (Fix/UDIFillerLook::HostSpawnCap) and it remembers whose cap it is and where it
// came off; every machine plays the unscrewing from there (OffAt, OffFrom, OffUp). Its kit rows are
// fuelCap, radCap and oilCap (Data/Kit/items.json, category part: never packed). Docs/Fix.md
// "Caps, cans and pouring".
#pragma once

#include "CoreMinimal.h"
#include "Fix/DIFixTypes.h"
#include "Kit/DIKitItem.h"
#include "DIFillerCap.generated.h"

class UProceduralMeshComponent;

UCLASS()
class ADIFillerCap : public ADIKitItem
{
	GENERATED_BODY()

public:
	ADIFillerCap();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	// The cap's kit kind for a filler, the filler for a kind (None if it isn't one), its size (cm) and colour.
	static FName KindOf(EDIServicePoint P);
	static EDIServicePoint PointOf(FName Kind);
	static float RadiusOf(EDIServicePoint P);
	static FLinearColor ColourOf(EDIServicePoint P);
	// How long it takes to unscrew and come up to the hand (s); to screw back on (Fix/UDIFillerLook).
	static constexpr float UnscrewTime = 0.75f;
	static constexpr float ToHandTime = 0.35f;
	static constexpr float ScrewOnTime = 0.6f;
	// How it turns and rises as it unscrews (turns, cm).
	static constexpr float Turns = 1.5f;
	static constexpr float Rise = 2.2f;

	// Host: whose cap it is, and (bAnimate) that it has just come off her at From, her up Up.
	void HostSetFrom(AActor* InTruck, EDIServicePoint InPoint, const FVector& From, const FVector& Up, bool bAnimate);
	AActor* Truck() const { return OwnerTruck; }
	EDIServicePoint Point() const { return EDIServicePoint(PointId); }
	// Still unscrewing or on its way to the hand (for the tests).
	bool Animating() const;
	// Where its cap is drawn (world, cm).
	FVector DrawnAt() const;

protected:
	virtual void BuildShape() override;

private:
	UPROPERTY(Replicated)
	TObjectPtr<AActor> OwnerTruck;
	UPROPERTY(Replicated)
	uint8 PointId = 0;
	UPROPERTY(Replicated)
	double OffAt = -100.0;
	UPROPERTY(Replicated)
	FVector_NetQuantize10 OffFrom = FVector::ZeroVector;
	UPROPERTY(Replicated)
	FVector_NetQuantizeNormal OffUp = FVector::UpVector;

	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> CapLook;
	float Height = 3.f;
	FName DrawnFor;
	double Now() const;
	FTransform RestPose() const;
};
