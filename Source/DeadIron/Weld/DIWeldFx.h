// The welder's sparks, spatter, fume and pool glow (Docs/WorkshopFx.md): the hand-authored Niagara system
// NS_DIWeld (/Game/Authored/Niagara/Workshop), fed from its welder's replicated arc on every machine that draws. The
// arc's own light stays the welder's Glare (Weld/DIWelder); the sparks bring their own small lights.
// The parameters set here are NS_DIWeld's contract in Fx/DIAuthoredFx.cpp.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DIWeldFx.generated.h"

class ADIWelder;
class UNiagaraComponent;

UCLASS()
class UDIWeldFx : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIWeldFx();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// For the tests: the system drawing it (null when missing), and how hot the pool is now (0..1).
	UNiagaraComponent* Niagara() const { return Fx; }
	float HeatNow() const { return Heat; }
	bool IsShowing() const;

	// How fast the pool heats while welding and cools after (per second).
	static constexpr float HeatUp = 1.f / 3.f, CoolDown = 1.f / 6.f;

private:
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> Fx;
	bool bTried = false;
	float Heat = 0.f;
	double Quiet = 1e9;
	// The metal's normal at the arc and the floor under it, looked up a few times a second.
	FVector Normal = FVector::UpVector;
	float FloorZ = -1e9f;
	float LookClock = 0.f;
	ADIWelder* Welder() const;
};
