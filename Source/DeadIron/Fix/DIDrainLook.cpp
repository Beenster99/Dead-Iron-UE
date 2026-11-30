#include "Fix/DIDrainLook.h"

#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fix/DIFixComponent.h"
#include "Kit/DIDrainTub.h"
#include "Kit/DIFluidDraw.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DITeardownComponent.h"

// The puddles are the leaks thread's (one system for leaks, drips and drains). Until their subsystem is
// in the build, what isn't caught is only counted and logged.
#if __has_include("Leak/DILeakSubsystem.h")
#include "Leak/DILeakSubsystem.h"
#define DI_HAS_PUDDLES 1
#else
#define DI_HAS_PUDDLES 0
#endif

namespace DIDrainLookDetail
{
// The tap: a brass plug-cock (a filler cap's drum and bar, Sim/Kit/Fluids CapShape, hung upside down).
constexpr float TapRadius = 1.3f;
// How thick a stream is drawn (cm across) for a litre a second, and the least.
constexpr float StreamPerLitre = 1.6f, StreamLeast = 0.35f;
// How often the host passes what's spilt to the puddles (s).
constexpr float SpillEvery = 0.25f;

FLinearColor OilColour(float Dirt)
{
	// Fresh oil amber, spent oil black.
	return FMath::Lerp(DIFluidDraw::FluidColour(TEXT("engineOil")), DIFluidDraw::FluidColour(TEXT("usedOil")), FMath::Clamp(Dirt, 0.f, 1.f));
}

FLinearColor CoolantColour(float Dirt)
{
	// Fresh coolant green, spent coolant rusty brown.
	return FMath::Lerp(DIFluidDraw::FluidColour(TEXT("coolant")), FLinearColor(0.32f, 0.17f, 0.07f), FMath::Clamp(Dirt, 0.f, 1.f));
}
} // namespace DIDrainLookDetail

using namespace DIDrainLookDetail;

UDIDrainLook::UDIDrainLook()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

UDIFixComponent* UDIDrainLook::Fix() const { return GetOwner() ? GetOwner()->FindComponentByClass<UDIFixComponent>() : nullptr; }

bool UDIDrainLook::StreamShown(bool bOil) const
{
	const UStaticMeshComponent* S = Streams[bOil ? 0 : 1];
	return S && S->IsVisible();
}

void UDIDrainLook::Build()
{
	bBuilt = true;
	AActor* O = GetOwner();
	if (!O || GetNetMode() == NM_DedicatedServer) return;
	Tap = DIFluidDraw::Make(O, O->GetRootComponent(), DIFluidDraw::CapOf(TapRadius), DIFluidDraw::Solid(O, FLinearColor(0.62f, 0.46f, 0.18f)), TEXT("RadiatorTap"));
	if (Tap)
	{
		Tap->SetUsingAbsoluteLocation(true);
		Tap->SetUsingAbsoluteRotation(true);
		Tap->SetVisibility(false);
	}
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	for (int32 i = 0; i < 2; i++)
	{
		UStaticMeshComponent* S = NewObject<UStaticMeshComponent>(O, i == 0 ? FName(TEXT("OilStream")) : FName(TEXT("CoolantStream")));
		S->SetupAttachment(O->GetRootComponent());
		S->SetUsingAbsoluteLocation(true);
		S->SetUsingAbsoluteRotation(true);
		S->SetUsingAbsoluteScale(true);
		if (Cyl) S->SetStaticMesh(Cyl);
		S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		S->SetCastShadow(false);
		StreamLooks[i] = DIFluidDraw::Solid(O, i == 0 ? OilColour(0.f) : CoolantColour(0.f));
		if (StreamLooks[i]) S->SetMaterial(0, StreamLooks[i]);
		S->SetVisibility(false);
		S->RegisterComponent();
		Streams[i] = S;
	}
}

void UDIDrainLook::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetOwnerRole() == ROLE_Authority)
	{
		SpillClock += DeltaTime;
		if (SpillClock >= SpillEvery)
		{
			SpillClock = 0.f;
			HostFlushSpills();
		}
	}
	if (GetNetMode() == NM_DedicatedServer) return;
	if (!bBuilt) Build();
	DrawTap(DeltaTime);
	DrawStream(0, DeltaTime);
	DrawStream(1, DeltaTime);
}

