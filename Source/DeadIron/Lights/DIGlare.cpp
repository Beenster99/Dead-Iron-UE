#include "Lights/DIGlare.h"
#include "DeadIron.h"
#include "Dom/JsonObject.h"
#include "Engine/Scene.h"
#include "Engine/Texture2D.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
struct FGlareLook
{
	FString Kernel = TEXT("/Game/Lights/Glare/T_DIGlareKernel.T_DIGlareKernel");
	float Size = 1.f, Scatter = 1.f, Intensity = 1.f, BufferScale = 0.5f;
	float BoostFrom = 7.f, BoostTo = 15000.f, BoostTimes = 4.f;
	FString Ghost = TEXT("/Game/Lights/Glare/T_DIFlareGhost.T_DIFlareGhost");
	float FlareIntensity = 0.35f, FlareThreshold = 6.f, BokehSize = 2.2f;
	FLinearColor FlareTint = FLinearColor(1.f, 0.98f, 0.94f);
	TArray<FLinearColor> Tints;
};

FLinearColor ColourOf(const TArray<TSharedPtr<FJsonValue>>& A, const FLinearColor& Or)
{
	if (A.Num() < 3) return Or;
	return FLinearColor(float(A[0]->AsNumber()), float(A[1]->AsNumber()), float(A[2]->AsNumber()));
}

FGlareLook Load()
{
	FGlareLook L;
	FString Text;
	const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Data/Lights/glare.json"));
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
	{
		static bool bSaid = false;
		if (!bSaid) { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] glare: %s isn't readable; the default glare"), *Path); }
		bSaid = true;
		return L;
	}
	const TSharedPtr<FJsonObject>* Ue = nullptr;
	if (Root->TryGetObjectField(TEXT("ue"), Ue))
	{
		const FJsonObject& U = **Ue;
		U.TryGetStringField(TEXT("kernel"), L.Kernel);
		double V;
		if (U.TryGetNumberField(TEXT("size"), V)) L.Size = float(V);
		if (U.TryGetNumberField(TEXT("scatter"), V)) L.Scatter = float(V);
		if (U.TryGetNumberField(TEXT("intensity"), V)) L.Intensity = float(V);
		if (U.TryGetNumberField(TEXT("buffer_scale"), V)) L.BufferScale = float(V);
		if (U.TryGetNumberField(TEXT("boost_from"), V)) L.BoostFrom = float(V);
		if (U.TryGetNumberField(TEXT("boost_to"), V)) L.BoostTo = float(V);
		if (U.TryGetNumberField(TEXT("boost_times"), V)) L.BoostTimes = float(V);
	}
	const TSharedPtr<FJsonObject>* Fl = nullptr;
	if (Root->TryGetObjectField(TEXT("flare"), Fl))
	{
		const FJsonObject& F = **Fl;
		F.TryGetStringField(TEXT("ghost"), L.Ghost);
		double V;
		if (F.TryGetNumberField(TEXT("intensity"), V)) L.FlareIntensity = float(V);
		if (F.TryGetNumberField(TEXT("threshold"), V)) L.FlareThreshold = float(V);
		if (F.TryGetNumberField(TEXT("bokeh_size"), V)) L.BokehSize = float(V);
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (F.TryGetArrayField(TEXT("tint"), A)) L.FlareTint = ColourOf(*A, L.FlareTint);
		if (F.TryGetArrayField(TEXT("tints"), A))
			for (const TSharedPtr<FJsonValue>& T : *A)
			{
				const TArray<TSharedPtr<FJsonValue>>* C = nullptr;
				if (T->TryGetArray(C)) L.Tints.Add(ColourOf(*C, FLinearColor::White));
			}
	}
	return L;
}

UTexture2D* KernelOf(const FString& Path)
{
	static TWeakObjectPtr<UTexture2D> Loaded;
	static bool bTried = false;
	if (!Loaded.IsValid() && !bTried)
	{
		bTried = true;
		Loaded = LoadObject<UTexture2D>(nullptr, *Path);
		if (Loaded.IsValid())
			{ UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] glare: kernel %s, %d x %d"), *Path, Loaded->GetSizeX(), Loaded->GetSizeY()); }
		else
			{ UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] glare: no kernel at %s (builder 'glare', Tools/lights/ue_import_glare.py); Unreal's plain bloom"), *Path); }
	}
	return Loaded.Get();
}

UTexture* GhostOf(const FString& Path)
{
	static TWeakObjectPtr<UTexture> Loaded;
	static bool bTried = false;
	if (!Loaded.IsValid() && !bTried)
	{
		bTried = true;
		Loaded = LoadObject<UTexture>(nullptr, *Path);
		if (!Loaded.IsValid())
			{ UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] glare: no lens flare ghost at %s; Unreal's own ghost shape"), *Path); }
	}
	return Loaded.Get();
}
}

bool DIGlare::KernelReady()
{
	return KernelOf(Load().Kernel) != nullptr;
}

float DIGlare::Apply(FPostProcessSettings& S, bool bStar, bool bFlare)
{
	const FGlareLook L = Load();
	UTexture2D* Kernel = bStar ? KernelOf(L.Kernel) : nullptr;
	S.bOverride_BloomMethod = true;
	S.BloomMethod = Kernel ? EBloomMethod::BM_FFT : EBloomMethod::BM_SOG;
	if (Kernel)
	{
		S.bOverride_BloomConvolutionTexture = true;
		S.BloomConvolutionTexture = Kernel;
		S.bOverride_BloomConvolutionSize = true;
		S.BloomConvolutionSize = FMath::Clamp(L.Size, 0.f, 1.f);
		S.bOverride_BloomConvolutionCenterUV = true;
		S.BloomConvolutionCenterUV = FVector2D(0.5, 0.5);
		S.bOverride_BloomConvolutionScatterDispersion = true;
		S.BloomConvolutionScatterDispersion = FMath::Max(L.Scatter, 0.f);
		S.bOverride_BloomConvolutionBufferScale = true;
		S.BloomConvolutionBufferScale = FMath::Clamp(L.BufferScale, 0.f, 1.f);
		// The brightest pixels (lamp lenses, bulbs, the sun) spread more than a lit wall: a lamp's glare shows
		// without the whole scene going soft.
		S.bOverride_BloomConvolutionPreFilterMin = true;
		S.bOverride_BloomConvolutionPreFilterMax = true;
		S.bOverride_BloomConvolutionPreFilterMult = true;
		S.BloomConvolutionPreFilterMin = L.BoostFrom;
		S.BloomConvolutionPreFilterMax = L.BoostTo;
		S.BloomConvolutionPreFilterMult = L.BoostTimes;
	}
	S.bOverride_LensFlareIntensity = true;
	S.LensFlareIntensity = bFlare ? L.FlareIntensity : 0.f;
	if (bFlare)
	{
		S.bOverride_LensFlareTint = true;
		S.LensFlareTint = L.FlareTint;
		S.bOverride_LensFlareThreshold = true;
		S.LensFlareThreshold = L.FlareThreshold;
		S.bOverride_LensFlareBokehSize = true;
		S.LensFlareBokehSize = L.BokehSize;
		if (UTexture* Ghost = GhostOf(L.Ghost))
		{
			S.bOverride_LensFlareBokehShape = true;
			S.LensFlareBokehShape = Ghost;
		}
		if (L.Tints.Num() > 0)
		{
			S.bOverride_LensFlareTints = true;
			for (int32 i = 0; i < 8; i++) S.LensFlareTints[i] = L.Tints[i % L.Tints.Num()];
		}
	}
	return Kernel ? L.Intensity : -1.f;
}
