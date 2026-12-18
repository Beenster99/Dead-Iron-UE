// Lumen quality by tier (lighting plan L2). See DILumenQuality.h.
#include "Lights/DILumenQuality.h"

#include "DeadIron.h"
#include "Dom/JsonObject.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Scalability.h"
#include "Engine/Scene.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
struct FTier
{
	TMap<FString, double> Ppv;
	TMap<FString, double> CVars;
};

TMap<int32, FTier>& Tiers()
{
	static TMap<int32, FTier> T;
	return T;
}

bool& Loaded()
{
	static bool bLoaded = false;
	return bLoaded;
}

void Load()
{
	Loaded() = true;
	Tiers().Reset();
	const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Data/Lights/quality.json"));
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] lumen quality: no %s, Unreal's own scalability only"), *Path);
		return;
	}
	const TSharedPtr<FJsonObject>* ByLevel = nullptr;
	if (!Root->TryGetObjectField(TEXT("tiers"), ByLevel)) return;
	for (const auto& Level : (*ByLevel)->Values)
	{
		const TSharedPtr<FJsonObject>* Obj = nullptr;
		if (!Level.Value.IsValid() || !Level.Value->TryGetObject(Obj)) continue;
		FTier& T = Tiers().Add(FCString::Atoi(*Level.Key));
		const auto Read = [&](const TCHAR* Field, TMap<FString, double>& Out)
		{
			const TSharedPtr<FJsonObject>* Set = nullptr;
			if (!(*Obj)->TryGetObjectField(Field, Set)) return;
			for (const auto& Pair : (*Set)->Values)
			{
				double V = 0.0;
				if (Pair.Value.IsValid() && Pair.Value->TryGetNumber(V)) Out.Add(FString(*Pair.Key), V);
			}
		};
		Read(TEXT("ppv"), T.Ppv);
		Read(TEXT("cvars"), T.CVars);
	}
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] lumen quality: %d tier(s) from quality.json"), Tiers().Num());
}

const FTier* TierFor(int32 GiQuality)
{
	if (!Loaded()) Load();
	return Tiers().Find(FMath::Clamp(GiQuality, 0, 4));
}
}

namespace DILumenQuality
{
void Reload()
{
	Load();
}

int32 GiQualityNow()
{
	return Scalability::GetQualityLevels().GlobalIlluminationQuality;
}

void ApplyCVars(int32 GiQuality)
{
	const FTier* T = TierFor(GiQuality);
	if (!T) return;
	static TSet<FString> Missing;
	for (const auto& Pair : T->CVars)
	{
		IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(*Pair.Key);
		if (!V)
		{
			if (!Missing.Contains(Pair.Key))
			{
				Missing.Add(Pair.Key);
				UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] lumen quality: no console variable %s in this engine, skipped"), *Pair.Key);
			}
			continue;
		}
		// (scalability's own priority: Unreal's level files don't then put theirs back over it)
		V->Set(*FString::SanitizeFloat(Pair.Value), ECVF_SetByScalability);
	}
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] lumen quality: tier %d, %d console variable(s)"), GiQuality, T->CVars.Num());
}

bool ApplyPpv(FPostProcessSettings& S, int32 GiQuality)
{
	// (a level with no tier, or a key a tier leaves out, goes back to Unreal's own figure)
	const FTier* T = TierFor(GiQuality);
	const auto Get = [&](const TCHAR* Key, float& Out, bool& bOverride)
	{
		const double* V = T ? T->Ppv.Find(Key) : nullptr;
		bOverride = V != nullptr;
		if (V) Out = float(*V);
	};
	// (the bOverride_ flags are bitfields: through a bool and back)
	bool B = false;
#define DI_LUMEN_PPV(Key, Field) \
	B = S.bOverride_##Field; \
	Get(TEXT(Key), S.Field, B); \
	S.bOverride_##Field = B;
	DI_LUMEN_PPV("lumen_scene_lighting_quality", LumenSceneLightingQuality)
	DI_LUMEN_PPV("lumen_scene_detail", LumenSceneDetail)
	DI_LUMEN_PPV("lumen_scene_view_distance", LumenSceneViewDistance)
	DI_LUMEN_PPV("lumen_scene_lighting_update_speed", LumenSceneLightingUpdateSpeed)
	DI_LUMEN_PPV("lumen_final_gather_quality", LumenFinalGatherQuality)
	DI_LUMEN_PPV("lumen_final_gather_lighting_update_speed", LumenFinalGatherLightingUpdateSpeed)
	DI_LUMEN_PPV("lumen_max_trace_distance", LumenMaxTraceDistance)
	DI_LUMEN_PPV("lumen_reflection_quality", LumenReflectionQuality)
	DI_LUMEN_PPV("lumen_max_roughness_to_trace_reflections", LumenMaxRoughnessToTraceReflections)
#undef DI_LUMEN_PPV
	return T != nullptr;
}
}
