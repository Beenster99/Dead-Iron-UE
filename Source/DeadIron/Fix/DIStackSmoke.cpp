#include "Fix/DIStackSmoke.h"

#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace DIStackSmokeDetail
{
// The puffs' push out of the stack (cm/s) at idle and per 1,000 rpm, how fast they slow in the air
// (1/s), how fast they rise of themselves (cm/s), and the wind they drift on (cm/s).
constexpr float PushIdle = 180.f, PushPerK = 260.f, Drag = 1.6f, Rise = 70.f;
const FVector Wind(40.f, 25.f, 0.f);
// Puffs a second at a share of 1, at idle and per 1,000 rpm.
constexpr float RateIdle = 14.f, RatePerK = 14.f;
} // namespace DIStackSmokeDetail

UDIStackSmoke::UDIStackSmoke()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	CastShadow = false;
	bCastDynamicShadow = false;
	SetUsingAbsoluteLocation(true);
	SetUsingAbsoluteRotation(true);
	SetUsingAbsoluteScale(true);
	NumCustomDataFloats = 2;
	SetCanEverAffectNavigation(false);
}

void UDIStackSmoke::OnRegister()
{
	Super::OnRegister();
	if (!GetStaticMesh())
		SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Fix/M_StackSmoke.M_StackSmoke"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		SetMaterial(0, M);
		bFades = true;
	}
	SetWorldTransform(FTransform::Identity);
}

void UDIStackSmoke::Feed(const FVector& At, float White, float Black, float Rpm, float Size, const FVector& Vel, float Dt)
{
	using namespace DIStackSmokeDetail;
	if (Dt <= 0.f) return;
	Dt = FMath::Min(Dt, 0.1f);
	const float Share = FMath::Clamp(White + Black, 0.f, 1.f);
	const float K = FMath::Abs(Rpm) / 1000.f;
	// New puffs, as many as are owed this frame.
	if (Share > 0.01f && FMath::Abs(Rpm) > 30.f)
	{
		Owed += Share * (RateIdle + RatePerK * K) * Dt;
		const float Dark = FMath::Clamp(Black / FMath::Max(Share, 0.01f), 0.f, 1.f);
		while (Owed >= 1.f && Puffs.Num() < MaxPuffs)
		{
			Owed -= 1.f;
			FPuff P;
			P.At = At + FMath::VRand() * 3.f * Size;
			// Out of the stack, up, with her own speed in it (the air takes it off them).
			P.Vel = Vel + FVector(0, 0, PushIdle + PushPerK * K) + FMath::VRand() * 25.f;
			P.Life = FMath::FRandRange(2.0f, 3.2f) * (0.6f + 0.4f * Share);
			P.Size = 14.f * Size;
			P.Grow = (50.f + 40.f * Share) * Size;
			P.Dark = Dark;
			P.Thick = 0.25f + 0.75f * Share;
			Puffs.Add(P);
		}
		Owed = FMath::Min(Owed, 1.f);
	}
	else Owed = 0.f;
	// The air slows them toward the wind; they rise, spread and fade.
	const float Slow = FMath::Exp(-Drag * Dt);
	for (int32 I = Puffs.Num() - 1; I >= 0; --I)
	{
		FPuff& P = Puffs[I];
		P.Age += Dt;
		if (P.Age >= P.Life)
		{
			Puffs.RemoveAtSwap(I, EAllowShrinking::No);
			continue;
		}
		P.Vel = Wind + FVector(0, 0, Rise) + (P.Vel - Wind - FVector(0, 0, Rise)) * Slow;
		P.At += P.Vel * Dt;
	}
	Show();
}

void UDIStackSmoke::Show()
{
	// Grown or shrunk to the puffs alive now (a few at a time, so it never rebuilds every frame).
	const int32 Have = GetInstanceCount();
	if (Have < Puffs.Num())
	{
		TArray<FTransform> More;
		More.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.01f)), Puffs.Num() - Have);
		AddInstances(More, false, true);
	}
	else if (Have > Puffs.Num() + 16 || (Puffs.Num() == 0 && Have > 0))
	{
		ClearInstances();
		if (Puffs.Num())
		{
			TArray<FTransform> All;
			All.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.01f)), Puffs.Num());
			AddInstances(All, false, true);
		}
	}
	const int32 N = GetInstanceCount();
	if (!N) return;
	TArray<FTransform> Xf;
	Xf.SetNum(N);
	for (int32 I = 0; I < N; ++I)
	{
		if (I >= Puffs.Num())
		{
			Xf[I] = FTransform(FQuat::Identity, FVector(0, 0, -1e6f), FVector(0.001f));
			continue;
		}
		const FPuff& P = Puffs[I];
		const float U = P.Age / P.Life;
		// The basic sphere is 100 cm across.
		float D = P.Size + P.Grow * P.Age;
		if (!bFades) D *= (1.f - U) * P.Thick;
		Xf[I] = FTransform(FQuat::Identity, P.At, FVector(FMath::Max(D, 0.1f) / 100.f));
		if (bFades)
		{
			// Thickest just after it leaves the stack, gone by the end of its life.
			const float Opacity = P.Thick * FMath::Min(1.f, U * 8.f) * FMath::Square(1.f - U);
			SetCustomDataValue(I, 0, Opacity, false);
			SetCustomDataValue(I, 1, P.Dark, false);
		}
	}
	BatchUpdateInstancesTransforms(0, Xf, true, true, true);
}