void UDIDrainLook::DrawTap(float Dt)
{
	if (!Tap) return;
	const UDIFixComponent* F = Fix();
	const ADITruck* T = Cast<ADITruck>(GetOwner());
	const UDITeardownComponent* TD = T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
	FVector At;
	const bool bHere = F && T && F->PointAt(EDIServicePoint::RadTap, At) && !(TD && TD->IsGone(TEXT("radiator")));
	if (Tap->IsVisible() != bHere) Tap->SetVisibility(bHere);
	if (!bHere) return;
	const bool bOpen = F->View().bRadTap;
	bTapOpenShown = bOpen;
	TapTurn = FMath::FInterpConstantTo(TapTurn, bOpen ? 1.f : 0.f, Dt, 5.f);
	// Hung under her radiator, its bar at the bottom: across her shut, turned a quarter along her open.
	const FVector Up = T->GetActorUpVector();
	const FRotator Her = T->GetActorRotation();
	const FQuat Down = FQuat(T->GetActorRightVector(), PI) * Her.Quaternion();
	const FQuat Turn(Up, FMath::DegreesToRadians(90.f * TapTurn));
	Tap->SetWorldLocationAndRotation(At, Turn * Down);
}

void UDIDrainLook::DrawStream(int32 Which, float Dt)
{
	UStaticMeshComponent* S = Streams[Which];
	const UDIFixComponent* F = Fix();
	if (!S || !F) return;
	const bool bOil = Which == 0;
	const FDIFixView& V = F->View();
	const float Rate = bOil ? V.OilRun : V.WaterRun;
	FVector From;
	bool bShow = Rate > 0.f && F->DrainAt(bOil, From);
	if (bShow)
	{
		// Down to whatever it falls on: a tub, the floor, the ground (not her).
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIDrainStream), false);
		Q.AddIgnoredActor(GetOwner());
		FHitResult Hit;
		const FVector To = GetWorld()->LineTraceSingleByChannel(Hit, From, From - FVector(0, 0, 400), ECC_Visibility, Q) ? Hit.ImpactPoint : From - FVector(0, 0, 100);
		const double Len = FMath::Max(1.0, From.Z - To.Z);
		const float Wob = 1.f + 0.1f * FMath::Sin(float(GetWorld()->GetTimeSeconds()) * (bOil ? 17.f : 23.f));
		const float Cm = FMath::Max(StreamLeast, StreamPerLitre * FMath::Sqrt(Rate)) * Wob;
		S->SetWorldLocationAndRotation(FVector(From.X, From.Y, From.Z - Len * 0.5), FQuat::Identity);
		S->SetWorldScale3D(FVector(Cm / 100.f, Cm / 100.f, Len / 100.0));
		if (StreamLooks[Which]) StreamLooks[Which]->SetVectorParameterValue(TEXT("Color"), bOil ? OilColour(V.OilDirt) : CoolantColour(V.WaterDirt));
	}
	if (S->IsVisible() != bShow) S->SetVisibility(bShow);
}

void UDIDrainLook::HostCatch(float OilLitres, float CoolantLitres)
{
	UDIFixComponent* F = Fix();
	if (!F) return;
	for (int32 i = 0; i < 2; i++)
	{
		const bool bOil = i == 0;
		const float L = bOil ? OilLitres : CoolantLitres;
		if (L <= 0.f) continue;
		FVector From;
		if (!F->DrainAt(bOil, From)) continue;
		float Took = 0.f;
		if (ADIDrainTub* Tub = ADIDrainTub::UnderPoint(GetWorld(), From)) Took = bOil ? Tub->HostCatch(L, 0.f) : Tub->HostCatch(0.f, L);
		Caught[i] += Took;
		SpillOwed[i] += L - Took;
	}
}

void UDIDrainLook::HostFlushSpills()
{
	UDIFixComponent* F = Fix();
	for (int32 i = 0; i < 2; i++)
	{
		const float L = SpillOwed[i];
		if (L <= 0.f) continue;
		SpillOwed[i] = 0.f;
		Spilt[i] += L;
		const bool bOil = i == 0;
		FVector From;
		if (!F || !F->DrainAt(bOil, From)) continue;
#if DI_HAS_PUDDLES
		UDILeakSubsystem::HostSpill(this, From, L, bOil ? DeadIronLeak::EFluid::Oil : DeadIronLeak::EFluid::Coolant, GetOwner());
#else
		UE_LOG(LogDeadIron, Verbose, TEXT("[DeadIron] drain: %.2f l of %s spilt at %s"), L, bOil ? TEXT("oil") : TEXT("coolant"), *From.ToString());
#endif
	}
}
