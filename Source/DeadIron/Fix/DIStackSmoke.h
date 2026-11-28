// The smoke at a truck's stack (Dead Iron's exhaust smoke), on every machine that draws her: puffs that
// leave the stack's mouth with her exhaust's push, rise, spread, drift and fade. How much there is and
// what colour come from the engine model (Sim/Fix ExhaustSmoke, replicated in FDIFixView): white for
// fuel that went through unburnt (cranking on air, a cold engine), black for too much fuel (a hard pull,
// a choked filter). One instanced mesh for all of a stack's puffs, so it costs one draw.
//
// The puffs' look is /Game/Fix/M_StackSmoke (Tools/ue_build_fix.py: translucent, unlit, soft edged, its
// opacity and darkness from each instance's custom data 0 and 1). Without it they are grey spheres that
// shrink away instead of fading.
#pragma once

#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "DIStackSmoke.generated.h"

UCLASS(ClassGroup = (DeadIron))
class UDIStackSmoke : public UInstancedStaticMeshComponent
{
	GENERATED_BODY()

public:
	UDIStackSmoke();

	virtual void OnRegister() override;

	// Every frame: the stack's mouth (world, cm), the smoke's two shares (0..1), her revs, her exhaust's
	// size (her kind's FixSpec::ExhaustSize), her velocity (cm/s).
	void Feed(const FVector& At, float White, float Black, float Rpm, float Size, const FVector& Vel, float Dt);

	// Puffs alive at once at most.
	static constexpr int32 MaxPuffs = 96;

private:
	struct FPuff
	{
		FVector At, Vel;
		float Age = 0.f, Life = 2.5f, Size = 15.f, Grow = 60.f, Dark = 0.f, Thick = 1.f;
	};
	TArray<FPuff> Puffs;
	float Owed = 0.f;
	bool bFades = false;
	void Show();
};
