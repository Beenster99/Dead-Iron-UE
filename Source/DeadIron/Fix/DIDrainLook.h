// Her drains as they are seen (Docs/Fix.md "Oil changes and coolant flushes"): the brass drain tap at the
// bottom of her radiator, its T-handle across her when shut and along her when open, and what runs out of
// her: a stream of oil from her sump plug's hole and of coolant from the tap, down to whatever it falls
// on, as thick as it runs. Added to every truck by UDIFixComponent; draws on every machine but a dedicated
// server, from her replicated view (FDIFixView bRadTap, OilRun, WaterRun).
//
// Host: what ran out of her each tick (UDIFixComponent::HostAfterTick) falls into a drain tub or the waste
// drum's funnel lying under the hole (Kit/ADIDrainTub::UnderPoint), and what it doesn't take (none there,
// or full) lands on the ground as a puddle (the leaks' one puddle system, Leak/UDILeakSubsystem::HostSpill).
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DIDrainLook.generated.h"

class UDIFixComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class UStaticMeshComponent;

UCLASS(ClassGroup = (DeadIron))
class UDIDrainLook : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIDrainLook();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// Host: this tick's oil and coolant out of her (litres): into a tub under her, or spilt.
	void HostCatch(float OilLitres, float CoolantLitres);
	// Host, for the tests: litres caught in a tub or drum, and spilt on the ground, since she was made.
	float HostCaught(bool bOil) const { return Caught[bOil ? 0 : 1]; }
	float HostSpilt(bool bOil) const { return Spilt[bOil ? 0 : 1]; }

	// Whether the tap is drawn open, and whether a stream is drawn (for the tests).
	bool TapShownOpen() const { return bTapOpenShown; }
	bool StreamShown(bool bOil) const;

private:
	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> Tap;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Streams[2];
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> StreamLooks[2];
	bool bBuilt = false;
	bool bTapOpenShown = false;
	float TapTurn = 0.f; // 0 shut .. 1 open, as drawn (it turns over a fifth of a second)

	// Host: what's caught and spilt, and what is waiting to be spilt (sent a few times a second).
	float Caught[2] = {0.f, 0.f};
	float Spilt[2] = {0.f, 0.f};
	float SpillOwed[2] = {0.f, 0.f};
	float SpillClock = 0.f;

	UDIFixComponent* Fix() const;
	void Build();
	void DrawTap(float Dt);
	void DrawStream(int32 Which, float Dt);
	void HostFlushSpills();
};
