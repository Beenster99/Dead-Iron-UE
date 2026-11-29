#include "Exhaust/DIExhaustComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/Paths.h"
#include "Sim/Exhaust/Plume.h"
#include "UObject/UnrealType.h"

namespace DIExhaustDetail
{
// Level of detail by the camera's distance (cm): every puff inside Near, a quarter by Far, none past
// Gone; the fog volumes only inside FogNear (where the engine's volumetric fog has the detail for them).
constexpr float Near = 4000.f, Far = 15000.f, Gone = 30000.f, FogNear = 6000.f;
// The fog volumes' forward scattering (silver edges with the sun behind the smoke).
constexpr float PhaseG = 0.55f;

inline FVector ToCm(const DeadIronExhaust::P3& P) { return FVector(P.X, P.Y, P.Z) * 100.0; }
inline DeadIronExhaust::P3 ToM(const FVector& V) { return {V.X / 100.0, V.Y / 100.0, V.Z / 100.0}; }

// (The Local Fog Volume component's settings, set by name, so this builds whatever its C++ setters are called.)
void SetFloat(UObject* O, const TCHAR* Name, float V)
{
	if (FFloatProperty* P = FindFProperty<FFloatProperty>(O->GetClass(), Name)) P->SetPropertyValue_InContainer(O, V);
}
void SetColour(UObject* O, const TCHAR* Name, const FLinearColor& C)
{
	if (FStructProperty* P = FindFProperty<FStructProperty>(O->GetClass(), Name))
		if (P->Struct == TBaseStructure<FLinearColor>::Get()) *P->ContainerPtrToValuePtr<FLinearColor>(O) = C;
}

// Steam off a boiling radiator: white, quick, rising hard.
DeadIronExhaust::ExhaustLook SteamLook(const DeadIronExhaust::LookSpec& L, double Steam)
{
	DeadIronExhaust::ExhaustLook S;
	S.Colour = L.Steam;
	S.Opacity = FMath::Clamp(0.25 + 0.6 * Steam, 0.0, 0.85);
	S.Rate = Steam > 0.01 ? 6 + 22 * Steam : 0;
	S.Radius = 0.08;
	S.Grow = 0.6;
	S.Life = 1.6;
	S.Push = 1.0 + 1.5 * Steam;
	S.Heat = 1;
	S.Share = Steam;
	return S;
}
} // namespace DIExhaustDetail

UDIExhaustComponent::UDIExhaustComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}
UDIExhaustComponent::UDIExhaustComponent(FVTableHelper& Helper) : Super(Helper) {}
UDIExhaustComponent::~UDIExhaustComponent() = default;

const DeadIronExhaust::LookSpec& UDIExhaustComponent::Spec()
{
	static DeadIronExhaust::LookSpec S;
	static bool bLoaded = false;
	if (!bLoaded)
	{
		bLoaded = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Exhaust/exhaust.json"));
		std::string Error;
		if (DeadIronExhaust::LookSpec::LoadFile(TCHAR_TO_UTF8(*Path), S, &Error))
			{ UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] exhaust: look from %s (%d kinds)"), *Path, int32(S.Kinds.size())); }
		else
			{ UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] exhaust: couldn't read %s (%s): the built-in look"), *Path, UTF8_TO_TCHAR(Error.c_str())); }
	}
	return S;
}

void UDIExhaustComponent::OnRegister()
{
	Super::OnRegister();
	if (GetNetMode() == NM_DedicatedServer) return;
	const uint32 Seed = uint32(GetTypeHash(GetOwner() ? GetOwner()->GetName() : GetName())) | 1u;
	Stack = MakeUnique<DeadIronExhaust::Plume>(StackPuffs, Seed);
	Steam = MakeUnique<DeadIronExhaust::Plume>(SteamPuffs, Seed * 7919u + 1u);
	MakeParts();
}

void UDIExhaustComponent::OnUnregister()
{
	// (Re-registered, it makes them afresh; with the world going, the truck takes them with her.)
	const UWorld* W = GetWorld();
	if (W && !W->bIsTearingDown)
	{
		for (USceneComponent* C : Fog)
			if (IsValid(C)) C->DestroyComponent();
		if (IsValid(Puffs)) Puffs->DestroyComponent();
		if (IsValid(HazeStack)) HazeStack->DestroyComponent();
		if (IsValid(HazeRadiator)) HazeRadiator->DestroyComponent();
	}
	Fog.Reset();
	HazeMids.Reset();
	Puffs = nullptr;
	HazeStack = nullptr;
	HazeRadiator = nullptr;
	Super::OnUnregister();
}

