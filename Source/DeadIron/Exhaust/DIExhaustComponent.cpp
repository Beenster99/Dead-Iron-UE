#include "Exhaust/DIExhaustComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/PackageName.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Misc/Paths.h"
#include "RHI.h"
#include "Sim/Exhaust/Plume.h"
#include "UObject/UnrealType.h"

namespace DIExhaustDetail
{
// Level of detail by the camera's distance (cm): every puff inside Near, a quarter by Far, none past
// Gone; the fog volumes only inside FogNear (where the engine's volumetric fog has the detail for them).
constexpr float Near = 4000.f, Far = 15000.f, Gone = 30000.f, FogNear = 6000.f;
// A puff's sprite is this many times its radius across (its soft edge fades well inside it).
constexpr float SpriteSpan = 3.2f;

// Still compiling or failed to compile, by whichever form this engine has (false when it has neither).
template <typename T>
bool ExhaustCompileFailed(T* Mat, UWorld* World)
{
	if constexpr (requires(T* X, EShaderPlatform P) { X->IsCompilingOrHadCompileError(P); })
	{
		return Mat->IsCompilingOrHadCompileError(GShaderPlatformForFeatureLevel[World->GetFeatureLevel()]);
	}
	else if constexpr (requires(T* X, ERHIFeatureLevel::Type F) { X->IsCompilingOrHadCompileError(F); })
	{
		return Mat->IsCompilingOrHadCompileError(World->GetFeatureLevel());
	}
	else
	{
		return false;
	}
}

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
		if (IsValid(Fx)) Fx->DestroyComponent();
		if (IsValid(HazeStack)) HazeStack->DestroyComponent();
		if (IsValid(HazeRadiator)) HazeRadiator->DestroyComponent();
	}
	Fog.Reset();
	HazeMids.Reset();
	Puffs = nullptr;
	Fx = nullptr;
	HazeStack = nullptr;
	HazeRadiator = nullptr;
	Super::OnUnregister();
}

void UDIExhaustComponent::MakeParts()
{
	AActor* Holder = GetOwner();
	if (!Holder) return;
	// The puffs, the wisps and the haze: the Niagara GPU system, riding on her (its emitters simulate in
	// the world; its fixed bounds go with her).
	if (UNiagaraSystem* Ns = FxSystem())
	{
		Fx = NewObject<UNiagaraComponent>(Holder, TEXT("ExhaustFx"));
		Fx->SetAsset(Ns);
		Fx->SetAutoActivate(true);
		Fx->SetCastShadow(false);
		Fx->SetupAttachment(Holder->GetRootComponent());
		Fx->SetUsingAbsoluteRotation(true);
		Fx->SetUsingAbsoluteScale(true);
		Fx->RegisterComponent();
		Fx->SetRelativeLocation(FVector::ZeroVector);
		Fx->SetVariableInt(TEXT("User.PuffCount"), 0);
		Fx->SetVariableInt(TEXT("User.HazeCount"), 0);
		Fx->SetVariableFloat(TEXT("User.WispRate"), 0.f);
		Fx->Activate(true);
		bFades = true;
	}
	// Without it, the puffs: one instanced mesh for both plumes.
	if (!Fx)
	{
		Puffs = NewObject<UInstancedStaticMeshComponent>(Holder, TEXT("ExhaustPuffs"));
		Puffs->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Puffs->SetGenerateOverlapEvents(false);
		Puffs->CastShadow = false;
		Puffs->bCastDynamicShadow = false;
		Puffs->SetCanEverAffectNavigation(false);
		// (It rides on its holder, at the holder's origin; the puffs themselves are set in world space. Left at
		// the world's origin, with spare puffs parked 10 km down, it stretched the truck's bounds by kilometres:
		// the vehicle shots, the work light's and the washer's checks all took her box from them, 0.11.0.)
		Puffs->SetupAttachment(Holder->GetRootComponent());
		Puffs->SetUsingAbsoluteRotation(true);
		Puffs->SetUsingAbsoluteScale(true);
		Puffs->NumCustomDataFloats = 5; // opacity, red, green, blue, seed
		// Soft sprites (a flat square turned to the camera every frame), never balls.
		Puffs->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
		SmokeProblem = MaterialProblem(SmokeMaterial(), GetWorld());
		if (SmokeProblem.IsEmpty())
		{
			Puffs->SetMaterial(0, SmokeMaterial());
			bFades = true;
		}
		else
		{
			// No checker-board squares: without its material the smoke is only its fog volumes.
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] exhaust: M_DIExhaustSmoke is %s: the puffs are hidden, the smoke is fog volumes only"), *SmokeProblem);
			Puffs->SetVisibility(false);
		}
		Puffs->RegisterComponent();
		Puffs->SetRelativeLocation(FVector::ZeroVector);
		Puffs->SetWorldRotation(FQuat::Identity);
	}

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
				Fx ? TEXT("drawn by the Niagara GPU system NS_DIExhaust") : bFades ? TEXT("are instanced sprites wearing M_DIExhaustSmoke (no NS_DIExhaust: run Tools/ue_build_exhaust.py)") : TEXT("hidden (M_DIExhaustSmoke missing or broken: run Tools/ue_build_exhaust.py)"));
		}
	}
	else
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] exhaust: no Local Fog Volume component in this engine: the smoke has no volumetric body"));
	}

	// Heat haze without the system: a pane over her stack and one over her radiator.
	if (Fx) return;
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

