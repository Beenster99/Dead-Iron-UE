#include "Weather/DICloudGuard.h"

#include "DeadIron.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "RHI.h"

namespace
{
// Still compiling or failed to compile, by whichever form this engine has (false when it has neither:
// the domain check still stands).
template <typename T>
bool CompileFailed(T* Mat, UWorld* World)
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

FObjectPropertyBase* MaterialProp(UVolumetricCloudComponent* Cloud)
{
	return CastField<FObjectPropertyBase>(Cloud->GetClass()->FindPropertyByName(FName(TEXT("Material"))));
}

bool IsOurs(const UMaterialInterface* Mat)
{
	const UMaterial* Base = Mat ? Mat->GetMaterial() : nullptr;
	return Base && Base->GetName().Contains(TEXT("M_DICloud"));
}

TSet<TWeakObjectPtr<UVolumetricCloudComponent>> Checked;
} // namespace

UMaterialInterface* DICloudGuard::OurCloud()
{
	static const TCHAR* Path = TEXT("/Game/Weather/M_DICloud");
	if (!FPackageName::DoesPackageExist(Path)) return nullptr;
	return LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Weather/M_DICloud.M_DICloud"));
}

FString DICloudGuard::WhyNot(UMaterialInterface* MatIf, UWorld* World)
{
	if (!MatIf) return TEXT("none");
	UMaterial* Mat = MatIf->GetMaterial();
	if (!Mat) return TEXT("no base material");
	if (Mat->MaterialDomain != MD_Volume) return FString::Printf(TEXT("domain %d, not Volume"), (int32)Mat->MaterialDomain.GetValue());
	// Without "Used with Volumetric Cloud" the cook has none of the cloud's shaders for it: the cloud
	// shadow pass falls back to the default surface material and asserts (torque-shed-ue round 142).
	if (!Mat->GetUsageByFlag(MATUSAGE_VolumetricCloud)) return TEXT("not marked Used with Volumetric Cloud");
	if (CompileFailed(Mat, World)) return TEXT("not compiled (no shaders, or an error)");
	return FString();
}

bool DICloudGuard::Check(UWorld* World)
{
	if (!World) return false;
	bool bOurs = false;
	const bool bEngine = FParse::Param(FCommandLine::Get(), TEXT("DIEngineCloud"));
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		UVolumetricCloudComponent* Cloud = It->FindComponentByClass<UVolumetricCloudComponent>();
		if (!Cloud) continue;
		FObjectPropertyBase* Prop = MaterialProp(Cloud);
		UMaterialInterface* Mat = Prop ? Cast<UMaterialInterface>(Prop->GetObjectPropertyValue_InContainer(Cloud)) : nullptr;
		if (Checked.Contains(Cloud))
		{
			bOurs |= IsOurs(Mat) && Cloud->IsVisible();
			continue;
		}
		Checked.Add(Cloud);
		// Ours, if it's built and will do.
		if (!bEngine && Prop && !IsOurs(Mat))
		{
			UMaterialInterface* Own = OurCloud();
			const FString OwnWhy = WhyNot(Own, World);
			if (OwnWhy.IsEmpty())
			{
				Prop->SetObjectPropertyValue_InContainer(Cloud, Own);
				Cloud->MarkRenderStateDirty();
				Mat = Own;
				UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] clouds: M_DICloud on %s"), *GetNameSafe(*It));
			}
			else
			{
				UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] clouds: M_DICloud won't do (%s): the level's cloud stays"), *OwnWhy);
			}
		}
		const FString Why = bEngine && IsOurs(Mat) ? FString(TEXT("-DIEngineCloud")) : WhyNot(Mat, World);
		if (Why.IsEmpty())
		{
			bOurs |= IsOurs(Mat);
			continue;
		}
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] clouds: %s won't do (%s): the engine's own cloud instead"), *GetNameSafe(Mat), *Why);
		UMaterialInterface* EngineMat = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"));
		const FString EngineWhy = WhyNot(EngineMat, World);
		if (Prop && EngineWhy.IsEmpty())
		{
			Prop->SetObjectPropertyValue_InContainer(Cloud, EngineMat);
			Cloud->MarkRenderStateDirty();
		}
		else
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] clouds: the engine's cloud won't do either (%s): no clouds drawn"), *EngineWhy);
			Cloud->SetHiddenInGame(true);
			Cloud->SetVisibility(false);
		}
	}
	return bOurs;
}

void UDICloudGuard::OnWorldComponentsUpdated(UWorld& World)
{
	Super::OnWorldComponentsUpdated(World);
	DICloudGuard::Check(&World);
}

void UDICloudGuard::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	DICloudGuard::Check(&World);
}

bool UDICloudGuard::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}
