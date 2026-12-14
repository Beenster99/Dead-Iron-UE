#include "Weld/DIWeldFx.h"

#include "Engine/World.h"
#include "Fx/DIAuthoredFx.h"
#include "NiagaraComponent.h"
#include "Weld/DIWelder.h"

UDIWeldFx::UDIWeldFx()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;   // (after the welder has placed its torch this frame)
	SetIsReplicatedByDefault(false);
}

ADIWelder* UDIWeldFx::Welder() const { return Cast<ADIWelder>(GetOwner()); }

bool UDIWeldFx::IsShowing() const { return Fx && Fx->IsActive(); }

void UDIWeldFx::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ADIWelder* W = Welder();
	UWorld* World = GetWorld();
	if (!W || !World || World->GetNetMode() == NM_DedicatedServer) return;
	const bool bArc = W->IsArcing() && !W->IsHidden();
	Heat = FMath::Clamp(Heat + (bArc ? HeatUp : -CoolDown) * DeltaTime, 0.f, 1.f);
	if (!bArc && Heat <= 0.f && !Fx) return;
	// Made the first time it's needed (a missing system says so once and stays undrawn: Docs/Authoring.md).
	if (!Fx && !bTried)
	{
		bTried = true;
		Fx = DIAuthoredFx::Make(W, TEXT("NS_DIWeld"), TEXT("WeldNiagara"));   // (not "WeldFx": that is this component, on the same welder)
	}
	if (!Fx) return;

	const FVector Arc = W->ArcAt();
	const FVector Tip = W->TorchTip();
	const FVector Torch = (Arc - Tip).GetSafeNormal();
	// The metal's normal at the arc and the floor below, a few times a second (not every frame).
	LookClock -= DeltaTime;
	if (bArc && LookClock <= 0.f)
	{
		LookClock = 0.15f;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWeldFx), false, W);
		FHitResult Hit;
		const FVector Way = Torch.IsNearlyZero() ? FVector(0, 0, -1) : Torch;
		if (World->LineTraceSingleByChannel(Hit, Arc - Way * 10.0, Arc + Way * 10.0, ECC_Visibility, Q)) Normal = Hit.ImpactNormal;
		else Normal = -Way;
		FHitResult Floor;
		if (World->LineTraceSingleByChannel(Floor, Arc, Arc - FVector(0, 0, 400.0), ECC_Visibility, Q)) FloorZ = float(Floor.ImpactPoint.Z);
		else FloorZ = float(Arc.Z - 100.0);
	}
	Fx->SetVariablePosition(TEXT("User.Arc"), Arc);
	Fx->SetVariableVec3(TEXT("User.Normal"), Normal);
	Fx->SetVariableVec3(TEXT("User.Torch"), Torch.IsNearlyZero() ? -Normal : Torch);
	Fx->SetVariableFloat(TEXT("User.Arcing"), bArc ? 1.f : 0.f);
	Fx->SetVariableFloat(TEXT("User.Heat"), Heat);
	Fx->SetVariableFloat(TEXT("User.FloorZ"), FloorZ);
	// Sparks fly ~2.5 m and bounce on the floor; the fume rises ~2 m.
	DIAuthoredFx::Cover(Fx, FBox(FVector(Arc.X - 250.0, Arc.Y - 250.0, FMath::Min<double>(FloorZ, Arc.Z) - 20.0), FVector(Arc.X + 250.0, Arc.Y + 250.0, Arc.Z + 220.0)));
	// On while struck or hot, and a few seconds after for the last sparks and fume.
	DIAuthoredFx::Wake(Fx, bArc || Heat > 0.f, Quiet, DeltaTime, 4.0);
}