UNiagaraSystem* UDIExhaustComponent::FxSystem()
{
	if (!FPackageName::DoesPackageExist(TEXT("/Game/Exhaust/NS_DIExhaust"))) return nullptr;
	return LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Exhaust/NS_DIExhaust.NS_DIExhaust"), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

UMaterialInterface* UDIExhaustComponent::SmokeMaterial()
{
	if (!FPackageName::DoesPackageExist(TEXT("/Game/Exhaust/M_DIExhaustSmoke"))) return nullptr;
	return LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Exhaust/M_DIExhaustSmoke.M_DIExhaustSmoke"), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

FString UDIExhaustComponent::MaterialProblem(UMaterialInterface* MatIf, UWorld* World)
{
	if (!MatIf) return TEXT("missing (not built, or not cooked)");
	UMaterial* Mat = MatIf->GetMaterial();
	if (!Mat || !Mat->GetName().Contains(TEXT("M_DIExhaustSmoke"))) return TEXT("not ours");
	if (Mat->GetBlendMode() != BLEND_Translucent) return TEXT("not translucent");
	if (!Mat->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes)) return TEXT("not marked Used with Instanced Static Meshes");
	if (World && DIExhaustDetail::ExhaustCompileFailed(Mat, World)) return TEXT("not compiled (no shaders, or an error)");
	return FString();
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
	// (The person, build 26: smoke was blown sideways on a still, sunny day. A calm day is calm: the wind's
	// own strength, from nothing, and under a roof next to none.)
	const float Speed = 7.f * FMath::Clamp(Strength, 0.f, 1.f) * (RoofZ > -1e8 ? 0.04f : 1.f);
	return FVector(D.X * Speed, D.Y * Speed, 0.f);
}

void UDIExhaustComponent::LookForRoof(const FVector& At, float Dt)
{
	if ((RoofIn -= Dt) > 0.f) return;
	RoofIn = 0.5f;
	UWorld* W = GetWorld();
	if (!W) return;
	// Straight up from the mouth, past her own model: anything over it within 15 m is a roof.
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIExhaustRoof), false, GetOwner());
	FHitResult Hit;
	RoofZ = W->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 20), At + FVector(0, 0, 1500), ECC_Visibility, Q) ? Hit.ImpactPoint.Z : -1e9;
}