void UDIExhaustComponent::MakeParts()
{
	AActor* Holder = GetOwner();
	if (!Holder) return;
	// The puffs: one instanced mesh for both plumes.
	Puffs = NewObject<UInstancedStaticMeshComponent>(Holder, TEXT("ExhaustPuffs"));
	Puffs->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Puffs->SetGenerateOverlapEvents(false);
	Puffs->CastShadow = false;
	Puffs->bCastDynamicShadow = false;
	Puffs->SetCanEverAffectNavigation(false);
	Puffs->SetUsingAbsoluteLocation(true);
	Puffs->SetUsingAbsoluteRotation(true);
	Puffs->SetUsingAbsoluteScale(true);
	Puffs->NumCustomDataFloats = 5; // opacity, red, green, blue, seed
	Puffs->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Exhaust/M_DIExhaustSmoke.M_DIExhaustSmoke"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		Puffs->SetMaterial(0, M);
		bFades = true;
	}
	Puffs->RegisterComponent();
	Puffs->SetWorldTransform(FTransform::Identity);

	// The plume's body: the engine's Local Fog Volumes, lit and shadowed by its volumetric fog.
	UClass* FogClass = FindObject<UClass>(nullptr, TEXT("/Script/Engine.LocalFogVolumeComponent"));
	if (FogClass && FogClass->IsChildOf(USceneComponent::StaticClass()))
	{
		for (int32 I = 0; I < StackFog + SteamFog; ++I)
		{
			USceneComponent* C = NewObject<USceneComponent>(Holder, FogClass, *FString::Printf(TEXT("ExhaustFog%d"), I));
			C->SetMobility(EComponentMobility::Movable);
			C->SetUsingAbsoluteLocation(true);
			C->SetUsingAbsoluteRotation(true);
			C->SetUsingAbsoluteScale(true);
			DIExhaustDetail::SetFloat(C, TEXT("HeightFogExtinction"), 0.f);
			DIExhaustDetail::SetFloat(C, TEXT("RadialFogExtinction"), 0.f);
			DIExhaustDetail::SetFloat(C, TEXT("FogPhaseG"), DIExhaustDetail::PhaseG);
			DIExhaustDetail::SetColour(C, TEXT("FogEmissive"), FLinearColor::Black);
			C->RegisterComponent();
			C->SetWorldTransform(FTransform::Identity);
			if (FogUnitCm <= 0.f)
			{
				C->UpdateBounds();
				FogUnitCm = C->Bounds.SphereRadius > 1.f ? float(C->Bounds.SphereRadius) : 100.f;
			}
			C->SetVisibility(false);
			Fog.Add(C);
		}
		static bool bSaid = false;
		if (!bSaid)
		{
			bSaid = true;
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] exhaust: %d fog volumes a truck, %.0f cm across at scale 1; puffs %s"), Fog.Num(), 2.f * FogUnitCm,
				bFades ? TEXT("wear M_DIExhaustSmoke") : TEXT("are grey spheres (run Tools/ue_build_exhaust.py)"));
		}
	}
	else
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] exhaust: no Local Fog Volume component in this engine: the smoke has no volumetric body"));
	}

	// Heat haze: a pane over her stack and one over her radiator.
	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	UMaterialInterface* HazeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Exhaust/M_DIHeatHaze.M_DIHeatHaze"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (Plane && HazeMat)
	{
		for (int32 I = 0; I < 2; ++I)
		{
			UStaticMeshComponent* P = NewObject<UStaticMeshComponent>(Holder, I ? TEXT("HazeRadiator") : TEXT("HazeStack"));
			P->SetStaticMesh(Plane);
			P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			P->SetGenerateOverlapEvents(false);
			P->CastShadow = false;
			P->SetCanEverAffectNavigation(false);
			P->SetUsingAbsoluteLocation(true);
			P->SetUsingAbsoluteRotation(true);
			P->SetUsingAbsoluteScale(true);
			UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(HazeMat, this);
			Mid->SetScalarParameterValue(TEXT("Seed"), float(I) * 17.31f + FMath::FRand() * 10.f);
			P->SetMaterial(0, Mid);
			P->RegisterComponent();
			P->SetVisibility(false);
			HazeMids.Add(Mid);
			(I ? HazeRadiator : HazeStack) = P;
		}
	}
}

void UDIExhaustComponent::SetPreview(bool bOn, const DeadIronExhaust::ExhaustIn& In)
{
	bPreview = bOn;
	PreviewIn = In;
}

int32 UDIExhaustComponent::PuffsShown() const
{
	return (Stack ? int32(Stack->All().size()) : 0) + (Steam ? int32(Steam->All().size()) : 0);
}