void UDIExhaustComponent::Feed(const FDIExhaustFeed& F, float Dt)
{
	MouthAt = F.Stack;
	using namespace DIExhaustDetail;
	if (!Stack || !Steam || Dt <= 0.f) return;
	// (In the editor its shaders may still be compiling when she arrives: look again now and then.)
	if (!bFades && Puffs && (RecheckIn -= Dt) <= 0.f)
	{
		RecheckIn = 2.f;
		SmokeProblem = MaterialProblem(SmokeMaterial(), GetWorld());
		if (SmokeProblem.IsEmpty())
		{
			Puffs->SetMaterial(0, SmokeMaterial());
			Puffs->SetVisibility(true);
			bFades = true;
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] exhaust: M_DIExhaustSmoke ready, the puffs are drawn"));
		}
	}
	const DeadIronExhaust::LookSpec& L = Spec();
	float Rain = 0.f;
	LookForRoof(F.Stack, Dt);
	FVector Wind = WindNow(Rain);
	if (bPreview && bPreviewWind) Wind = PreviewWind;
	DeadIronExhaust::ExhaustIn In = bPreview ? PreviewIn : F.In;
	In.Rain = FMath::Max<double>(In.Rain, Rain);
	Look = DeadIronExhaust::Look(L, In);

	FVector Eye = F.Stack;
	const bool bEye = EyeAt(Eye);
	const float Dist = bEye ? float(FVector::Dist(Eye, F.Stack)) : 0.f;
	const float Scale = Dist < Near ? 1.f : (Dist < Far ? FMath::Lerp(1.f, 0.25f, (Dist - Near) / (Far - Near)) : (Dist < Gone ? 0.25f : 0.f));

	const DeadIronExhaust::P3 V = ToM(F.Velocity), Wm(Wind.X, Wind.Y, 0);
	const double Ceil = RoofZ > -1e8 ? RoofZ / 100.0 : DeadIronExhaust::Plume::NoCeiling;
	Stack->SetCeiling(Ceil);
	Steam->SetCeiling(Ceil);
	// A misfire coughs: a gap in her smoke, then a thicker, paler puff (Sim/Exhaust Plume::Cough).
	if (In.Missed && In.Running && !In.Cranking) Stack->Cough(L);
	Stack->Step(Dt, ToM(F.Stack), V, DeadIronExhaust::P3(F.Out.X, F.Out.Y, F.Out.Z), Look, Wm, Scale);
	const DeadIronExhaust::ExhaustLook SteamL = SteamLook(L, F.bRadiator ? Look.Steam : 0.0);
	Steam->Step(Dt, ToM(F.Radiator), V, DeadIronExhaust::P3(0, 0, 1), SteamL, Wm, Scale);
	ShowPuffs(Eye);
	ShowFog(Eye, Dist);
	const float Fade = Dist < 3000.f ? 1.f : FMath::Clamp(1.f - (Dist - 3000.f) / 3000.f, 0.f, 1.f);
	if (Fx) ShowNiagara(F, Wind, Scale, Fade);

	// Heat haze: none far off, where it wouldn't be seen.
	const float Size = float(In.Size);
	HazeNow = float(FMath::Max(Look.HazeStack, Look.HazeRadiator)) * Fade;
	if (HazeMids.Num() == 2)
	{
		// (Build 26: the haze was a wide, strong warp over the bonnet. Smaller and fainter now, as a real one is.)
		ShowHaze(HazeStack, HazeMids[0], F.Stack, float(Look.HazeStack) * Fade * 0.7f, 55.f * Size, Eye);
		ShowHaze(HazeRadiator, HazeMids[1], F.Radiator, F.bRadiator ? float(Look.HazeRadiator) * Fade * 0.5f : 0.f, 40.f * FMath::Max(1.f, Size), Eye);
	}
}