bool UDIExhaustComponent::EyeAt(FVector& Out) const
{
	const UWorld* W = GetWorld();
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager) return false;
	Out = PC->PlayerCameraManager->GetCameraLocation();
	return true;
}

FVector UDIExhaustComponent::WindNow(float& Rain) const
{
	// The weather's wind (MPC_Weather: Wind the strength 0..1, WindX/WindY the way it blows), as m/s.
	static TWeakObjectPtr<UMaterialParameterCollection> Mpc;
	static bool bTried = false;
	if (!bTried)
	{
		bTried = true;
		Mpc = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Weather/MPC_Weather.MPC_Weather"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	Rain = 0.f;
	float Strength = 0.25f, X = 0.8f, Y = 0.6f;
	if (UWorld* W = GetWorld())
		if (Mpc.IsValid())
			if (UMaterialParameterCollectionInstance* I = W->GetParameterCollectionInstance(Mpc.Get()))
			{
				I->GetScalarParameterValue(TEXT("Wind"), Strength);
				I->GetScalarParameterValue(TEXT("WindX"), X);
				I->GetScalarParameterValue(TEXT("WindY"), Y);
				I->GetScalarParameterValue(TEXT("Rain"), Rain);
			}
	const FVector2D D = FVector2D(X, Y).GetSafeNormal();
	const float Speed = 0.4f + 7.f * FMath::Clamp(Strength, 0.f, 1.f);
	return FVector(D.X * Speed, D.Y * Speed, 0.f);
}

void UDIExhaustComponent::Feed(const FDIExhaustFeed& F, float Dt)
{
	using namespace DIExhaustDetail;
	if (!Stack || !Steam || Dt <= 0.f) return;
	const DeadIronExhaust::LookSpec& L = Spec();
	float Rain = 0.f;
	const FVector Wind = WindNow(Rain);
	DeadIronExhaust::ExhaustIn In = bPreview ? PreviewIn : F.In;
	In.Rain = FMath::Max<double>(In.Rain, Rain);
	Look = DeadIronExhaust::Look(L, In);

	FVector Eye = F.Stack;
	const bool bEye = EyeAt(Eye);
	const float Dist = bEye ? float(FVector::Dist(Eye, F.Stack)) : 0.f;
	const float Scale = Dist < Near ? 1.f : (Dist < Far ? FMath::Lerp(1.f, 0.25f, (Dist - Near) / (Far - Near)) : (Dist < Gone ? 0.25f : 0.f));

	const DeadIronExhaust::P3 V = ToM(F.Velocity), Wm(Wind.X, Wind.Y, 0);
	Stack->Step(Dt, ToM(F.Stack), V, DeadIronExhaust::P3(F.Out.X, F.Out.Y, F.Out.Z), Look, Wm, Scale);
	const DeadIronExhaust::ExhaustLook SteamL = SteamLook(L, F.bRadiator ? Look.Steam : 0.0);
	Steam->Step(Dt, ToM(F.Radiator), V, DeadIronExhaust::P3(0, 0, 1), SteamL, Wm, Scale);
	ShowPuffs();
	ShowFog(Eye, Dist);

	// Heat haze: none far off, where it wouldn't be seen.
	const float Fade = Dist < 3000.f ? 1.f : FMath::Clamp(1.f - (Dist - 3000.f) / 3000.f, 0.f, 1.f);
	const float Size = float(In.Size);
	HazeNow = float(FMath::Max(Look.HazeStack, Look.HazeRadiator)) * Fade;
	if (HazeMids.Num() == 2)
	{
		ShowHaze(HazeStack, HazeMids[0], F.Stack, float(Look.HazeStack) * Fade, 90.f * Size, Eye);
		ShowHaze(HazeRadiator, HazeMids[1], F.Radiator, F.bRadiator ? float(Look.HazeRadiator) * Fade : 0.f, 70.f * FMath::Max(1.f, Size), Eye);
	}
}

void UDIExhaustComponent::ShowPuffs()
{
	if (!Puffs) return;
	const std::vector<DeadIronExhaust::Puff>& A = Stack->All();
	const std::vector<DeadIronExhaust::Puff>& B = Steam->All();
	const int32 Want = int32(A.size() + B.size());
	// Grown or shrunk to the puffs alive now (a few at a time, so it never rebuilds every frame).
	const int32 Have = Puffs->GetInstanceCount();
	if (Have < Want)
	{
		TArray<FTransform> More;
		More.Init(FTransform(FQuat::Identity, FVector(0, 0, -1e6f), FVector(0.001f)), Want - Have);
		Puffs->AddInstances(More, false, true);
	}
	else if (Have > Want + 16 || (Want == 0 && Have > 0))
	{
		Puffs->ClearInstances();
		if (Want)
		{
			TArray<FTransform> All;
			All.Init(FTransform(FQuat::Identity, FVector(0, 0, -1e6f), FVector(0.001f)), Want);
			Puffs->AddInstances(All, false, true);
		}
	}
	const int32 N = Puffs->GetInstanceCount();
	if (!N) return;
	TArray<FTransform> Xf;
	Xf.SetNum(N);
	for (int32 I = 0; I < N; ++I)
	{
		if (I >= Want)
		{
			Xf[I] = FTransform(FQuat::Identity, FVector(0, 0, -1e6f), FVector(0.001f));
			if (bFades) Puffs->SetCustomDataValue(I, 0, 0.f, false);
			continue;
		}
		const DeadIronExhaust::Puff& P = I < int32(A.size()) ? A[size_t(I)] : B[size_t(I) - A.size()];
		const float Op = float(P.OpacityNow());
		// The basic sphere is 100 cm across.
		float D = float(P.RadiusNow()) * 200.f;
		if (!bFades) D *= Op;
		Xf[I] = FTransform(FQuat::Identity, DIExhaustDetail::ToCm(P.At), FVector(FMath::Max(D, 0.1f) / 100.f));
		if (bFades)
		{
			Puffs->SetCustomDataValue(I, 0, Op, false);
			Puffs->SetCustomDataValue(I, 1, float(P.Colour.R), false);
			Puffs->SetCustomDataValue(I, 2, float(P.Colour.G), false);
			Puffs->SetCustomDataValue(I, 3, float(P.Colour.B), false);
			Puffs->SetCustomDataValue(I, 4, float(P.Seed), false);
		}
	}
	Puffs->BatchUpdateInstancesTransforms(0, Xf, true, true, true);
}

void UDIExhaustComponent::ShowFog(const FVector& Eye, float Dist)
{
	FogShown = 0;
	if (Fog.Num() < StackFog + SteamFog) return;
	std::vector<DeadIronExhaust::FogBlob> Blobs;
	if (Dist < DIExhaustDetail::FogNear)
	{
		Blobs = Stack->Gather(StackFog);
		const std::vector<DeadIronExhaust::FogBlob> S = Steam->Gather(SteamFog, 0.2);
		Blobs.insert(Blobs.end(), S.begin(), S.end());
	}
	for (int32 I = 0; I < Fog.Num(); ++I)
	{
		USceneComponent* C = Fog[I];
		if (!C) continue;
		if (I >= int32(Blobs.size()) || Blobs[size_t(I)].Extinction < 0.02 || Blobs[size_t(I)].Radius < 0.05)
		{
			if (C->IsVisible()) C->SetVisibility(false);
			continue;
		}
		const DeadIronExhaust::FogBlob& B = Blobs[size_t(I)];
		const float RadiusCm = float(B.Radius) * 100.f;
		C->SetWorldLocationAndRotation(DIExhaustDetail::ToCm(B.At), FQuat::Identity);
		C->SetWorldScale3D(FVector(RadiusCm / FMath::Max(1.f, FogUnitCm)));
		// The engine's fog extinction is per metre; the puffs' share of it is thinner the further they've spread.
		DIExhaustDetail::SetFloat(C, TEXT("RadialFogExtinction"), float(B.Extinction));
		DIExhaustDetail::SetColour(C, TEXT("FogAlbedo"), FLinearColor(float(B.Colour.R), float(B.Colour.G), float(B.Colour.B)));
		C->MarkRenderStateDirty();
		if (!C->IsVisible()) C->SetVisibility(true);
		++FogShown;
	}
}

void UDIExhaustComponent::ShowHaze(UStaticMeshComponent* Pane, UMaterialInstanceDynamic* Mid, const FVector& At, float Strength, float Height, const FVector& Eye)
{
	if (!Pane || !Mid) return;
	if (Strength < 0.02f)
	{
		if (Pane->IsVisible()) Pane->SetVisibility(false);
		return;
	}
	// Stood upright over the source, turned to face the camera (the plane's +Z toward it, its X up).
	FVector Face = Eye - At;
	Face.Z = 0.0;
	if (!Face.Normalize()) Face = FVector::ForwardVector;
	const FRotator Rot = FRotationMatrix::MakeFromZX(Face, FVector::UpVector).Rotator();
	const float Width = Height * 0.8f;
	Pane->SetWorldLocationAndRotation(At + FVector(0, 0, Height * 0.5f + 5.f), Rot);
	Pane->SetWorldScale3D(FVector(Height / 100.f, Width / 100.f, 1.f));
	Mid->SetScalarParameterValue(TEXT("Strength"), Strength);
	if (!Pane->IsVisible()) Pane->SetVisibility(true);
}