void UDIExhaustComponent::ShowPuffs(const FVector& Eye)
{
	if (!Puffs || !bFades) return;
	const std::vector<DeadIronExhaust::Puff>& A = Stack->All();
	const std::vector<DeadIronExhaust::Puff>& B = Steam->All();
	const int32 Want = int32(A.size() + B.size());
	// Grown or shrunk to the puffs alive now (a few at a time, so it never rebuilds every frame).
	// (Spare puffs wait unseen at the holder, not far off: they count in its bounds.)
	const FTransform Parked(FQuat::Identity, Puffs->GetComponentLocation(), FVector(0.001f));
	const int32 Have = Puffs->GetInstanceCount();
	if (Have < Want)
	{
		TArray<FTransform> More;
		More.Init(Parked, Want - Have);
		Puffs->AddInstances(More, false, true);
	}
	else if (Have > Want + 16 || (Want == 0 && Have > 0))
	{
		Puffs->ClearInstances();
		if (Want)
		{
			TArray<FTransform> All;
			All.Init(Parked, Want);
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
			Xf[I] = Parked;
			if (bFades) Puffs->SetCustomDataValue(I, 0, 0.f, false);
			continue;
		}
		const DeadIronExhaust::Puff& P = I < int32(A.size()) ? A[size_t(I)] : B[size_t(I) - A.size()];
		const float Op = float(P.OpacityNow());
		// The basic plane is 100 cm square, facing its +Z: turned to the camera.
		const FVector At = DIExhaustDetail::ToCm(P.At);
		FVector Face = Eye - At;
		if (!Face.Normalize()) Face = FVector::UpVector;
		const float D = float(P.RadiusNow()) * 100.f * DIExhaustDetail::SpriteSpan;
		Xf[I] = FTransform(FRotationMatrix::MakeFromZ(Face).ToQuat(), At, FVector(FMath::Max(D, 0.1f) / 100.f, FMath::Max(D, 0.1f) / 100.f, 1.f));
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

void UDIExhaustComponent::ShowNiagara(const FDIExhaustFeed& F, const FVector& Wind, float Scale, float HazeFade)
{
	using namespace DIExhaustDetail;
	// The plumes' puffs as they are this frame, measured from the component (small floats on the GPU).
	const FVector Origin = Fx->GetComponentLocation();
	FxPuffs.Reset();
	FxLook.Reset();
	FxMore.Reset();
	FxVel.Reset();
	for (const DeadIronExhaust::Plume* Pl : {Stack.Get(), Steam.Get()})
		for (const DeadIronExhaust::Puff& P : Pl->All())
		{
			const FVector At = ToCm(P.At) - Origin;
			FxPuffs.Add(FVector4f(float(At.X), float(At.Y), float(At.Z), FMath::Max(0.1f, float(P.RadiusNow()) * 100.f * SpriteSpan)));
			FxLook.Add(FVector4f(float(P.Colour.R), float(P.Colour.G), float(P.Colour.B), float(P.OpacityNow())));
			FxMore.Add(FVector4f(float(P.Seed), float(P.Life > 0 ? P.Age / P.Life : 1.0), float(P.Heat), float(P.Thick)));
			const FVector V = ToCm(P.Vel);
			FxVel.Add(FVector4f(float(V.X), float(V.Y), float(V.Z), 0.f));
		}
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector4(Fx, TEXT("User.Puffs"), TConstArrayView<FVector4f>(FxPuffs));
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector4(Fx, TEXT("User.PuffLook"), TConstArrayView<FVector4f>(FxLook));
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector4(Fx, TEXT("User.PuffMore"), TConstArrayView<FVector4f>(FxMore));
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector4(Fx, TEXT("User.PuffVel"), TConstArrayView<FVector4f>(FxVel));
	Fx->SetVariableInt(TEXT("User.PuffCount"), FxPuffs.Num() * CurlsAPuff);
	Fx->SetVariablePosition(TEXT("User.Origin"), Origin);

	// The wisps: fine curls of the same smoke off the stack's mouth, more of them the more it smokes.
	const double Ceil = RoofZ > -1e8 ? RoofZ - F.Stack.Z : 1e6;
	Fx->SetVariablePosition(TEXT("User.Stack"), F.Stack);
	Fx->SetVariableVec3(TEXT("User.StackOut"), F.Out * Look.Push * 100.0);
	Fx->SetVariableVec3(TEXT("User.Carry"), F.Velocity);
	Fx->SetVariableVec4(TEXT("User.Wind"), FVector4(Wind.X * 100.0, Wind.Y * 100.0, 0.0, Ceil));
	Fx->SetVariableFloat(TEXT("User.WispRate"), Look.Opacity > 0.02 ? float(Look.Rate * 4.0 * Scale) : 0.f);
	Fx->SetVariableVec4(TEXT("User.WispLook"), FVector4(Look.Colour.R, Look.Colour.G, Look.Colour.B, Look.Opacity * 0.45));
	Fx->SetVariableVec4(TEXT("User.WispShape"), FVector4(Look.Radius * 100.0 * 0.8, Look.Grow * 100.0 * 0.7, Look.Life, Look.Heat));

	// The haze: four rising blobs over each source hot enough to shimmer.
	FxHaze.Reset();
	const float Size = float(F.In.Size);
	auto Source = [&](const FVector& At, float Strength, float Height) {
		if (Strength < 0.02f) return;
		const FVector O = At - Origin;
		FxHaze.Add(FVector4f(float(O.X), float(O.Y), float(O.Z), Strength));
		FxHaze.Add(FVector4f(Height, 0.f, 0.f, 0.f));
	};
	// (Build 26: the haze was a wide, strong warp over the bonnet. Smaller and fainter, as a real one is.)
	Source(F.Stack, float(Look.HazeStack) * HazeFade * 0.7f, 55.f * Size);
	if (F.bRadiator) Source(F.Radiator, float(Look.HazeRadiator) * HazeFade * 0.5f, 40.f * FMath::Max(1.f, Size));
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector4(Fx, TEXT("User.Haze"), TConstArrayView<FVector4f>(FxHaze));
	Fx->SetVariableInt(TEXT("User.HazeCount"), 2 * FxHaze.Num());
}

// The plume's body as fog volumes as well as NS_DIExhaust's puffs. Off: the volumetric fog is worked out in cells
// 16 to 32 pixels across at 4K, too coarse for a cloud a few steps off, and it takes on any squares in the fog's
// lighting (r.MegaLights.Volume.DownsampleMode, DefaultEngine.ini). Without the Niagara system the fog volumes are still drawn.
static TAutoConsoleVariable<int32> CVarExhaustFog(TEXT("di.ExhaustFog"), 0, TEXT("1: the exhaust's plume as fog volumes too, over its Niagara puffs"));

void UDIExhaustComponent::ShowFog(const FVector& Eye, float Dist)
{
	FogShown = 0;
	if (Fog.Num() < StackFog + SteamFog) return;
	std::vector<DeadIronExhaust::FogBlob> Blobs;
	if (Dist < DIExhaustDetail::FogNear && (!Fx || CVarExhaustFog.GetValueOnGameThread() != 0))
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
	const float Width = Height * 0.55f;   // (a narrow column over the outlet, not a wide sheet)
	Pane->SetWorldLocationAndRotation(At + FVector(0, 0, Height * 0.5f + 5.f), Rot);
	Pane->SetWorldScale3D(FVector(Height / 100.f, Width / 100.f, 1.f));
	Mid->SetScalarParameterValue(TEXT("Strength"), Strength);
	if (!Pane->IsVisible()) Pane->SetVisibility(true);
}
