// torque-shed-ue's ATorqueSky (Source/TorqueShedProto/Weather/TorqueSky.cpp at 456b80e), moved to Dead Iron
// UE: see DISky.h for what changed.
#include "Weather/DISky.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Game/DISettings.h"
#include "Lights/DIGlare.h"
#include "Lights/DILumenQuality.h"

#include "Ambience/DIAmbience.h"

#include "DeadIron.h"
#include "Weather/DICloudGuard.h"
#include "Weather/DIWeather.h"
#include "Weather/WeatherMapFast.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/TextureLightProfile.h"
#include "UObject/UObjectIterator.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Curves/CurveFloat.h"
#include "Dom/JsonObject.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "RHI.h"
#include "Sound/SoundWaveProcedural.h"
#include "Sound/SoundClass.h"
#include "Game/DISettings.h"
#include "TextureResource.h"
#include "UObject/EnumProperty.h"
#include "UObject/UnrealType.h"
#include <algorithm>

using namespace DeadIronSim;

namespace
{
// (Q2) The sky light at night, times sky_looks.json physical night_sky_light (-1: that), for tuning on screen.
TAutoConsoleVariable<float> CVarSkyNight(TEXT("di.SkyNight"), -1.0f,
	TEXT("The sky light's share at night (0..1); -1 uses Data/Sky/sky_looks.json physical.night_sky_light."));
TAutoConsoleVariable<float> CVarNightWhite(TEXT("di.NightWhite"), -1.0f,
	TEXT("The white balance (K) at night; -1 uses Data/Sky/sky_looks.json physical.night_white_k."));
static TAutoConsoleVariable<float> CVarNightFloor(TEXT("di.NightFloor"), -1.f,
	TEXT("The least light on the ground at night (lux), any moon; -1 uses Data/Sky/sky_looks.json physical.night_floor_lux."));
// [21 Dec, round 19] Measurement trims for the haze under a closing deck (L4+ one picture), live on screen:
// the far ground's aerial perspective (lit by the deck-cut beam, the dark horizon strip) and the fog's glow.
static TAutoConsoleVariable<float> CVarAerialDeck(TEXT("di.AerialDeck"), -1.f,
	TEXT("The sky atmosphere's aerial perspective distance scale under a closed deck; -1 uses Data/Sky/sky_looks.json cloud.aerial_under_deck."));
static TAutoConsoleVariable<int32> CVarHazeDeckBack(TEXT("di.HazeDeckBack"), 1,
	TEXT("1: the fog's glow gets the deck's beam cut back (1/DeckCut); 0: as before 21 Dec, for A/B."));
static TAutoConsoleVariable<float> CVarFogEmissive(TEXT("di.FogEmissive"), -1.f,
	TEXT("The fog's own glow under a closing deck, times the budget's haze; -1 uses Data/Sky/sky_looks.json cloud.fog_emissive_share."));
static TAutoConsoleVariable<float> CVarFogSunThrough(TEXT("di.FogSunThrough"), -1.f,
	TEXT("How much of the cloud on the sun's ray shades the fog's sunlit glow (0 = none, 1 = all); -1 uses cloud.fog_sun_through."));
static TAutoConsoleVariable<float> CVarSkyLightTrim(TEXT("di.SkyLightTrim"), 1.f,
	TEXT("Times the sky light's intensity, for measuring on screen; 1 = as it is."));
static TAutoConsoleVariable<float> CVarHazeTrim(TEXT("di.HazeTrim"), 1.f,
	TEXT("Times the height fog's glow (the light budget's ambient); 1 = as it is."));
TAutoConsoleVariable<float> CVarMeterHigh(TEXT("di.MeterHigh"), -1.0f,
	TEXT("Auto exposure's histogram high percent; -1 uses Data/Sky/sky_looks.json physical.meter_high_percent."));
// (lighting plan L1) Live trims for tuning the moments on screen (L7), without a rebuild.
TAutoConsoleVariable<float> CVarExposureTrim(TEXT("di.ExposureTrim"), 0.0f,
	TEXT("Stops added to the one exposure model (+ brighter); 0 = Data/Sky/sky_looks.json physical as it is."));
TAutoConsoleVariable<float> CVarLocalHighlight(TEXT("di.LocalHighlight"), -1.0f,
	TEXT("Local exposure's highlight contrast (0..1, lower holds a bright doorway or a lamp-lit foreground); -1 uses sky_looks.json physical.local_highlight_contrast."));
TAutoConsoleVariable<float> CVarLocalShadow(TEXT("di.LocalShadow"), -1.0f,
	TEXT("Local exposure's shadow contrast (0..1, lower lifts dark corners); -1 uses sky_looks.json physical.local_shadow_contrast."));

// The estate's middle (DIWeather's calendar: the field's middle at the level's origin).
constexpr double MiddleLat = 55.53, MiddleLon = -5.55;
// Where the atmosphere's planet top goes in a level that doesn't say: a little under Ordnance Datum
// (below the sea and the lowest land, so the horizon never shows a gap under the land).
constexpr double PlanetTopZ = -1500.0;

// A float property by name (an engine field with no setter in every version), set.
bool SetFloatProperty(UObject* Obj, const TCHAR* Name, float Value)
{
	if (!Obj) return false;
	FFloatProperty* Prop = CastField<FFloatProperty>(Obj->GetClass()->FindPropertyByName(FName(Name)));
	if (!Prop) return false;
	Prop->SetPropertyValue_InContainer(Obj, Value);
	return true;
}

bool SetBoolProperty(UObject* Obj, const TCHAR* Name, bool bValue)
{
	if (!Obj) return false;
	FBoolProperty* Prop = CastField<FBoolProperty>(Obj->GetClass()->FindPropertyByName(FName(Name)));
	if (!Prop) return false;
	Prop->SetPropertyValue_InContainer(Obj, bValue);
	return true;
}

bool SetByteProperty(UObject* Obj, const TCHAR* Name, int32 Value)
{
	if (!Obj) return false;
	FProperty* Prop = Obj->GetClass()->FindPropertyByName(FName(Name));
	if (FByteProperty* Byte = CastField<FByteProperty>(Prop))
	{
		Byte->SetPropertyValue_InContainer(Obj, (uint8)Value);
		return true;
	}
	if (FEnumProperty* Enum = CastField<FEnumProperty>(Prop))
	{
		Enum->GetUnderlyingProperty()->SetIntPropertyValue(Enum->ContainerPtrToValuePtr<void>(Obj), (int64)Value);
		return true;
	}
	return false;
}

int32 ReadByteProperty(const UObject* Obj, const TCHAR* Name, int32 Default)
{
	if (!Obj) return Default;
	const FProperty* Prop = Obj->GetClass()->FindPropertyByName(FName(Name));
	if (const FByteProperty* Byte = CastField<FByteProperty>(Prop)) return Byte->GetPropertyValue_InContainer(Obj);
	if (const FEnumProperty* Enum = CastField<FEnumProperty>(Prop))
		return (int32)Enum->GetUnderlyingProperty()->GetSignedIntPropertyValue(Enum->ContainerPtrToValuePtr<void>(Obj));
	return Default;
}

UObject* ReadObjectProperty(const UObject* Obj, const TCHAR* Name)
{
	if (!Obj) return nullptr;
	const FObjectPropertyBase* Prop = CastField<FObjectPropertyBase>(Obj->GetClass()->FindPropertyByName(FName(Name)));
	return Prop ? Prop->GetObjectPropertyValue_InContainer(Obj) : nullptr;
}

std::string ReadText(const FString& Path)
{
	FString Text;
	return FFileHelper::LoadFileToString(Text, *Path) ? std::string(TCHAR_TO_UTF8(*Text)) : std::string();
}

template <class T>
T* SpawnPiece(UWorld* W, const TCHAR* Label, const FVector& At)
{
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	P.ObjectFlags |= RF_Transient;
	T* A = W->SpawnActor<T>(T::StaticClass(), FTransform(At), P);
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] sky: the level has no %s: made one"), Label);
	return A;
}
} // namespace

ADISky::ADISky()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;   // (after the camera has moved: the dome and the sheet follow it this frame)
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

ADIWeather* ADISky::Weather() const
{
	return Cast<ADIWeather>(GetOwner());
}

void ADISky::GeoAt(const FVector& At, double& Lat, double& Lon, double& Asl)
{
	TorqueWeather::Offset(MiddleLat, MiddleLon, At.X / 100.0, -At.Y / 100.0, Lat, Lon);
	Asl = At.Z / 100.0;
}

void ADISky::BeginPlay()
{
	Super::BeginPlay();
	// The looks: Data/Sky/sky_looks.json over the defaults.
	const FString LooksPath = FPaths::Combine(FPaths::ProjectDir(), TEXT("Data/Sky/sky_looks.json"));
	const std::string Text = ReadText(LooksPath);
	std::string Why;
	if (Text.empty())
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] sky: no %s; the default looks"), *LooksPath);
	}
	else if (!TorqueSky::LoadLooks(Text, Looks, &Why))
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] sky: %s isn't readable (%s); the default looks"), *LooksPath, UTF8_TO_TCHAR(Why.c_str()));
	}
	else
	{
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] sky: looks from %s"), *LooksPath);
	}
	// Start night illumination when the last direct solar contribution fades out.
	// A later handoff left a band with neither light at both dawn and dusk.
	Looks.MoonTakesOverDeg = FMath::Max(Looks.MoonTakesOverDeg, Looks.SunFadeToDeg);
	LoadPhysical(LooksPath);

	// The light a lightning flash casts on the land, off until one does.
	FlashLight = NewObject<UPointLightComponent>(this, TEXT("FlashLight"));
	if (FlashLight)
	{
		FlashLight->SetMobility(EComponentMobility::Movable);
		FlashLight->SetupAttachment(GetRootComponent());
		FlashLight->SetUsingAbsoluteLocation(true);
		FlashLight->RegisterComponent();
		FlashLight->bUseInverseSquaredFalloff = true;
		FlashLight->SetIntensityUnits(ELightUnits::Candelas);
		FlashLight->SetAttenuationRadius(3000000.0f);   // 30 km
		FlashLight->SetCastShadows(false);
		// Keep the transient out of the history of the fog and indirect light.
		FlashLight->SetVolumetricScatteringIntensity(0.f);
		FlashLight->SetIndirectLightingIntensity(0.f);
		FlashLight->SetLightColor(FLinearColor(0.82f, 0.86f, 1.0f));
		FlashLight->SetIntensity(0.0f);
		FlashLight->SetVisibility(false);
	}

	// The pieces drawn round the camera (torque-shed-ue's levels placed them; here they are our own).
	StarDome = MakeProp(TEXT("StarDome"), TEXT("/Engine/BasicShapes/Sphere.Sphere"), TEXT("/Game/Weather/M_DIStars.M_DIStars"), FVector(100000.0), -20);
	HighSheet = MakeProp(TEXT("HighSheet"), TEXT("/Engine/BasicShapes/Plane.Plane"), TEXT("/Game/Weather/M_DIHighCloud.M_DIHighCloud"), FVector(300000.0, 300000.0, 1.0), -10);
	Rainbow = MakeProp(TEXT("Rainbow"), TEXT("/Engine/BasicShapes/Sphere.Sphere"), TEXT("/Game/Weather/M_DIRainbow.M_DIRainbow"), FVector(4000.0), -5);
	for (int32 I = 0; I < 8; ++I)
		if (UStaticMeshComponent* M = MakeProp(*FString::Printf(TEXT("RainShaft%d"), I), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"),
				TEXT("/Game/Weather/M_DIRainShaft.M_DIRainShaft"), FVector(30.0, 30.0, 10.0), 0))
		{
			ShaftMeshes.Add(M);
			FShaftSlot Slot;
			Slot.Mesh = M;
			Shafts.Add(Slot);
		}
	for (int32 I = 0; I < 4; ++I)
		if (UStaticMeshComponent* M = MakeProp(*FString::Printf(TEXT("Bolt%d"), I), TEXT("/Engine/BasicShapes/Plane.Plane"),
				TEXT("/Game/Weather/M_DIBolt.M_DIBolt"), FVector(1000.0, 600.0, 1.0), 10))
		{
			BoltMeshes.Add(M);
			FBoltSlot Slot;
			Slot.Mesh = M;
			Bolts.Add(Slot);
		}
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] sky: star dome %s, high sheet %s, rainbow %s, %d rain shafts, %d bolts"),
		StarDome ? TEXT("yes") : TEXT("NO"), HighSheet ? TEXT("yes") : TEXT("NO"), Rainbow ? TEXT("yes") : TEXT("NO"), Shafts.Num(), Bolts.Num());

	Find();
	Normalise();
}

void ADISky::EndPlay(const EEndPlayReason::Type Reason)
{
	for (const TWeakObjectPtr<AActor>& Ptr : MistPool)
		if (AActor* A = Ptr.Get()) A->Destroy();
	MistPool.Reset();
	for (FThunderOn& On : ThunderOn)
		if (UAudioComponent* Au = On.Audio.Get()) Au->Stop();
	ThunderOn.Reset();
	Super::EndPlay(Reason);
}

UStaticMeshComponent* ADISky::MakeProp(const TCHAR* Name, const TCHAR* Mesh, const TCHAR* Material, const FVector& Scale, int32 SortPriority)
{
	UStaticMesh* SM = LoadObject<UStaticMesh>(nullptr, Mesh);
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, Material);
	if (!SM || !Mat)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] sky: no %s (%s%s): run Tools/ue_build_weather.py"), Name, SM ? TEXT("") : Mesh, Mat ? TEXT("") : Material);
		return nullptr;
	}
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, FName(Name));
	C->SetMobility(EComponentMobility::Movable);
	C->SetupAttachment(GetRootComponent());
	C->SetUsingAbsoluteLocation(true);
	C->SetUsingAbsoluteRotation(true);
	C->SetUsingAbsoluteScale(true);
	C->SetStaticMesh(SM);
	C->SetMaterial(0, Mat);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCollisionResponseToAllChannels(ECR_Ignore);
	C->SetCastShadow(false);
	C->bAffectDistanceFieldLighting = false;
	C->bAffectDynamicIndirectLighting = false;
	C->SetAffectIndirectLightingWhileHidden(false);
	C->bVisibleInRayTracing = false;
	C->bVisibleInReflectionCaptures = false;
	C->bVisibleInRealTimeSkyCaptures = false;   // (the sky light sees the sky, not our props: no stars lighting the land)
	C->bReceivesDecals = false;
	C->bNeverDistanceCull = true;
	C->SetTranslucentSortPriority(SortPriority);
	C->SetWorldScale3D(Scale);
	C->SetWorldLocation(FVector(0.0, 0.0, -1e7));
	C->SetVisibility(false);
	C->RegisterComponent();
	AddInstanceComponent(C);
	return C;
}

void ADISky::Find()
{
	UWorld* W = GetWorld();
	if (!W) return;
	bFound = true;
	// The sun: the one tagged DISun, else the first (as ADIWeather turns).
	for (TActorIterator<ADirectionalLight> It(W); It; ++It)
	{
		const bool bTagged = It->ActorHasTag(FName(TEXT("DISun")));
		if (!SunPtr.IsValid() || bTagged) SunPtr = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (bTagged) break;
	}
	for (TActorIterator<ASkyLight> It(W); It && !SkyPtr.IsValid(); ++It) SkyPtr = It->GetLightComponent();
	for (TActorIterator<AExponentialHeightFog> It(W); It && !FogPtr.IsValid(); ++It) FogPtr = It->GetComponent();
	for (TActorIterator<AActor> It(W); It && !AtmoPtr.IsValid(); ++It) AtmoPtr = It->FindComponentByClass<USkyAtmosphereComponent>();
	for (TActorIterator<AActor> It(W); It && !CloudPtr.IsValid(); ++It) CloudPtr = It->FindComponentByClass<UVolumetricCloudComponent>();
	for (TActorIterator<APostProcessVolume> It(W); It && !PpvPtr.IsValid(); ++It)
		if (It->bUnbound) PpvPtr = *It;

	// Whatever the level lacks, made (the map thread's levels have all of them; a test level may not).
	if (!SunPtr.IsValid())
		if (ADirectionalLight* A = SpawnPiece<ADirectionalLight>(W, TEXT("sun"), FVector::ZeroVector))
		{
			A->Tags.Add(FName(TEXT("DISun")));
			SunPtr = Cast<UDirectionalLightComponent>(A->GetLightComponent());
		}
	if (!SkyPtr.IsValid())
		if (ASkyLight* A = SpawnPiece<ASkyLight>(W, TEXT("sky light"), FVector::ZeroVector)) SkyPtr = A->GetLightComponent();
	if (!FogPtr.IsValid())
		if (AExponentialHeightFog* A = SpawnPiece<AExponentialHeightFog>(W, TEXT("height fog"), FVector::ZeroVector)) FogPtr = A->GetComponent();
	if (!AtmoPtr.IsValid())
		if (ASkyAtmosphere* A = SpawnPiece<ASkyAtmosphere>(W, TEXT("sky atmosphere"), FVector(0.0, 0.0, PlanetTopZ)))
			AtmoPtr = A->FindComponentByClass<USkyAtmosphereComponent>();
	if (!CloudPtr.IsValid())
		if (AVolumetricCloud* A = SpawnPiece<AVolumetricCloud>(W, TEXT("volumetric cloud"), FVector::ZeroVector))
			CloudPtr = A->FindComponentByClass<UVolumetricCloudComponent>();
	if (!PpvPtr.IsValid())
		if (APostProcessVolume* A = SpawnPiece<APostProcessVolume>(W, TEXT("unbound post-process volume"), FVector::ZeroVector))
		{
			A->bUnbound = true;
			PpvPtr = A;
		}
	// (the guard puts our own cloud on before the first frame; a cloud made just now is looked at here)
	DICloudGuard::Check(W);
	bEngineCloud = FParse::Param(FCommandLine::Get(), TEXT("DIEngineCloud"));
	if (!OurCloudMat) OurCloudMat = DICloudGuard::OurCloud();

	if (!WeatherMpc) WeatherMpc = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Weather/MPC_Weather.MPC_Weather"));
	// (without MPC_Sky, the assets not built yet, the clouds stay the engine's own)
	if (!SkyMpc) SkyMpc = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Weather/MPC_Sky.MPC_Sky"));
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] sky: sun %s, sky light %s, fog %s, atmosphere %s, clouds %s (wears %s: %s), MPC_Sky %s"),
		SunPtr.IsValid() ? TEXT("yes") : TEXT("no"), SkyPtr.IsValid() ? TEXT("yes") : TEXT("no"), FogPtr.IsValid() ? TEXT("yes") : TEXT("no"),
		AtmoPtr.IsValid() ? TEXT("yes") : TEXT("no"), CloudPtr.IsValid() ? TEXT("yes") : TEXT("no"),
		*GetNameSafe(CloudPtr.IsValid() ? ReadObjectProperty(CloudPtr.Get(), TEXT("Material")) : nullptr),
		CloudsDrawn() ? TEXT("our own, drawn") : *CloudsWhyNot(), SkyMpc ? TEXT("yes") : TEXT("no"));
}

void ADISky::LoadPhysical(const FString& LooksPath)
{
	// (Q2) Real light: the figures in sky_looks.json "physical" (Docs/Lighting.md "Physical units").
	SunLux = 120000.f;
	ExposureCurveKeys = {FVector2f(-4.f, -2.f), FVector2f(-1.f, -1.6f), FVector2f(2.f, -1.f), FVector2f(5.f, -0.4f), FVector2f(8.f, 0.f), FVector2f(20.f, 0.f)};
	FString Text;
	TSharedPtr<FJsonObject> Root;
	const TSharedPtr<FJsonObject>* Phys = nullptr;
	const bool bRead = FFileHelper::LoadFileToString(Text, *LooksPath) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root;
	// [L4+ one picture] the weather side's: how much of the budget's base luminance the cloud's diffuse fill gives
	{
		const TSharedPtr<FJsonObject>* Cloud = nullptr;
		double V = 0.0;
		if (bRead && Root->TryGetObjectField(TEXT("cloud"), Cloud) && (*Cloud)->TryGetNumberField(TEXT("cloud_fill_share"), V) && V >= 0.0) CloudFillShare = float(V);
		if (bRead && Root->TryGetObjectField(TEXT("cloud"), Cloud) && (*Cloud)->TryGetNumberField(TEXT("cloud_tracing_max_km"), V) && V >= 10.0) CloudTracingMaxKm = float(FMath::Min(V, 400.0));
		if (bRead && Root->TryGetObjectField(TEXT("cloud"), Cloud) && (*Cloud)->TryGetNumberField(TEXT("aerial_under_deck"), V) && V >= 0.0) AerialUnderDeck = float(FMath::Min(V, 4.0));
		if (bRead && Root->TryGetObjectField(TEXT("cloud"), Cloud) && (*Cloud)->TryGetNumberField(TEXT("sky_light_under_fill"), V) && V > 0.0) SkyLightUnderFill = float(FMath::Min(V, 2.0));
		if (bRead && Root->TryGetObjectField(TEXT("cloud"), Cloud) && (*Cloud)->TryGetNumberField(TEXT("fog_emissive_share"), V) && V >= 0.0) FogEmissiveShare = float(FMath::Min(V, 4.0));
		if (bRead && Root->TryGetObjectField(TEXT("cloud"), Cloud) && (*Cloud)->TryGetNumberField(TEXT("fog_sun_through"), V) && V >= 0.0) FogSunThroughShare = float(FMath::Min(V, 1.0));
		if (bRead && Root->TryGetObjectField(TEXT("cloud"), Cloud) && (*Cloud)->TryGetNumberField(TEXT("cloud_shadow_extent_km"), V) && V >= 5.0) CloudShadowExtentKm = float(FMath::Min(V, 150.0));
		if (bRead && Root->TryGetObjectField(TEXT("cloud"), Cloud) && (*Cloud)->TryGetNumberField(TEXT("cloud_shadow_res_scale"), V) && V >= 0.5) CloudShadowResScale = float(FMath::Min(V, 8.0));
	}
	if (bRead && Root->TryGetObjectField(TEXT("physical"), Phys))
	{
		double V = 0.0;
		if ((*Phys)->TryGetNumberField(TEXT("sun_lux"), V) && V > 0.0) SunLux = float(V);
		if ((*Phys)->TryGetNumberField(TEXT("moon_full_lux"), V) && V > 0.0) MoonFullLux = float(V);
		if ((*Phys)->TryGetNumberField(TEXT("night_sky_scale"), V) && V > 0.0) NightSkyScale = float(V);
		if ((*Phys)->TryGetNumberField(TEXT("night_sky_light"), V) && V >= 0.0) NightSkyLight = float(FMath::Min(V, 1.0));
		if ((*Phys)->TryGetNumberField(TEXT("night_floor_lux"), V) && V >= 0.0) NightFloorLux = float(FMath::Min(V, 1.0));
		if ((*Phys)->TryGetNumberField(TEXT("night_floor_deg"), V) && V > 5.0) NightFloorDeg = float(FMath::Min(V, 90.0));
		if ((*Phys)->TryGetNumberField(TEXT("night_white_k"), V) && V >= 1500.0) NightWhiteK = float(FMath::Min(V, 12000.0));
		if ((*Phys)->TryGetNumberField(TEXT("white_adapt"), V) && V >= 0.0) WhiteAdapt = float(FMath::Min(V, 1.0));
		if ((*Phys)->TryGetNumberField(TEXT("white_tint_sign"), V)) WhiteTintSign = float(FMath::Clamp(V, -1.0, 1.0));
		if ((*Phys)->TryGetNumberField(TEXT("white_tint_max"), V) && V >= 0.0) WhiteTintMax = float(FMath::Min(V, 1.0));
		if ((*Phys)->TryGetNumberField(TEXT("deck_beam_cut"), V) && V >= 0.0) DeckBeamCut = float(FMath::Min(V, 0.98));
		if ((*Phys)->TryGetNumberField(TEXT("deck_spec_cut"), V) && V >= 0.0) DeckSpecCut = float(FMath::Min(V, 1.0));
		if ((*Phys)->TryGetNumberField(TEXT("deck_cloud_relight"), V) && V >= 0.0) DeckCloudRelight = float(FMath::Min(V, 1.0));
		// (L1) the one exposure model
		if ((*Phys)->TryGetNumberField(TEXT("exposure_bias"), V)) ExposureBias = float(FMath::Clamp(V, -4.0, 4.0));
		if ((*Phys)->TryGetNumberField(TEXT("adapt_to_bright"), V) && V > 0.0) AdaptToBright = float(V);
		if ((*Phys)->TryGetNumberField(TEXT("adapt_to_dark"), V) && V > 0.0) AdaptToDark = float(V);
		if ((*Phys)->TryGetNumberField(TEXT("adapt_ease_stops"), V) && V >= 0.0) AdaptEaseStops = float(V);
		if ((*Phys)->TryGetNumberField(TEXT("local_highlight_contrast"), V)) LocalHighlight = float(FMath::Clamp(V, 0.0, 1.0));
		if ((*Phys)->TryGetNumberField(TEXT("local_shadow_contrast"), V)) LocalShadow = float(FMath::Clamp(V, 0.0, 1.0));
		if ((*Phys)->TryGetNumberField(TEXT("local_shadow_night"), V)) LocalShadowNight = float(FMath::Clamp(V, 0.0, 1.0));
		if ((*Phys)->TryGetNumberField(TEXT("local_detail"), V)) LocalDetail = float(FMath::Clamp(V, 0.0, 4.0));
		if ((*Phys)->TryGetNumberField(TEXT("local_blur_blend"), V)) LocalBlurBlend = float(FMath::Clamp(V, 0.0, 1.0));
		if ((*Phys)->TryGetNumberField(TEXT("local_kernel_percent"), V)) LocalKernelPercent = float(FMath::Clamp(V, 1.0, 100.0));
		if ((*Phys)->TryGetNumberField(TEXT("meter_centre"), V)) MeterCentre = float(FMath::Clamp(V, 0.0, 1.0));
		if ((*Phys)->TryGetNumberField(TEXT("meter_low_percent"), V)) MeterLowPercent = float(FMath::Clamp(V, 0.0, 98.0));
		if ((*Phys)->TryGetNumberField(TEXT("meter_high_percent"), V)) MeterHighPercent = float(FMath::Clamp(V, double(MeterLowPercent) + 1.0, 100.0));
		DayMeterHigh = MeterHighPercent;
		DayHighlight = LocalHighlight;
		DayShadow = LocalShadow;
		if ((*Phys)->TryGetNumberField(TEXT("day_meter_high_percent"), V)) DayMeterHigh = float(FMath::Clamp(V, double(MeterLowPercent)+1.0, 100.0));
		if ((*Phys)->TryGetNumberField(TEXT("day_local_highlight"), V)) DayHighlight = float(FMath::Clamp(V, 0.0, 1.0));
		if ((*Phys)->TryGetNumberField(TEXT("day_local_shadow"), V)) DayShadow = float(FMath::Clamp(V, 0.0, 1.0));
		const auto Pair = [&](const TCHAR* Name, float Out[2])
		{
			const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
			if ((*Phys)->TryGetArrayField(Name, A) && A->Num() == 2)
			{
				Out[0] = float((*A)[0]->AsNumber());
				Out[1] = FMath::Max(float((*A)[1]->AsNumber()), Out[0] + 0.5f);
			}
		};
		Pair(TEXT("ev_range"), EvRange);
		const TArray<TSharedPtr<FJsonValue>>* Curve = nullptr;
		if ((*Phys)->TryGetArrayField(TEXT("exposure_curve"), Curve) && Curve->Num() >= 2)
		{
			ExposureCurveKeys.Reset();
			for (const TSharedPtr<FJsonValue>& K : *Curve)
			{
				const TArray<TSharedPtr<FJsonValue>>& P = K->AsArray();
				if (P.Num() == 2) ExposureCurveKeys.Add(FVector2f(float(P[0]->AsNumber()), float(P[1]->AsNumber())));
			}
		}
	}
	else
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] sky: no \"physical\" in %s: a real sun of %.0f lux and the built-in night"), *LooksPath, SunLux);
	}
	// The day's exposure figures were tuned under TunedLux: up by the same stops as the sun.
	PhysStops = FMath::Log2(FMath::Max(SunLux, 1.f) / TunedLux);
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] sky: physical light: sun %.0f lux (%+.2f stops on the tuned looks), full moon %.2f lux, the eye meters EV100 %.1f..%.1f, %d exposure curve keys"),
		SunLux, PhysStops, MoonFullLux, EvRange[0], EvRange[1], ExposureCurveKeys.Num());
}

float ADISky::LumScale() const
{
	return FMath::Lerp(NightSkyScale, FMath::Pow(2.f, PhysStops), FMath::Clamp(DayLightNow, 0.f, 1.f));
}

void ADISky::Normalise()
{
	// The look the sky model was tuned with (torque-shed-ue's levels), whatever the level's builder set:
	// everything after this is a scale on these. All of it dynamic: Lumen and virtual shadow maps.
	if (UDirectionalLightComponent* Sun = SunPtr.Get())
	{
		Sun->SetMobility(EComponentMobility::Movable);
		Sun->SetIntensity(SunLux);
		Sun->SetLightSourceAngle(SunAngle);
		Sun->SetLightColor(FLinearColor(SunColour));
		Sun->SetCastShadows(true);
		Sun->SetAtmosphereSunLight(true);
		SetBoolProperty(Sun, TEXT("bCastCloudShadows"), true);
		SetBoolProperty(Sun, TEXT("bCastShadowsOnClouds"), true);
		SetBoolProperty(Sun, TEXT("bCastShadowsOnAtmosphere"), true);
		SetBoolProperty(Sun, TEXT("bUseTemperature"), false);
		Sun->MarkRenderStateDirty();
	}
	if (USkyLightComponent* Sky = SkyPtr.Get())
	{
		Sky->SetMobility(EComponentMobility::Movable);
		SetBoolProperty(Sky, TEXT("bRealTimeCapture"), true);
		SetByteProperty(Sky, TEXT("SourceType"), (int32)ESkyLightSourceType::SLS_CapturedScene);
		Sky->SetIntensity(SkyIntensity);
		Sky->SetCastShadows(true);
		Sky->MarkRenderStateDirty();
	}
	if (UExponentialHeightFogComponent* Fog = FogPtr.Get())
	{
		Fog->SetMobility(EComponentMobility::Movable);
		Fog->SetFogDensity(FogDensity);
		Fog->SetFogHeightFalloff(0.15f);
		Fog->SetVolumetricFog(true);
		// Mostly round scattering, a little forward: with the estate's 0.7 the haze between you and the
		// sun lit up about twenty times brighter than across it, a white veil over everything sunward.
		Fog->SetVolumetricFogScatteringDistribution(FogForward);
		Fog->SetVolumetricFogAlbedo(FLinearColor(FogAlbedo, FogAlbedo, FogAlbedo).ToFColor(true));
		Fog->SetVolumetricFogExtinctionScale(1.0f);
		Fog->SetFogInscatteringColor(FogInscatter);
		Fog->SetDirectionalInscatteringColor(FogSunInscatter);
	}
	if (USkyAtmosphereComponent* Atmo = AtmoPtr.Get())
	{
		// The planet's top under the lowest land (UE Z 0 is Ordnance Datum), so the cloud layer's heights
		// above it are heights above the sea.
		if (ReadByteProperty(Atmo, TEXT("TransformMode"), 0) != (int32)ESkyAtmosphereTransformMode::PlanetTopAtComponentTransform)
		{
			SetByteProperty(Atmo, TEXT("TransformMode"), (int32)ESkyAtmosphereTransformMode::PlanetTopAtComponentTransform);
			if (AActor* Wx = Atmo->GetOwner())
				if (Wx->GetRootComponent() && Wx->GetRootComponent()->Mobility != EComponentMobility::Static)
					Wx->SetActorLocation(FVector(Wx->GetActorLocation().X, Wx->GetActorLocation().Y, PlanetTopZ));
		}
		Atmo->SetMieScatteringScale(Mie);
		Atmo->SetRayleighScatteringScale(Rayleigh);
		Atmo->MarkRenderStateDirty();
	}
	if (UVolumetricCloudComponent* Cloud = CloudPtr.Get())
	{
		SetFloatProperty(Cloud, TEXT("LayerBottomAltitude"), 1.4f);
		SetFloatProperty(Cloud, TEXT("LayerHeight"), 5.0f);
		Cloud->MarkRenderStateDirty();
	}
	if (APostProcessVolume* Ppv = PpvPtr.Get())
	{
		FPostProcessSettings& S = Ppv->Settings;
		S.bOverride_AutoExposureMethod = true;
		S.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
		S.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
		S.AutoExposureApplyPhysicalCameraExposure = false;
		S.bOverride_DynamicGlobalIlluminationMethod = true;
		S.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::Lumen;
		S.bOverride_ReflectionMethod = true;
		S.ReflectionMethod = EReflectionMethod::Lumen;
		// Glare on every bright light and the lens flare (Lights/DIGlare), as the player's settings ask; the
		// settings put the bloom's strength on (FDISettings::Apply, which also runs on this volume).
		{
			const FDISettings& Set = FDISettings::Get();
			DIGlare::Apply(S, Set.bLightGlare && Set.Bloom >= 0.005f, Set.bLensFlares);
		}
		// A trim on the exposure without a rebuild: -DIExposure=stops.
		float Trim = 0.0f;
		FParse::Value(FCommandLine::Get(), TEXT("DIExposure="), Trim);
		ExposureBias += Trim;
		ApplyExposure(S, 1.0f);
		DILumenQuality::ApplyPpv(S, DILumenQuality::GiQualityNow());
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] sky: one exposure model: bias %.2f (trim %.2f), meter EV100 %.1f to %.1f, %d curve keys, adapts %.1f stops/s to bright, %.1f to dark"),
			ExposureBias, Trim, EvRange[0], EvRange[1], ExposureCurveKeys.Num(), AdaptToBright, AdaptToDark);
	}
}

bool ADISky::CloudsDrawn() const
{
	return CloudsWhyNot().IsEmpty();
}

FString ADISky::CloudsWhyNot() const
{
	const UVolumetricCloudComponent* Cloud = CloudPtr.Get();
	if (!Cloud) return TEXT("no cloud in the level");
	if (!SkyMpc) return TEXT("no MPC_Sky (run Tools/ue_build_weather.py)");
	if (!Cloud->IsVisible()) return TEXT("the cloud is hidden (the cloud guard?)");
	static IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricCloud"));
	if (CVar && CVar->GetInt() == 0) return TEXT("r.VolumetricCloud 0");
	const UMaterialInterface* Mat = Cast<const UMaterialInterface>(ReadObjectProperty(Cloud, TEXT("Material")));
	const UMaterial* Base = Mat ? Mat->GetMaterial() : nullptr;
	if (!(Base && Base->GetName().Contains(TEXT("M_DICloud")))) return FString::Printf(TEXT("the cloud wears %s"), *GetNameSafe(Mat));
	return FString();
}

double ADISky::PlanetAsl() const
{
	// The atmosphere's ground: at its own place when the planet's top is put there, else the level's origin.
	if (const USkyAtmosphereComponent* Atmo = AtmoPtr.Get())
		if (ReadByteProperty(Atmo, TEXT("TransformMode"), 0) == (int32)ESkyAtmosphereTransformMode::PlanetTopAtComponentTransform)
			return Atmo->GetComponentLocation().Z / 100.0;
	return 0.0;
}

float ADISky::DayLightAt(double SunElevation) const
{
	TorqueSky::Inputs In;
	In.SunElevation = SunElevation;
	return (float)TorqueSky::Compute(In, Looks).DayLight;
}

double ADISky::LightElevationAt(double SunElevation) const
{
	return FMath::Max(SunElevation, Looks.SunLowestDeg);
}

void ADISky::SetSkyMpc(const TCHAR* Name, float Value) const
{
	UWorld* W = GetWorld();
	if (W && SkyMpc && SkyMpc->GetScalarParameterByName(FName(Name))) UKismetMaterialLibrary::SetScalarParameterValue(W, SkyMpc, FName(Name), Value);
}

void ADISky::Apply(const TorqueWeather::State& WeatherState, double SunElevation, double Haze, double GroundAsl, float Open, double ViewAsl)
{
	UWorld* W = GetWorld();
	if (!W) return;
	if (!bFound || !SunPtr.IsValid())
	{
		Find();
		Normalise();
	}
	UDirectionalLightComponent* Sun = SunPtr.Get();
	USkyLightComponent* Sky = SkyPtr.Get();
	UExponentialHeightFogComponent* Fog = FogPtr.Get();
	USkyAtmosphereComponent* Atmo = AtmoPtr.Get();
	UVolumetricCloudComponent* Cloud = CloudPtr.Get();
	APostProcessVolume* Ppv = PpvPtr.Get();
	const ADIWeather* Wx = Weather();

	TorqueSky::Inputs In;
	In.Weather = WeatherState;
	In.SunElevation = SunElevation;
	In.bRealSun = false;
	In.Haze = Haze;
	In.GroundAsl = GroundAsl;
	GroundAslNow = GroundAsl;
	ViewAslNow = ViewAsl;
	In.ViewAsl = ViewAsl;
	In.RainNear = RainNear;
	if (bSkyClock)
	{
		In.MoonElevation = MoonNow.Elevation;
		In.MoonPhaseAngle = MoonNow.PhaseAngle;
	}
	In.Lat = SkyLat;
	In.Lon = SkyLon;
	In.DayOfYear = Wx ? Wx->GetClock().DayOfYear(EstateCalendar()) : 250;
	WeatherNow = WeatherState;
	OpenNow = Open;
	In.bClouds = CloudsDrawn();
	const TorqueSky::Sky S = TorqueSky::Compute(In, Looks);
	Last = S;
	SunElevationNow = (float)SunElevation;
	bApplied = true;
	{
		// [L4+ one picture] One light budget from the cloud as drawn this frame.
		DILight::FBudgetInputs B;
		B.Sky = S;
		B.MoonLux = MoonFullLux * S.MoonLight / FMath::Max(Looks.MoonLightOfSun, 1e-9);
		B.SnowCover = FMath::Clamp(WeatherState.SnowDepth / 0.03, 0.0, 1.0);   // (white from about 3 cm)
		// [19 Dec] The drawn cloud on the sun's ray, from the map M_DICloud draws (0.21.0's shed: a full hard sun
		// under a grey drawn sky; the noon before, a fair drawn sky shading everything): the beam follows the screen.
		{
			const UDirectionalLightComponent* SunC = SunPtr.Get();
			const UWorld* SunWorld = GetWorld();   // (not W: the function's own W, C4456)
			const APlayerController* PC = SunWorld ? SunWorld->GetFirstPlayerController() : nullptr;
			const int32 Px = MapShown.empty() ? 0 : FMath::RoundToInt(FMath::Sqrt((double)MapShown.size() / 4.0));
			if (SunC && PC && PC->PlayerCameraManager && Px > 0 && Looks.MapGain > 0.0 && S.MoonTakeover <= 0.5)
			{
				const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
				const FVector ToSun = -SunC->GetForwardVector();
				const DIWeatherMap::FSunPath P = DIWeatherMap::CoverTowardSun(MapShown, Px, Looks.MapSizeM,
					(Cam.X - MapCentreShown.X) / 100.0, (Cam.Y - MapCentreShown.Y) / 100.0, ToSun.X, -ToSun.Y, ToSun.Z,
					S.Low.BaseAsl - ViewAsl, S.Low.TopAsl - ViewAsl, S.Mid.BaseAsl - ViewAsl, S.Mid.TopAsl - ViewAsl);
				if (P.bInMap)
				{
					B.SunRayLow = S.Low.Cover > 0.0 || S.LowDrawn.Cover > 0.0 ? P.LowCover : 0.0;
					B.SunRayMid = S.Mid.Cover > 0.0 || S.MidDrawn.Cover > 0.0 ? P.MidCover : 0.0;
				}
			}
		}
		B.NightFloorLux = NightFloorLux;   // (the same floor the night's light keeps, NightLightNow)
		Budget = DILight::Budget(B);
	}
	// [L4+ one picture, 19 Dec] The cloud's diffuse fill: the light bounced round inside a deck, from every
	// side, that the engine's cloud (sun single scattering + a few octaves + a sky light captured under the
	// deck itself) leaves out. Si-Beast round 13: a steady-rain base drew 153 cd/m2 where the budget (and an
	// overcast photograph) has ~2,500; the engine's ground-bounce switch filled a little of it with noise
	// (speckle, a grainy edge). M_DICloud emits Extinction x CloudFill, so deep inside cloud the radiance
	// tends to CloudFill: the budget's base luminance and colour, physical (no LumScale), eased.
	{
		// (only where the engine falls short: a closing deck, not broken cumulus, whose own shading and darker
		// bases the engine draws well; round 14: a fill under fair cumulus drew them flat white)
		const double Want = Budget.BaseLum * CloudFillShare * FMath::SmoothStep(0.3, 0.9, Budget.Closed);
		const FLinearColor Fill((float)(Budget.BaseColour.R * Want), (float)(Budget.BaseColour.G * Want), (float)(Budget.BaseColour.B * Want), 1.f);
		// (eased over ~2 s of real time since the last call: Apply runs every 0.1 s, not every frame; round 15b
		// eased by one frame's time and took ~19 s. A big jump, a clock change or a load, is shown at once.)
		const double NowS = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
		const float Since = CloudFillAt < 0.0 ? 1e6f : (float)(NowS - CloudFillAt);
		CloudFillAt = NowS;
		const bool bJump = CloudFillShown.R < 0.f || Since > 2.f
			|| FMath::Abs(Fill.G - CloudFillShown.G) > 4.f * FMath::Max(FMath::Min(Fill.G, CloudFillShown.G), 1.f);
		CloudFillShown = bJump ? Fill : FMath::Lerp(CloudFillShown, Fill, FMath::Clamp(Since * 0.5f, 0.f, 1.f));
		SetSkyMpc(TEXT("CloudFillR"), CloudFillShown.R);
		SetSkyMpc(TEXT("CloudFillG"), CloudFillShown.G);
		SetSkyMpc(TEXT("CloudFillB"), CloudFillShown.B);
	}
	const float DayLight = Wx ? Wx->GetDayLight() : (float)S.DayLight;
	DayLightNow = DayLight;

	if (Sun)
	{
		// (at night with the moon up, the light is the moon's: ADIWeather points it there)
		// (Q2: the moon's is real, a full moon high up MoonFullLux on the ground; the sky model gives its share of
		// that, MoonLightOfSun of the sun's at full.)
		const float MoonOfSun = (float)FMath::Max(Looks.MoonLightOfSun, 1e-9);
		float NightLux = S.MoonTakeover > 0.5 ? MoonFullLux * (float)S.MoonLight / MoonOfSun : SunLux * (float)S.SunScale;
		// The night floor: whatever the moon (set, new, behind a closed deck), never less than the sky's own glow on
		// the ground, so a night stays one you can just see by (the person's 17 Dec answer; 18 Dec: "it must not be
		// pitch black"). Real figures: clear starlight and airglow about 0.002 lux, a UK sky with towns' glow on cloud
		// 0.005-0.02 lux. ADIWeather points the light high (NightLightNow) whenever this floor is the light.
		const bool bNightFloor = S.MoonTakeover <= 0.5 && bSkyClock && SunElevation < Looks.MoonTakesOverDeg;
		if (bSkyClock && SunElevation < Looks.MoonTakesOverDeg)
		{
			const float FloorCvar = CVarNightFloor.GetValueOnGameThread();
			NightLux = FMath::Max(NightLux, FloorCvar >= 0.f ? FloorCvar : NightFloorLux);
		}
		// [L4+ one picture] Under a closed deck there is no beam: the ground's light is all diffuse, from the deck's
		// base (Budget.SunLux goes to ~0 as Budget.Closed goes to 1). SkyModel only dims the sun to sun_dim_dull, so
		// trees cast crisp shadows under 97% cover (weather thread, 19 Dec round 11). The beam on the ground follows the
		// budget's closing; the cloud is still lit by the full sun (CloudScatteredLuminanceScale makes up the cut), so
		// the base, and the sky light captured from it, stay as bright as the budget says.
		// [19 Dec, the person's 0.21.0 shed: a hard full sun across the floor under a sky that looked overcast; round 3:
		// a fair noon greyed out] The beam follows the cloud DRAWN on the sun's ray from here (Budget.BeamClosed, from
		// the painted map M_DICloud draws: weather thread's DIWeatherMap::CoverTowardSun), not the sky's overhead closing
		// (Budget.Closed stays for the base, haze and sky). A sun in a gap of an overcast shines; a sun behind the one
		// cloud of a fair sky doesn't. Its strength, mirror image, width and the cloud shadows all hang off it.
		const float BeamShut = (!bNightFloor && S.MoonTakeover <= 0.5) ? float(FMath::Clamp(Budget.BeamClosed, 0.0, 1.0)) : 0.f;
		float DeckCut = 1.f;
		if (!bNightFloor && S.MoonTakeover <= 0.5)
			DeckCut = FMath::Clamp(1.f - BeamShut * DeckBeamCut, 0.02f, 1.f);
		// The soft night floor illuminates the terrain only. Atmospheric scattering
		// should follow a celestial source, never a stand-in light at 60 degrees.
		Sun->SetAtmosphereSunLight(!bNightFloor);
		Sun->SetIntensity(NightLux * DeckCut);
		static const bool bTraceSky = FParse::Param(FCommandLine::Get(), TEXT("DIGraphicsTrial"));
		if (bTraceSky && Wx)
		{
			const int32 SourceId = bNightFloor ? 2 : (S.MoonTakeover > 0.5 ? 1 : 0);
			const double Now = FPlatformTime::Seconds();
			if (Now >= NextSkyTrace || SourceId != LastSkySource || FMath::Abs(Wx->GetClock().Hours - LastSkyHours) > 0.1)
			{
				NextSkyTrace = Now + 2.0;
				LastSkySource = SourceId;
				LastSkyHours = Wx->GetClock().Hours;
				const FString Line = FString::Printf(TEXT("%s hour=%.5f scale=%.6f sunDeg=%.4f moonDeg=%.4f source=%s lux=%.7f day=%.5f deck=%.4f\n"),
					*FDateTime::Now().ToString(), Wx->ClockHour(), Wx->GetTimeScale(), SunElevation, MoonNow.Elevation,
					bNightFloor ? TEXT("floor") : (SourceId == 1 ? TEXT("moon") : TEXT("sun")), NightLux * DeckCut, DayLight, DeckCut);
				FFileHelper::SaveStringToFile(Line, *(FPaths::ProjectSavedDir() / TEXT("GraphicsSky.log")),
					FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
			}
		}
		DeckCutNow = DeckCut;
		{
			// (19 Dec, puddles thread round 3: white glare on wet road, verge and water under a full overcast went away
			// only with the sun's specular at 0.) Through a closed deck there is no sun disc to mirror: a wet surface
			// shows the deck's base, which Lumen's reflections and the sky light already carry. The leftover cut beam
			// (2% of 120 klx, spread over sun_wide_deg) is still far brighter than the base, so it painted wet ground
			// white. The beam keeps its diffuse share; its mirror image fades as the deck closes.
			float Spec = 1.f;
			if (!bNightFloor && S.MoonTakeover <= 0.5)
				Spec = FMath::Clamp(1.f - BeamShut * DeckSpecCut, 0.f, 1.f);
			if (FMath::Abs(Spec - AppliedDeckSpec) > 0.02f || (Spec == 1.f && AppliedDeckSpec != 1.f))
			{
				Sun->SetSpecularScale(Spec);
				AppliedDeckSpec = Spec;
			}
		}
		if (FMath::Abs(DeckCut - AppliedDeckCut) > 0.03f || (DeckCut == 1.f && AppliedDeckCut != 1.f))
		{
			if (FStructProperty* P = CastField<FStructProperty>(Sun->GetClass()->FindPropertyByName(TEXT("CloudScatteredLuminanceScale"))))
				if (P->Struct == TBaseStructure<FLinearColor>::Get())
				{
					// (19 Dec, weather round 14: with the deck's base held to the budget by M_DICloud's fill, keeping the cloud
					// lit by the full sun as well counted the base twice: 4.4x the budget, the ground under it 17.7x. The fill
					// carries a closed deck's base; deck_cloud_relight 0 lets the cut beam light the cloud as it is.)
					const float Up = FMath::Lerp(1.f, 1.f / DeckCut, DeckCloudRelight);
					*P->ContainerPtrToValuePtr<FLinearColor>(Sun) = FLinearColor(Up, Up, Up, 1.f);
					Sun->MarkRenderStateDirty();
				}
			AppliedDeckCut = DeckCut;
		}
		// A sun behind a closed deck: next to no shadow, from a light as wide as the bright patch of cloud,
		// and its disc put out as the light widens.
		// (19 Dec) Widened only as far as the sun's own ray is clouded: a sun shining through a gap or a thin veil keeps
		// its crisp shadows (SunThrough near 1), one behind cloud spreads to the bright patch's width.
		{
			const float Hidden = FMath::Max(BeamShut, float(FMath::Clamp(1.0 - Budget.SunThrough, 0.0, 1.0)));
			const float Wide = (bNightFloor || S.MoonTakeover > 0.5) ? (float)S.SunAngle : (float)S.SunAngle * Hidden;
			Sun->SetLightSourceAngle(SunAngle + Wide);
		}
		const float Disc = (S.MoonTakeover > 0.5 || bNightFloor) ? 0.0f : (float)S.SunDisc;   // (the star dome draws the moon; the floor has no disc)
		Sun->SetAtmosphereSunDiskColorScale(FLinearColor(Disc, Disc, Disc, 1.0f));
		const FLinearColor Base(SunColour);
		FLinearColor Warm = FMath::Lerp(Base, FLinearColor(Base.R, Base.G * 0.62f, Base.B * 0.38f, 1.0f), bNightFloor ? 0.f : (float)S.SunWarm);
		// [L4+ one picture] Through a closed deck the light loses the clear air's low-sun red (Budget.BeamColour turns
		// from SunColour to the light through the cloud as the deck closes). Unreal already reddens the directional
		// through its atmosphere, so only the budget's change is put on it: BeamColour / SunColour, at unit luminance.
		// Open sky: no change. A low winter sun behind overcast: no more red beam under a blue sky light (the lilac).
		if (!bNightFloor && Budget.SunColour.Luma() > 1e-6 && Budget.BeamColour.Luma() > 1e-6)
		{
			const double R = Budget.BeamColour.R / FMath::Max(Budget.SunColour.R, 1e-6), G = Budget.BeamColour.G / FMath::Max(Budget.SunColour.G, 1e-6),
				Bl = Budget.BeamColour.B / FMath::Max(Budget.SunColour.B, 1e-6);
			// (19 Dec sweep: at a -0.4 deg sun SunColour's blue is ~0, so the plain ratio blew blue up and the storm dusk went
			// solid blue. The change is a nudge, no more: each channel 0.5-2x of green, and none once the sun's beam is
			// gone below 1 deg, where the deck cut and the moon/floor take over anyway.)
			const double Gate = FMath::SmoothStep(1.0, 4.0, (double)SunElevation);
			const double Rr = FMath::Lerp(1.0, FMath::Clamp(R / FMath::Max(G, 1e-6), 0.5, 2.0), Gate);
			const double Rb = FMath::Lerp(1.0, FMath::Clamp(Bl / FMath::Max(G, 1e-6), 0.5, 2.0), Gate);
			const double L = FMath::Max(0.2126 * Rr + 0.7152 + 0.0722 * Rb, 1e-6);
			Warm = FLinearColor(Warm.R * float(Rr / L), Warm.G * float(1.0 / L), Warm.B * float(Rb / L), 1.0f);
			const float Top = FMath::Max3(Warm.R, Warm.G, Warm.B);
			if (Top > 1.f) Warm = FLinearColor(Warm.R / Top, Warm.G / Top, Warm.B / Top, 1.0f);
		}
		if (!Sun->GetLightColor().Equals(Warm, 0.004f)) Sun->SetLightColor(Warm);
		// The drawn clouds' shadows on the ground: on wherever the sun's beam still comes through here, off once the
		// cloud on its ray has shut it (the beam is cut above, so the shadow on top would darken it twice). A sun in a
		// gap of an overcast keeps them: the sunlit patch with the deck's shadow round it.
		float Strength = (bNightFloor || S.MoonTakeover > 0.5 || !CloudsDrawn()) ? (float)S.CloudShadows : 1.f - BeamShut;
		// [20 Dec, round 4: the moonlit moor went black, -3.6 stops under a cloud's shadow, +0.06 with cloud shadows
		// off] By night the sky light is a sliver (night_sky_light) and barely fills a shadow (0.04 -> 0.12 lifted it
		// 0.2 stops), so a full-strength cloud shadow left the shaded ground 8% of the open, against the budget's
		// ShadeRatio (22% that night: what the moonlit sky and cloud base give the shade). As the night eye comes in,
		// the shadow keeps the budget's shade share of the beam itself: never darker than the light that is there.
		{
			// (21 Dec, round 5: gated by the light level alone, a bright moon's 0.2 lux left it half on: strength 0.93
			// against the budget's 0.78, the valley still a stop dark. Full once the moon or the night floor is the light.)
			double NightEye = 1.0 - FMath::SmoothStep(-2.0, 0.0, FMath::LogX(10.0, FMath::Max(Budget.GlobalLux, 1e-6)));
			if (bNightFloor || S.MoonTakeover > 0.5) NightEye = 1.0;
			const float Keep = float(FMath::Clamp(Budget.ShadeRatio, 0.0, 1.0) * NightEye);
			Strength = FMath::Min(Strength, 1.f - Keep);
		}
		if (FMath::Abs(Strength - AppliedShadowStrength) > 0.02f && SetFloatProperty(Sun, TEXT("CloudShadowOnSurfaceStrength"), Strength))
		{
			AppliedShadowStrength = Strength;
			Sun->MarkRenderStateDirty();
		}
		// [19 Dec, lighting sweep round 3] The cloud shadow map's reach and detail. The engine's 150 km at its
		// default resolution is ~300 m a texel: a 19% fair-weather sky of small cumulus averaged into one grey
		// shadow over the whole view (noon shade / sun 0.82 against the path tracer's 0.47; 0.56 with the map off).
		// Held near (cloud.cloud_shadow_extent_km, 40) and finer (cloud_shadow_res_scale, 4: ~2048 texels, ~20 m),
		// so each drawn cloud casts its own shadow with sunlight between.
		// (round 17: x4 cost ~7 ms of a 13 ms frame in steady rain, where a closed deck casts no shadow of its own
		// to draw. So the sharp map only while the sky is broken; under a closing deck the engine's coarse one,
		// switched with a margin so it doesn't flap.)
		if (Budget.Closed > 0.9) bShadowCoarse = true;
		else if (Budget.Closed < 0.75) bShadowCoarse = false;
		const float WantExtent = bShadowCoarse ? 150.f : CloudShadowExtentKm, WantRes = bShadowCoarse ? 1.f : CloudShadowResScale;
		if (WantExtent != AppliedShadowExtentKm || WantRes != AppliedShadowRes)
		{
			AppliedShadowExtentKm = WantExtent;
			AppliedShadowRes = WantRes;
			const bool bExt = SetFloatProperty(Sun, TEXT("CloudShadowExtent"), WantExtent);
			const bool bRes = SetFloatProperty(Sun, TEXT("CloudShadowMapResolutionScale"), WantRes);
			Sun->MarkRenderStateDirty();
			UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] sky: cloud shadow map %.0f km (%s) x%.1f resolution (%s)%s"), WantExtent,
				bExt ? TEXT("set") : TEXT("NOT set"), WantRes, bRes ? TEXT("set") : TEXT("NOT set"), bShadowCoarse ? TEXT(", coarse under a deck") : TEXT(""));
		}
	}
	if (Sky)
	{
		// (Q2) By night the sky light's capture is the star dome's glows, the clouds' and the haze's, still near
		// their old (4,700 lux) nits while the night camera opens 11 stops: distant woods and fields glowed green
		// in it on Si-Beast (8 Dec). It goes down to night_sky_light of itself as the day goes.
		const float CvarNight = CVarSkyNight.GetValueOnGameThread();
		const float NightShare = CvarNight >= 0.f ? FMath::Min(CvarNight, 1.f) : NightSkyLight;
		// [21 Dec, round 21] Under a closing deck the sky light's live capture sees the cloud's diffuse fill (M_DICloud)
		// and gave the ground 3.2x the budget's light (steady rain: 26,300 lux on a 0.094-albedo patch against 8,243;
		// sky light x0.31 -> 9,700; Lumen GI off and the sun off changed nothing; fair noon 0.98x). It is held to the
		// budget by cloud.sky_light_under_fill with the fill's own gate, so a fair sky is untouched.
		const float UnderFill = FMath::Lerp(1.f, SkyLightUnderFill, (float)FMath::SmoothStep(0.3, 0.9, Budget.Closed));
		Sky->SetIntensity(UnderFill * FMath::Max(CVarSkyLightTrim.GetValueOnGameThread(), 0.f) * SkyIntensity * (float)(S.SkyLightScale * S.SkyFill) * FMath::Lerp(NightShare, 1.f, FMath::Clamp(DayLight, 0.f, 1.f)));
	}
	// (lighting plan L1, Docs/Lighting.md "One exposure model") The eye, not a set of cases. One histogram meter over
	// the whole real range of light (physical.ev_range, EV100: a moonless moor to the sun on wet rock), weighted to
	// the middle of the view (what you look at), leaving out the darkest and brightest shares (a lamp or a glint
	// doesn't stop the scene down). How bright the scene then LOOKS is one curve by its EV100 (physical.exposure_curve:
	// a moonless night stays a night you can just see by, a sunny noon reads brighter than an overcast one). Local
	// exposure, the same day and night, under a roof or not, holds a sunlit doorway seen from a dim shed (and a dim
	// shed seen from the yard) as the eye does. The eye adjusts quickly toward the bright and more slowly toward the
	// dark, easing into its last stops (adapt_*). Nothing here asks "under a roof?" or "night?": the shed by day,
	// the walk in and out and the night all come from the light that is actually there.
	if (Ppv)
	{
		ApplyExposure(Ppv->Settings, DayLight);
		// (lighting plan L2) Lumen's figures for the quality tier in use (Data/Lights/quality.json)
		DILumenQuality::ApplyPpv(Ppv->Settings, DILumenQuality::GiQualityNow());
	}
	if (Fog)
	{
		Fog->SetFogDensity(FogDensity * (float)S.FogScale);
		// The rain's ground mist (heavy rain, a blizzard): the fog's second layer, thick low down and gone a
		// few metres up (falloff 2: a tenth as thick about 11 m up), set only when it changes.
		const float MistNow = FogDensity * 8.0f * GroundMist;
		if (FMath::Abs(MistNow - MistShown) > FogDensity * 0.05f || (MistNow > 0.0f && FMath::Abs(GroundMistZ - MistShownZ) > 200.0))
		{
			MistShown = MistNow;
			MistShownZ = GroundMistZ;
			Fog->SecondFogData.FogDensity = MistNow;
			Fog->SecondFogData.FogHeightFalloff = 2.0f;
			Fog->SecondFogData.FogHeightOffset = (float)(GroundMistZ - Fog->GetComponentLocation().Z);
			Fog->MarkRenderStateDirty();
		}
		// The haze's glow goes down with the sun (a trace stays for moonlight and the towns' glow), and
		// with a dull sky's dimmer light.
		Fog->SetFogInscatteringColor(FogInscatter * (FMath::Lerp((float)Looks.FogNightGlow, 1.0f, DayLight) * (float)S.FogLight));
		Fog->SetDirectionalInscatteringColor(FogSunInscatter * DayLight);
		// [L4+ one picture] The haze's glow. With r.SupportExpFogMatchesVolumetricFog (DefaultEngine.ini) the
		// engine drops the two colours above and lights the height fog with the sky atmosphere's ambient: a
		// clear-sky value that knows nothing of the cloud, so under a dark deck the haze glowed white as on a
		// fine day (Si-Beast round 11: the band under the deck went with ShowFlag.Fog 0). Scaled here to the
		// light budget's diffuse light and colour, the haze glows with the light that is actually there.
		const DILight::FRgb A = DILight::AmbientScale(Budget);
		// [21 Dec, round 20] The sky atmosphere's ambient that lights the fog is the atmosphere as lit by the
		// directional light, which under a deck the lighting side cuts to DeckCut (2%): the far fog went ~20x too
		// dark (the black horizon strip, gone with ShowFlag.Fog 0; di.HazeTrim 1.56 moved it 3%). AmbientScale
		// assumes the uncut sun, so the cut is given back here, to the fog only (not the sky: dawn clipping).
		const float DeckBack = CVarHazeDeckBack.GetValueOnGameThread() > 0 ? 1.f / FMath::Max(DeckCutNow, 0.02f) : 1.f;
		const float HazeTrim = FMath::Max(CVarHazeTrim.GetValueOnGameThread(), 0.f) * DeckBack;
		// [21 Dec, round 21 + UE 5.8 source] With ExpFogMatchesVolumetricFog the fog's glow is
		//   (VolumetricFogEmissive + sky ambient x albedo) x (1 - T) + sun x phase x albedo   (HeightFogCommon.ush:407)
		// and the inscattering colours above are ignored (FogRendering.cpp:450-452). Both lit terms carry the deck's
		// beam cut and know nothing of the drawn cloud between the sun and the air (the atmosphere's
		// HeightFogContribution scales both, SkyAtmosphereCommon.ush:356, HeightFogCommon.ush:334). So:
		//  - the sun's term goes through the cloud on the sun's ray: HeightFogContribution = Budget.SunThrough
		//    (dawn-glen, 82% broken cloud, SunThrough 0.31: the fog drew +0.5 stop over the path tracer, which shades
		//    it with the cloud), the ambient scale divided by it so the sky's share stays;
		//  - under a closing deck (the fill's gate) the fog's own glow is the budget's haze, as emissive (cd/m2: the
		//    luminance thick fog tends to, near and far alike, lighting no surface), and the ambient fades out so the
		//    light isn't counted twice. Round 20: the far fog was ~20x too dark (the horizon strip).
		const float FogGate = (float)FMath::SmoothStep(0.3, 0.9, Budget.Closed);
		FogSunShare = FMath::Clamp((float)FMath::Lerp(1.0, Budget.SunThrough, (double)(CVarFogSunThrough.GetValueOnGameThread() >= 0.f ? FMath::Min(CVarFogSunThrough.GetValueOnGameThread(), 1.f) : FogSunThroughShare)), 0.02f, 1.f);
		const float AmbK = HazeTrim * (1.f - FogGate) / FogSunShare;
		const FLinearColor Ambient((float)A.R * AmbK, (float)A.G * AmbK, (float)A.B * AmbK, 1.0f);
		if (!Ambient.Equals(FogAmbientShown, 0.01f))
		{
			FogAmbientShown = Ambient;
			Fog->SetSkyAtmosphereAmbientContributionColorScale(Ambient);
		}
		const float EmK = FogGate * (CVarFogEmissive.GetValueOnGameThread() >= 0.f ? CVarFogEmissive.GetValueOnGameThread() : FogEmissiveShare) * (float)Budget.HazeLum * FMath::Max(CVarHazeTrim.GetValueOnGameThread(), 0.f);
		const FLinearColor Emissive((float)Budget.HazeColour.R * EmK, (float)Budget.HazeColour.G * EmK, (float)Budget.HazeColour.B * EmK, 1.f);
		if (!Emissive.Equals(FogEmissiveShown, 0.005f * FMath::Max(1.f, FogEmissiveShown.G)))
		{
			FogEmissiveShown = Emissive;
			Fog->SetVolumetricFogEmissive(Emissive);
		}
	}
	if (Atmo)
	{
		// A white-grey west-coast overcast: almost no Rayleigh (the blue), thick Mie (the white haze).
		Atmo->SetMieScatteringScale(Mie * (float)S.MieScale);
		Atmo->SetRayleighScatteringScale(Rayleigh * (float)S.RayleighScale);
		// [20 Dec, round 18 -> 21 Dec, round 19] 0d26825e gave the atmosphere 1/DeckCut back (SkyLuminanceFactor) for the
		// dark horizon strip under a deck. Taken out: UE applies it only to bare-sky pixels (SkyAtmosphere.usf), the strip
		// is far ground seen through the aerial perspective, and a low sun's ray through cloud (BeamClosed -> 1) drove it
		// to 50x, clipping dawn-glen's sky 60-70% (lighting round 5). Held at 1 (the engine's).
		if (SkyBackShown != 1.f)
		{
			SkyBackShown = 1.f;
			Atmo->SetSkyLuminanceFactor(FLinearColor::White);
		}
		// (the fog's sun through the drawn cloud, set with the fog above)
		if (FMath::Abs(FogSunShare - FogSunShown) > 0.01f)
		{
			FogSunShown = FogSunShare;
			Atmo->SetHeightFogContribution(FogSunShare);
		}
		// [21 Dec, round 19] The strip is far ground and sea seen through the aerial perspective, lit by the cut
		// beam. Under a closing deck the
		// distance's look is the haze's (the fog, lit by the budget), so the atmosphere's own aerial perspective
		// is scaled by cloud.aerial_under_deck as the deck closes (1 = the engine's, as before).
		const float AerialCvar = CVarAerialDeck.GetValueOnGameThread();
		const float AerialDeck = AerialCvar >= 0.f ? AerialCvar : AerialUnderDeck;
		const float Aerial = FMath::Lerp(1.f, AerialDeck, (float)FMath::SmoothStep(0.75, 0.95, Budget.Closed));
		if (FMath::Abs(Aerial - AerialShown) > 0.01f)
		{
			AerialShown = Aerial;
			Atmo->SetAerialPespectiveViewDistanceScale(Aerial);
			UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] sky: aerial perspective x%.2f (closed %.2f)"), Aerial, Budget.Closed);
		}
	}
	// The clouds: the drawn layer's base and depth, above the planet's top.
	// [L4] The showers in view are towers, wherever they are (the sky model heaps the cloud only by the
	// camera's own air): the drawn layer reaches up to the tallest one near enough to see, and the material
	// heaps the low cloud up to it where the weather map's cloud is closed and unstable (mp.a, the CAPE).
	double TopAsl = S.TopAsl;
	double CellBaseN = 0.0, CellPerA = 0.0, CellMaxN = 0.0;
	// (-DINoCloudTowers: the layer as the sky model has it, for timing what the towers cost)
	static const bool bNoTowers = FParse::Param(FCommandLine::Get(), TEXT("DINoCloudTowers"));
	if (Wx && Wx->FieldNear().Valid() && In.bClouds && !bNoTowers)
	{
		const TorqueSky::KindLook& Tw = Looks.Kinds[TorqueSky::Towering];
		auto TowerTop = [&](double Cape) {
			const double Heap = Looks.LowHeapM + FMath::Min(FMath::Max(Cape, 0.0) / 100.0 * Looks.CapeDepthPer100, Looks.CapeMostM);
			return S.Low.BaseAsl + Tw.DepthM + Tw.CapeDepth * Heap;
		};
		FVector CamAt = FVector::ZeroVector;
		if (const APlayerController* PC = W->GetFirstPlayerController(); PC && PC->PlayerCameraManager) CamAt = PC->PlayerCameraManager->GetCameraLocation();
		double Tallest = 0.0;
		for (const FShowerCell& C : Wx->ShowersNow())
		{
			const double DE = C.East - CamAt.X / 100.0, DN = C.North + CamAt.Y / 100.0;
			if (DE * DE + DN * DN > FMath::Square(30000.0 + C.RadiusM) || C.Strength < 0.2) continue;
			Tallest = FMath::Max(Tallest, TowerTop(C.Cape));
		}
		if (Tallest > TopAsl) TopAsl = Tallest;
		const double Span = FMath::Max(TopAsl - S.BaseAsl, 1.0);
		// (the map's alpha is CAPE / 2000: a tower's top from it, as a share of the drawn layer)
		CellBaseN = FMath::Clamp((TowerTop(0.0) - S.BaseAsl) / Span, 0.0, 1.0);
		CellPerA = FMath::Max((TowerTop(2000.0) - TowerTop(0.0)) / Span, 0.0);
		CellMaxN = FMath::Clamp((TowerTop(1e6) - S.BaseAsl) / Span, 0.0, 1.0);
	}
	// (the sky model's layer shares were of its own span: rescaled if the layer grew for the towers)
	const double SpanScale = (S.TopAsl - S.BaseAsl) / FMath::Max(TopAsl - S.BaseAsl, 1.0);
	if (Cloud && In.bClouds)
	{
		const double Ground = PlanetAsl();
		const float BottomKm = (float)FMath::Max((S.BaseAsl - Ground) / 1000.0, 0.05);
		const float HeightKm = (float)FMath::Max((TopAsl - S.BaseAsl) / 1000.0, 0.2);
		if (FMath::Abs(AppliedBottomKm - BottomKm) > 0.005f || FMath::Abs(AppliedHeightKm - HeightKm) > 0.005f)
		{
			AppliedBottomKm = BottomKm;
			AppliedHeightKm = HeightKm;
			SetFloatProperty(Cloud, TEXT("LayerBottomAltitude"), BottomKm);
			SetFloatProperty(Cloud, TEXT("LayerHeight"), HeightKm);
			Cloud->MarkRenderStateDirty();
		}
		const float ViewSamples = (float)FMath::Clamp(Looks.CloudViewSamples, 0.25, 8.0);
		const float ShadowSamples = (float)FMath::Clamp(Looks.CloudShadowSamples, 0.25, 8.0);
		// [19 Dec, round 16] How far out the cloud is drawn. The engine's default stops at 50 km, so from low ground
		// a closed deck ended about a degree above the horizon and the bare sky showed beneath it, a near-black strip
		// (lit by the cut beam) between a 2,500 cd/m2 base and the haze. A deck 1 km up meets the horizon ~115 km off
		// over the curved earth: drawn out to cloud.cloud_tracing_max_km (180).
		if (CloudTracingMaxKm != AppliedTracingMaxKm)
		{
			AppliedTracingMaxKm = CloudTracingMaxKm;
			const bool bSet = SetFloatProperty(Cloud, TEXT("TracingMaxDistance"), CloudTracingMaxKm);
			SetFloatProperty(Cloud, TEXT("TracingStartMaxDistance"), FMath::Max(350.f, CloudTracingMaxKm * 2.f));
			Cloud->MarkRenderStateDirty();
			UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] sky: cloud drawn out to %.0f km (%s)"), CloudTracingMaxKm, bSet ? TEXT("set") : TEXT("NOT set"));
		}
		if (ViewSamples != AppliedViewSamples || ShadowSamples != AppliedShadowSamples)
		{
			AppliedViewSamples = ViewSamples;
			AppliedShadowSamples = ShadowSamples;
			const bool bView = SetFloatProperty(Cloud, TEXT("ViewSampleCountScale"), ViewSamples);
			const bool bShadow = SetFloatProperty(Cloud, TEXT("ShadowViewSampleCountScale"), ShadowSamples);
			Cloud->MarkRenderStateDirty();
			UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] sky: cloud samples x%.2f along the view (%s), x%.2f along the shadow (%s)"),
				ViewSamples, bView ? TEXT("set") : TEXT("NOT set"), ShadowSamples, bShadow ? TEXT("set") : TEXT("NOT set"));
		}
	}
	if (SkyMpc)
	{
		SetSkyMpc(TEXT("Cover"), (float)S.CoverShown);
		const double DensityMost = FMath::Max(Looks.DensityMost, 0.1);
		SetSkyMpc(TEXT("Density"), (float)FMath::Min(S.Density * Looks.ExtinctionScale, DensityMost));
		SetSkyMpc(TEXT("Albedo"), (float)S.Albedo);
		SetSkyMpc(TEXT("Shape"), (float)S.Shape);
		const TorqueSky::Sky::Drawn& Lo = S.LowDrawn;
		const TorqueSky::Sky::Drawn& Mi = S.MidDrawn;
		SetSkyMpc(TEXT("LowBottom"), (float)(Lo.Bottom * SpanScale));
		SetSkyMpc(TEXT("LowTop"), (float)(Lo.Top * SpanScale));
		DrawnBaseAsl = S.BaseAsl;
		DrawnTopAsl = TopAsl;
		DrawnLowTop = Lo.Top * SpanScale;
		DrawnCellBase = CellBaseN;
		DrawnCellPerA = CellPerA;
		DrawnCellMax = CellMaxN;
		SetSkyMpc(TEXT("CellBase"), (float)CellBaseN);
		SetSkyMpc(TEXT("CellPerA"), (float)CellPerA);
		SetSkyMpc(TEXT("CellMax"), (float)CellMaxN);
		SetSkyMpc(TEXT("LowLumps"), (float)Lo.Look.Lumps);
		SetSkyMpc(TEXT("LowRagged"), (float)Lo.Look.Ragged);
		SetSkyMpc(TEXT("LowBaseDark"), (float)Lo.Look.BaseDark);
		SetSkyMpc(TEXT("MidCover"), (float)Mi.CoverShown);
		// (the star dome looks up through the weather map at these heights: stars hide behind the cloud drawn there)
		SetSkyMpc(TEXT("StarLowM"), (float)FMath::Max(S.BaseAsl - ViewAslNow, 50.0));
		SetSkyMpc(TEXT("StarMidM"), (float)FMath::Max((S.Mid.BaseAsl > 0.0 ? S.Mid.BaseAsl : S.BaseAsl + 2500.0) - ViewAslNow, 100.0));
		SetSkyMpc(TEXT("MidBottom"), (float)(Mi.Bottom * SpanScale));
		SetSkyMpc(TEXT("MidTop"), (float)(Mi.Top * SpanScale));
		SetSkyMpc(TEXT("MidDensity"), (float)FMath::Min(Mi.Look.Density * Looks.ExtinctionScale, DensityMost));
		SetSkyMpc(TEXT("MidShape"), (float)Mi.Look.Shape);
		SetSkyMpc(TEXT("MidLumps"), (float)Mi.Look.Lumps);
		SetSkyMpc(TEXT("MidRagged"), (float)Mi.Look.Ragged);
		SetSkyMpc(TEXT("MidAlbedo"), (float)Mi.Albedo);
		SetSkyMpc(TEXT("MidBaseDark"), (float)Mi.Look.BaseDark);
		// The cloud material's figures (sizes fixed: a size that followed the weather rescaled the whole
		// sky about the level's origin).
		SetSkyMpc(TEXT("V2LowShapeM"), (float)FMath::Max(Looks.V2ShapeM, 100.0));
		SetSkyMpc(TEXT("V2LowDetailM"), (float)FMath::Max(Looks.V2DetailM, 10.0));
		SetSkyMpc(TEXT("V2MidShapeM"), (float)FMath::Max(Looks.V2MidShapeM, 100.0));
		SetSkyMpc(TEXT("V2MidDetailM"), (float)FMath::Max(Looks.V2MidDetailM, 10.0));
		const double LayerDepth = FMath::Max(S.TopAsl - S.BaseAsl, 0.0);
		SetSkyMpc(TEXT("V2LowDeepErode"), (float)TorqueSky::V2DeepErode(LayerDepth * FMath::Max(Lo.Top - Lo.Bottom, 0.0), Looks));
		SetSkyMpc(TEXT("V2MidDeepErode"), (float)TorqueSky::V2DeepErode(LayerDepth * FMath::Max(Mi.Top - Mi.Bottom, 0.0), Looks));
		SetSkyMpc(TEXT("V2BroadM"), (float)FMath::Max(Looks.V2BroadM, 1000.0));
		SetSkyMpc(TEXT("V2Patchy"), (float)Looks.V2Patchy);
		SetSkyMpc(TEXT("V2Erode"), (float)Looks.V2Erode);
		SetSkyMpc(TEXT("V2ErodeRagged"), (float)Looks.V2ErodeRagged);
		SetSkyMpc(TEXT("V2EdgeSharp"), (float)FMath::Max(Looks.V2EdgeSharp, 0.1));
		SetSkyMpc(TEXT("V2Billow"), (float)Looks.V2Billow);
		SetSkyMpc(TEXT("V2Extinction"), (float)Looks.V2Extinction);
		SetSkyMpc(TEXT("V2DeckThin"), (float)Looks.V2DeckThin);
		SetSkyMpc(TEXT("V2ClosedFrom"), (float)Looks.V2ClosedFrom);
		SetSkyMpc(TEXT("V2ClosedFull"), (float)Looks.V2ClosedFull);
		SetSkyMpc(TEXT("V2DetailFadeKm"), (float)Looks.V2DetailFadeKm);
		SetSkyMpc(TEXT("V2LowDensity"), (float)(S.Density));
		SetSkyMpc(TEXT("V2MidDensity"), (float)Mi.Look.Density);
		SetSkyMpc(TEXT("CloudPhaseG"), (float)Looks.CloudPhaseG);
		SetSkyMpc(TEXT("CloudPhaseG2"), (float)Looks.CloudPhaseG2);
		SetSkyMpc(TEXT("CloudPhaseBlend"), (float)Looks.CloudPhaseBlend);
		SetSkyMpc(TEXT("CloudMsContribution"), (float)(Looks.CloudMsContribution * S.CloudMs));
		SetSkyMpc(TEXT("CloudMsOcclusion"), (float)Looks.CloudMsOcclusion);
		SetSkyMpc(TEXT("CloudMsEccentricity"), (float)Looks.CloudMsEccentricity);
		SetSkyMpc(TEXT("HighCover"), (float)S.HighShown);
		SetSkyMpc(TEXT("HighSheet"), (float)S.HighSheet);
		SetSkyMpc(TEXT("HighOpacity"), (float)Looks.HighOpacity);
		SetSkyMpc(TEXT("Halo"), (float)S.Halo);
		SetSkyMpc(TEXT("ShaftLight"), (float)Looks.ShaftLight);
		// The night sky (the star dome's).
		// (the drawn clouds hide the stars themselves; under a deck all but closed they are put out too, as
		// the far dome isn't always fogged by the cloud: the estate's 1 AM storm showed stars through it)
		const float Seen = (float)(1.0 - FMath::SmoothStep(0.6, 0.95, FMath::Max(S.CoverShown, Mi.CoverShown)));
		StarsSeen = Seen;
		// (Q2: their nits were tuned under the old 4,700 lux sun and night camera: LumScale keeps their look.)
		const float Lum = LumScale();
		SetSkyMpc(TEXT("Stars"), (float)(S.Stars * Looks.StarGain) * Seen * Lum);
		SetSkyMpc(TEXT("MilkyWay"), (float)(S.MilkyWay * Looks.MilkyWayGain) * Seen * Lum);
		SetSkyMpc(TEXT("MoonDisc"), (float)(S.MoonDisc * TunedLux) * Seen * Lum);
		SetSkyMpc(TEXT("EarthShine"), (float)Looks.EarthShine * Lum);
		SetSkyMpc(TEXT("SkyGlow"), (float)S.Glow * Lum);
		// The storm's anvil; the rare skies.
		SetSkyMpc(TEXT("Anvil"), (float)S.Anvil);
		SetSkyMpc(TEXT("SunDogs"), (float)S.SunDogs);
		SetSkyMpc(TEXT("Contrails"), (float)S.Contrails);
		SetSkyMpc(TEXT("Fogbow"), (float)S.Fogbow);
		SetSkyMpc(TEXT("Glory"), (float)S.Glory);
		// (Q2: the aurora and noctilucent cloud are night glows in the star dome's old nits too. Left out of LumScale
		// at first, a green aurora 22 times too bright for the night camera filled the real-time sky light, and Lumen
		// bounced it: distant trees, fields and burns glowed green on Si-Beast, 8 Dec.)
		SetSkyMpc(TEXT("Aurora"), (float)(S.Aurora * Looks.AuroraGain) * Seen * Lum);
		SetSkyMpc(TEXT("AuroraTop"), (float)S.AuroraTopDeg);
		SetSkyMpc(TEXT("AuroraBearing"), (float)S.AuroraBearing);
		SetSkyMpc(TEXT("Nlc"), (float)(S.Noctilucent * Looks.NlcGain) * Seen * Lum);
	}
	// (MPC_Weather's CloudShadow and LeafGlow are ADIWeather's, from Now())
}

void ADISky::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	KeepCloudMaterial();
	TickCloudsCheck();
	TickRing();
	TickDrift(DeltaSeconds);
	TickHighSheet();
	TickMist();
	TickWeatherMap();
	TickRainShafts(DeltaSeconds);
	TickRainbow();
	TickStarDome();
	TickLightning(DeltaSeconds);
	TickMeteors();
	TickLumenFresh();
}

void ADISky::TickLumenFresh()
{
	// (Q2) Lumen keeps each surface's bounced light in its surface cache and refreshes far cards only now and
	// then (r.LumenScene.Radiosity.UpdateFactor 64). After a sudden change of light (the game loading into the
	// level's own daylight before the clock is applied, the clock moved, a save loaded at night) far woods held
	// the day's bounce for minutes: whole hillsides glowed green at night on Si-Beast (8 Dec). So when the day's
	// light jumps, the cache is cleared once, a couple of frames after (r.LumenScene.SurfaceCache.Reset).
	if (!bApplied) return;
	const float Now = DayLightNow;
	if (LumenDayLight < 0.f) { LumenDayLight = Now; LumenResetIn = 3; return; }   // (the first applied frame)
	if (FMath::Abs(Now - LumenDayLight) > 0.25f) LumenResetIn = 3;
	LumenDayLight = FMath::FInterpTo(LumenDayLight, Now, GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f, 0.5f);
	if (LumenResetIn > 0 && --LumenResetIn == 0)
	{
		LumenDayLight = Now;
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("r.LumenScene.SurfaceCache.Reset")))
		{
			V->Set(1, ECVF_SetByCode);
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] sky: Lumen's surface cache cleared (the day's light jumped to %.2f)"), Now);
		}
	}
}

bool ADISky::KeepCloudMaterial()
{
	// Every frame (one property read): the cloud still there but no longer wearing our material. Seen on
	// the PC in every co-op test map ("it wore None", host and guest alike): ours put back on it at once,
	// the weather map's instance if it has one, before a frame is drawn without clouds. Our material is
	// held here too, so nothing can let it go.
	UWorld* W = GetWorld();
	UVolumetricCloudComponent* Cloud = CloudPtr.Get();
	if (!W || !Cloud || !SkyMpc || bEngineCloud) return false;
	UMaterialInterface* Wears = Cast<UMaterialInterface>(ReadObjectProperty(Cloud, TEXT("Material")));
	if (Wears && (Wears == CloudMid || Wears == OurCloudMat)) return false;
	const UMaterial* Base = Wears ? Wears->GetMaterial() : nullptr;
	if (Base && Base->GetName().Contains(TEXT("M_DICloud"))) return false;
	if (!OurCloudMat) OurCloudMat = DICloudGuard::OurCloud();
	UMaterialInterface* Own = CloudMid ? static_cast<UMaterialInterface*>(CloudMid.Get()) : OurCloudMat.Get();
	FObjectPropertyBase* Prop = CastField<FObjectPropertyBase>(Cloud->GetClass()->FindPropertyByName(FName(TEXT("Material"))));
	if (!Own || !Prop || !DICloudGuard::WhyNot(Own, W).IsEmpty()) return false;
	++CloudLostCount;
	if (CloudLostCount <= 3 || CloudLostCount % 100 == 0)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] sky: the cloud lost its material (it wore %s, cloud %s, %d times so far): %s put back"),
			*GetNameSafe(Wears), *GetNameSafe(Cloud->GetOwner()), CloudLostCount, *GetNameSafe(Own));
	}
	Prop->SetObjectPropertyValue_InContainer(Cloud, Own);
	Cloud->MarkRenderStateDirty();
	return true;
}

void ADISky::TickCloudsCheck()
{
	// Once a second: whether our clouds are still drawn, and why not, logged when that changes.
	UWorld* W = GetWorld();
	if (!W || !bFound) return;
	const double NowSec = W->GetTimeSeconds();
	if (NowSec - CloudsCheckedAt < 1.0) return;
	CloudsCheckedAt = NowSec;
	FString Why = CloudsWhyNot();
	if (KeepCloudMaterial()) Why = CloudsWhyNot();
	if (!Why.IsEmpty() && (!CloudPtr.IsValid() || !SkyMpc))
	{
		CloudPtr.Reset();
		CloudMid = nullptr;
		bMapTried = false;
		Find();
		Why = CloudsWhyNot();
	}
	if (Why != CloudsWhyLogged)
	{
		const UVolumetricCloudComponent* Cloud = CloudPtr.Get();
		const AActor* CloudOwner = Cloud ? Cloud->GetOwner() : nullptr;
		const FString State = Why.IsEmpty() ? FString(TEXT("drawn")) : TEXT("not drawn: ") + Why;
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] sky: clouds %s (cloud %s, wears %s)"), *State, *GetNameSafe(CloudOwner),
			*GetNameSafe(Cloud ? ReadObjectProperty(Cloud, TEXT("Material")) : nullptr));
		CloudsWhyLogged = Why;
	}
}

// --- The showers round about ------------------------------------------------------------------------------

void ADISky::TickRing()
{
	// Under a showery or a heavy spell, a ring of made-up showers round the estate (the same on every
	// machine: from the spell's start), so the showers can be seen coming, with their shafts and storms.
	const ADIWeather* Wx = Weather();
	if (!Wx || !bApplied) return;
	// [L4] With the weather field there is no made-up ring: its showers are real and the rain falls from them.
	if (Wx->FieldNear().Valid())
	{
		if (Ring.N != 0) Ring = TorqueWeather::Grid();
		RingMadeFor = -1.0;
		RainNear = 0.0;
		for (const FShowerCell& C : Wx->ShowersNow()) RainNear = FMath::Max(RainNear, C.Rain);
		return;
	}
	const FWeatherState& State = Wx->GetState();
	const FSpell* Spell = SpellAt(State, State.Hours);
	const bool bWant = Spell && (Spell->Kind == EWeatherKind::Showers || Spell->Kind == EWeatherKind::Heavy);
	if (!bWant)
	{
		if (Ring.N != 0) Ring = TorqueWeather::Grid();
		RingMadeFor = -1.0;
		RainNear = 0.0;
		return;
	}
	const FEstateCalendar& C = EstateCalendar();
	RingDriftS = FMath::Max(State.Hours - Spell->From, 0.0) / FEstateClock::Rate(C);
	if (Spell->From == RingMadeFor && Ring.Valid()) return;
	RingMadeFor = Spell->From;
	const bool bStorm = IsThunderSpell(*Spell);
	const bool bHeavy = Spell->Kind == EWeatherKind::Heavy;
	const uint32 Seed = (uint32)GetTypeHash(Spell->From);
	// The ring's base is the weather here, drier (the showers are the wet part of it).
	TorqueWeather::State Base = WeatherNow;
	Base.Rain = bHeavy ? Base.Rain * 0.5 : 0.0;
	Ring = TorqueSky::ShowersAround(Base, MiddleLat, MiddleLon, bHeavy ? 10 : 7, bStorm ? 9.0 : bHeavy ? 6.0 : 4.0, Seed);
	RainNear = 0.0;
	for (TorqueWeather::State& P : Ring.Points)
	{
		if (bStorm && P.Rain > Base.Rain)
		{
			P.Cape = FMath::Max(P.Cape, 1400.0);
			P.Code = 95;
		}
		RainNear = FMath::Max(RainNear, P.Rain);
	}
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] sky: a ring of %s round the estate (wettest %.1f mm/h)"),
		bStorm ? TEXT("thunderstorms") : TEXT("showers"), RainNear);
}

TorqueSky::MapGrids ADISky::Grids() const
{
	TorqueSky::MapGrids G;
	// [L4] The weather field, painted round the camera by ADIWeather: the one weather the rain falls from.
	// (It carries its own drift: its showers move on the wind as they are painted.)
	if (const ADIWeather* Wx = Weather(); Wx && Wx->FieldNear().Valid())
	{
		G.Near = &Wx->FieldNear();
		if (Wx->FieldWide().Valid()) G.Wide = &Wx->FieldWide();
		return G;
	}
	if (Ring.Valid())
	{
		G.Wide = &Ring;
		G.WideDriftS = RingDriftS;
	}
	return G;
}

// --- The clouds' drift ---------------------------------------------------------------------------------------

void ADISky::TickDrift(float DeltaSeconds)
{
	UWorld* W = GetWorld();
	ADIWeather* Wx = Weather();
	if (!W || !bApplied) return;
	// Carried on the wind at each layer's height, every frame.
	const double SpeedE[3] = {Last.LowDrawn.DriftE, Last.MidDrawn.DriftE, Last.HighDriftE};
	const double SpeedN[3] = {Last.LowDrawn.DriftN, Last.MidDrawn.DriftN, Last.HighDriftN};
	const bool bHost = Wx && Wx->HasAuthority();
	const bool bSend = bHost && W->GetTimeSeconds() - SentDriftAt > 2.0;   // to everyone every couple of seconds
	if (bSend) SentDriftAt = W->GetTimeSeconds();
	for (int32 Ly = 0; Ly < 3; ++Ly)
	{
		DriftE[Ly] += SpeedE[Ly] * DeltaSeconds;
		DriftN[Ly] += SpeedN[Ly] * DeltaSeconds;
		if (!Wx) continue;
		double SharedE = 0.0, SharedN = 0.0;
		if (bHost)
		{
			if (bSend) Wx->ShareDrift(Ly, DriftE[Ly], DriftN[Ly]);
		}
		else if (Wx->SharedDrift(Ly, SharedE, SharedN))
		{
			// Joined: the host's at once; then eased towards it.
			const double Off = FMath::Sqrt(FMath::Square(SharedE - DriftE[Ly]) + FMath::Square(SharedN - DriftN[Ly]));
			const double K = Off > 2000.0 ? 1.0 : FMath::Min(DeltaSeconds * 0.5, 1.0);
			DriftE[Ly] += (SharedE - DriftE[Ly]) * K;
			DriftN[Ly] += (SharedN - DriftN[Ly]) * K;
		}
	}
	// (Metres along the level's x east and y south.)
	static const TCHAR* const Names[3][2] = {{TEXT("DriftX"), TEXT("DriftY")}, {TEXT("MidDriftX"), TEXT("MidDriftY")}, {TEXT("HighDriftX"), TEXT("HighDriftY")}};
	for (int32 Ly = 0; Ly < 3; ++Ly)
	{
		SetSkyMpc(Names[Ly][0], (float)DriftE[Ly]);
		SetSkyMpc(Names[Ly][1], (float)-DriftN[Ly]);
	}
}

void ADISky::ApplyExposure(FPostProcessSettings& PS, float DayLight)
{
	// (lighting plan L1) The one exposure model: see the comment in Apply (and Docs/Lighting.md).
	PS.bOverride_AutoExposureMethod = true;
	PS.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
	PS.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	PS.AutoExposureApplyPhysicalCameraExposure = false;
	// The meter: the whole real range, by EV100 (r.DefaultFeature.AutoExposure.ExtendDefaultLuminanceRange), its
	// histogram wide enough to see all of it.
	PS.bOverride_AutoExposureMinBrightness = PS.bOverride_AutoExposureMaxBrightness = true;
	PS.AutoExposureMinBrightness = EvRange[0];
	PS.AutoExposureMaxBrightness = EvRange[1];
	PS.bOverride_HistogramLogMin = PS.bOverride_HistogramLogMax = true;
	PS.HistogramLogMin = EvRange[0] - 2.f;
	PS.HistogramLogMax = EvRange[1] + 2.f;
	PS.bOverride_AutoExposureLowPercent = PS.bOverride_AutoExposureHighPercent = true;
	PS.AutoExposureLowPercent = MeterLowPercent;
	// Keep more of the sunlit view through glass while retaining the dashboard.
	// Use the same curve on foot. The original night response stays intact.
	const float SunWeight = FMath::SmoothStep(0.f, 1.f, DayLight);
	const float HighCvar = CVarMeterHigh.GetValueOnGameThread();
	PS.AutoExposureHighPercent = HighCvar > 0.f ? FMath::Clamp(HighCvar, MeterLowPercent + 1.f, 100.f) : FMath::Lerp(MeterHighPercent, DayMeterHigh, SunWeight);
	// Weighted to the middle of the view: what you look at, as the eye does.
	if (UTexture2D* Mask = MeterMask())
	{
		PS.bOverride_AutoExposureMeterMask = true;
		PS.AutoExposureMeterMask = Mask;
	}
	// How bright the scene looks: one bias, one curve by the scene's EV100.
	PS.bOverride_AutoExposureBias = true;
	PS.AutoExposureBias = ExposureBias + CVarExposureTrim.GetValueOnGameThread();
	if (!ExposureCurve)
	{
		ExposureCurve = NewObject<UCurveFloat>(this, TEXT("DIExposureCurve"), RF_Transient);
		for (const FVector2f& K : ExposureCurveKeys) ExposureCurve->FloatCurve.AddKey(K.X, K.Y);
	}
	PS.bOverride_AutoExposureBiasCurve = true;
	PS.AutoExposureBiasCurve = ExposureCurve;
	// The eye's adjustment: quick toward the bright, slower toward the dark (stops a second), easing into its last
	// AdaptEaseStops (Unreal's exponential transition) so it never steps or overshoots.
	PS.bOverride_AutoExposureSpeedUp = PS.bOverride_AutoExposureSpeedDown = true;
	PS.AutoExposureSpeedUp = FMath::Clamp(AdaptToBright, 0.05f, 20.f);
	PS.AutoExposureSpeedDown = FMath::Clamp(AdaptToDark, 0.05f, 20.f);
	static IConsoleVariable* Ease = IConsoleManager::Get().FindConsoleVariable(TEXT("r.EyeAdaptation.ExponentialTransitionDistance"));
	if (Ease && !FMath::IsNearlyEqual(Ease->GetFloat(), AdaptEaseStops)) Ease->Set(AdaptEaseStops, ECVF_SetByGameSetting);
	// Local exposure: the eye's range in one frame, shared by every camera.
	const float HiCvar = CVarLocalHighlight.GetValueOnGameThread(), ShCvar = CVarLocalShadow.GetValueOnGameThread();
	PS.bOverride_LocalExposureHighlightContrastScale = PS.bOverride_LocalExposureShadowContrastScale = true;
	PS.LocalExposureHighlightContrastScale = HiCvar >= 0.f ? FMath::Min(HiCvar, 1.f) : FMath::Lerp(LocalHighlight, DayHighlight, SunWeight);
	// [one picture, 19 Dec] In the dark the eye spans a wider range in one look (rods and cones both at work): the
	// land past the headlamps' beam on a moonless night was all 0/0/0 while the beam set the exposure ("it must
	// not be pitch black", whatever the moon). As the light budget's open-ground light falls from 1 lux (deep
	// dusk) to the night floor, the shadow contrast eases to local_shadow_night, lifting what lies outside a lamp.
	const float NightEye = Budget.GlobalLux > 0.0 ? float(1.0 - FMath::SmoothStep(-2.0, 0.0, FMath::LogX(10.0, FMath::Max(Budget.GlobalLux, 1e-6)))) : 0.f;
	PS.LocalExposureShadowContrastScale = ShCvar >= 0.f ? FMath::Min(ShCvar, 1.f) : FMath::Lerp(FMath::Lerp(LocalShadow, DayShadow, SunWeight), FMath::Min(LocalShadowNight, LocalShadow), NightEye);
	PS.bOverride_LocalExposureDetailStrength = true;
	PS.LocalExposureDetailStrength = LocalDetail;
	PS.bOverride_LocalExposureBlurredLuminanceBlend = true;
	PS.LocalExposureBlurredLuminanceBlend = LocalBlurBlend;
	PS.bOverride_LocalExposureBlurredLuminanceKernelSizePercent = true;
	PS.LocalExposureBlurredLuminanceKernelSizePercent = LocalKernelPercent;
	// White: by day Unreal's own 6,500 K; by night the eye takes the light it has for white (the shed's 4,300 K
	// lamps, 3,200 K headlamps read near white), eased by the day's light.
	PS.bOverride_WhiteTemp = true;
	const float WhiteCvar = CVarNightWhite.GetValueOnGameThread();
	// [L4+ one picture] By day the eye takes the light that is actually there for white: the light budget's mean
	// colour (sun beam + sky + base, Sim/Weather/LightBudget WhiteK), white_adapt of the way from Unreal's 6,500 K.
	// A low winter sun's red beam under a blue sky (the 0.20.1 lilac overcast) then reads as the eye sees it,
	// near neutral, and a clear noon stays a touch warm. (Was a fixed 6,500 K by day, so the picture took the
	// colour of every mix of lights the engine made.)
	const float BudgetK = Budget.WhiteK > 1000.0 ? float(Budget.WhiteK) : 6500.f;
	const float DayWhiteK = FMath::Clamp(FMath::Lerp(6500.f, BudgetK, WhiteAdapt), 4000.f, 9500.f);
	PS.WhiteTemp = FMath::Lerp(WhiteCvar > 0.f ? FMath::Clamp(WhiteCvar, 1500.f, 12000.f) : NightWhiteK, DayWhiteK, FMath::Clamp(DayLight, 0.f, 1.f));
	// And its tint: lilac lies off the Planckian line (magenta, Duv < 0), which a temperature alone can't take out.
	// Unreal's WhiteTint moves white along the isotherm by 0.05 uv per unit, so Duv / 0.05 x white_tint_sign
	// (the sign checked on screen against the grey card in the reference moments), by day only.
	PS.bOverride_WhiteTint = true;
	// (19 Dec sweep: at a storm dusk the budget's Duv took the tint to +0.30 and the sky went purple, the hills pink. A
	// tint is the eye's small correction of an overcast's cast, not a re-colouring: at most white_tint_max, and only
	// with the sun well up (dusk light is truly warm-pink and the eye keeps that).)
	const float TintGate = float(FMath::SmoothStep(3.0, 10.0, (double)SunElevationNow));
	PS.WhiteTint = FMath::Clamp(float(Budget.WhiteDuv / 0.05) * WhiteAdapt * WhiteTintSign * TintGate, -WhiteTintMax, WhiteTintMax);
}

UTexture2D* ADISky::MeterMask()
{
	// The meter's weights: MeterCentre of the weight in a soft middle spot (about a third of the view across), the
	// rest even over the frame.
	if (MeterMaskTex || MeterCentre <= 0.f) return MeterMaskTex;
	constexpr int32 N = 64;
	MeterMaskTex = UTexture2D::CreateTransient(N, N, PF_B8G8R8A8, TEXT("DIMeterMask"));
	if (!MeterMaskTex) return nullptr;
	MeterMaskTex->SRGB = false;
	MeterMaskTex->Filter = TF_Bilinear;
	FTexture2DMipMap& Mip = MeterMaskTex->GetPlatformData()->Mips[0];
	FColor* Px = static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
	for (int32 Y = 0; Y < N; ++Y)
		for (int32 X = 0; X < N; ++X)
		{
			const float U = (X + 0.5f) / N - 0.5f, V = (Y + 0.5f) / N - 0.5f;
			const float R2 = (U * U + V * V) / (0.18f * 0.18f);
			const float W = (1.f - MeterCentre) + MeterCentre * FMath::Exp(-R2);
			const uint8 B = (uint8)FMath::Clamp(FMath::RoundToInt(W * 255.f), 1, 255);
			Px[Y * N + X] = FColor(B, B, B, 255);
		}
	Mip.BulkData.Unlock();
	MeterMaskTex->UpdateResource();
	return MeterMaskTex;
}

bool ADISky::CameraGeo(FVector& Cam, double& Lat, double& Lon) const
{
	const UWorld* W = GetWorld();
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager) return false;
	Cam = PC->PlayerCameraManager->GetCameraLocation();
	double Asl = 0.0;
	GeoAt(Cam, Lat, Lon, Asl);
	return true;
}

// --- The weather map on the clouds ---------------------------------------------------------------------------

void ADISky::TickWeatherMap()
{
	UWorld* W = GetWorld();
	if (!W || !SkyMpc || !bApplied) return;
	FVector Cam = FVector::ZeroVector;
	double Lat = 0.0, Lon = 0.0;
	const TorqueSky::MapGrids G = Grids();
	const bool bWant = CloudsDrawn() && G.Any() && Looks.MapGain > 0.0 && CameraGeo(Cam, Lat, Lon);
	if (!bWant)
	{
		if (MapOnApplied != 0.0f) SetSkyMpc(TEXT("MapOn"), 0.0f);
		MapOnApplied = 0.0f;
		return;
	}
	// The cloud wears an instance of its material, with the map on it.
	UVolumetricCloudComponent* Cloud = CloudPtr.Get();
	if (!CloudMid && Cloud && !bMapTried)
	{
		bMapTried = true;
		UMaterialInterface* Mat = Cast<UMaterialInterface>(ReadObjectProperty(Cloud, TEXT("Material")));
		bool bHasMap = false;
		if (Mat)
		{
			TArray<FMaterialParameterInfo> Infos;
			TArray<FGuid> Ids;
			Mat->GetAllTextureParameterInfo(Infos, Ids);
			for (const FMaterialParameterInfo& Info : Infos) bHasMap |= Info.Name == FName(TEXT("WeatherMap"));
		}
		if (bHasMap)
		{
			// (its outer is the cloud itself: it lives as long as the cloud wears it, whatever becomes of this sky)
			CloudMid = UMaterialInstanceDynamic::Create(Mat, Cloud);
			const int32 Px = FMath::Clamp((int32)Looks.MapPx, 8, 256);
			MapTex = UTexture2D::CreateTransient(Px, Px, PF_B8G8R8A8);
			if (CloudMid && MapTex)
			{
				MapTex->SRGB = false;
				MapTex->Filter = TF_Bilinear;
				MapTex->AddressX = TA_Clamp;
				MapTex->AddressY = TA_Clamp;
				MapTex->NeverStream = true;
				MapTex->UpdateResource();
				CloudMid->SetTextureParameterValue(FName(TEXT("WeatherMap")), MapTex);
				if (FObjectPropertyBase* Prop = CastField<FObjectPropertyBase>(Cloud->GetClass()->FindPropertyByName(FName(TEXT("Material")))))
				{
					Prop->SetObjectPropertyValue_InContainer(Cloud, CloudMid);
					Cloud->MarkRenderStateDirty();
				}
				UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] sky: weather map on the clouds (%d x %d over %.0f km)"), Px, Px, Looks.MapSizeM / 1000.0);
			}
			else
				CloudMid = nullptr;
		}
		else
		{
			UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] sky: the cloud material has no weather map: one cover everywhere"));
		}
	}
	if (!CloudMid || !MapTex) return;
	// Painted again every so often or after the camera has moved, round a centre on whole texels of a grid
	// fixed to the ground; then eased from what was shown to the new painting over the next repaint's time.
	const double Now = W->GetTimeSeconds();
	const double TexelCm = FMath::Max(Looks.MapSizeM, 1000.0) * 100.0 / FMath::Max((double)MapTex->GetSizeX(), 1.0);
	if (bMapCentrePending)
	{
		MapCentreShown = MapCentre;
		bMapCentrePending = false;
	}
	if (Now - MapPaintedAt > Looks.MapRepaintS || FVector::Dist2D(Cam, MapCentre) > Looks.MapMoveM * 100.0)
	{
		const FVector Centre(FMath::RoundToDouble(Cam.X / TexelCm) * TexelCm, FMath::RoundToDouble(Cam.Y / TexelCm) * TexelCm, Cam.Z);
		double CLat = Lat, CLon = Lon, CAsl = 0.0;
		GeoAt(Centre, CLat, CLon, CAsl);
		// (Dead Iron's painter: the same map as TorqueSky::PaintWeatherMap, whose GridAt walked the whole
		// grid for its wind at every texel: a 1.9 s frame every repaint with the weather field's grids.)
		TorqueSky::WeatherMap M = DIWeatherMap::Paint(G, CLat, CLon, Looks);
		if (M.Valid() && M.Px == MapTex->GetSizeX())
		{
			// [L4] The map's cloud as drawn (the cover_shown curve the camera's own Cover goes through), so a
			// shower's closed cloud far off draws as closed as one overhead: the material adds how a place
			// differs from here, and both now speak the same cover.
			for (size_t I = 0; I + 3 < M.Bgra.size(); I += 4)
			{
				M.Bgra[I + 1] = (unsigned char)FMath::RoundToInt(255.0 * FMath::Clamp(Looks.CoverShown.At(M.Bgra[I + 1] / 255.0), 0.0, 1.0));
				M.Bgra[I + 2] = (unsigned char)FMath::RoundToInt(255.0 * FMath::Clamp(Looks.CoverShown.At(M.Bgra[I + 2] / 255.0), 0.0, 1.0));
			}
			// [L4] Only the showers heap up into towers (not every closed patch of a showery day's cloud).
			DIWeatherMap::TowersOnlyWhereItRains(M.Bgra, M.Px, 0.3, Looks.MapRainMm);
			M.HereLow = FMath::Clamp(Looks.CoverShown.At(M.HereLow), 0.0, 1.0);
			M.HereMid = FMath::Clamp(Looks.CoverShown.At(M.HereMid), 0.0, 1.0);
			MapPaintedAt = Now;
			const bool bFirst = MapShown.size() != M.Bgra.size();
			MapFrom = bFirst ? M.Bgra : MapShown;
			if (!bFirst && Centre != MapCentre)
				TorqueSky::ShiftWeatherMap(MapFrom, M.Px, FMath::RoundToInt((Centre.X - MapCentre.X) / TexelCm), FMath::RoundToInt((Centre.Y - MapCentre.Y) / TexelCm));
			MapTo = M.Bgra;
			const double K = bFirst ? 1.0 : FMath::Clamp((Now - MapBlendAt) / FMath::Max(Looks.MapRepaintS, 1.0), 0.0, 1.0);
			MapHereFrom[0] = bFirst ? M.HereLow : FMath::Lerp(MapHereFrom[0], MapHereTo[0], K);
			MapHereFrom[1] = bFirst ? M.HereMid : FMath::Lerp(MapHereFrom[1], MapHereTo[1], K);
			MapHereTo[0] = M.HereLow;
			MapHereTo[1] = M.HereMid;
			MapBlendAt = Now;
			MapUploadAt = -1000.0;
			if (Centre != MapCentre)
			{
				MapCentre = Centre;
				bMapCentrePending = !bFirst;
				if (bFirst) MapCentreShown = Centre;
			}
			SetSkyMpc(TEXT("MapSize"), (float)M.SizeM);
		}
	}
	// The easing, a few times a second (a small texture: cheap).
	if (MapTo.size() > 0 && (Now - MapUploadAt > 0.2 || bMapCentrePending))
	{
		MapUploadAt = Now;
		const double K = FMath::Clamp((Now - MapBlendAt) / FMath::Max(Looks.MapRepaintS, 1.0), 0.0, 1.0);
		TorqueSky::BlendWeatherMap(MapFrom, MapTo, K, MapShown);
		const int32 Px = MapTex->GetSizeX();
		if ((int32)MapShown.size() == Px * Px * 4)
		{
			const int32 Bytes = Px * Px * 4;
			uint8* Data = new uint8[Bytes];
			FMemory::Memcpy(Data, MapShown.data(), Bytes);
			FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, Px, Px);
			MapTex->UpdateTextureRegions(0, 1, Region, (uint32)(Px * 4), 4, Data,
				[](uint8* Src, const FUpdateTextureRegion2D* Regions) { delete[] Src; delete Regions; });
		}
		SetSkyMpc(TEXT("MapHereLow"), (float)FMath::Lerp(MapHereFrom[0], MapHereTo[0], K));
		SetSkyMpc(TEXT("MapHereMid"), (float)FMath::Lerp(MapHereFrom[1], MapHereTo[1], K));
	}
	SetSkyMpc(TEXT("MapX"), (float)((Cam.X - MapCentreShown.X) / 100.0));
	SetSkyMpc(TEXT("MapY"), (float)((Cam.Y - MapCentreShown.Y) / 100.0));
	const float On = (float)FMath::Clamp(Looks.MapGain, 0.0, 2.0);
	if (On != MapOnApplied) SetSkyMpc(TEXT("MapOn"), On);
	MapOnApplied = On;
}

// --- Rain shafts under the far showers ------------------------------------------------------------------

void ADISky::TickRainShafts(float DeltaSeconds)
{
	UWorld* W = GetWorld();
	if (!W || Shafts.Num() == 0 || !bApplied) return;
	// (-DINoRainShafts: none drawn, to tell a shaft from a cloud's shadow in a test's pictures)
	static const bool bNoShafts = FParse::Param(FCommandLine::Get(), TEXT("DINoRainShafts"));
	if (bNoShafts)
	{
		for (FShaftSlot& Slot : Shafts)
			if (Slot.Mesh) Slot.Mesh->SetVisibility(false);
		return;
	}
	FVector Cam = FVector::ZeroVector;
	double Lat = 0.0, Lon = 0.0;
	if (!CameraGeo(Cam, Lat, Lon)) return;
	const double Now = W->GetTimeSeconds();
	// Where they stand, every few seconds.
	if (Now - ShaftsFoundAt > 4.0)
	{
		ShaftsFoundAt = Now;
		const TorqueSky::MapGrids G = Grids();
		const bool bOn = CloudsDrawn() && G.Any() && Last.Low.Cover > 0.02;
		std::vector<TorqueSky::RainShaft> Found;
		std::vector<float> FoundTau;   // (each one's cloud: a thundery shower's is deeper, its curtain darker)
		const ADIWeather* Wx = Weather();
		if (bOn && Wx && Wx->FieldNear().Valid())
		{
			// [L4] A shaft under each shower of the field (they are the clouds drawn), carried with it.
			const double CamE = Cam.X / 100.0, CamN = -Cam.Y / 100.0;
			for (const FShowerCell& C : Wx->ShowersNow())
			{
				if (C.Rain < Looks.ShaftRainMm) continue;
				const double E = C.East - CamE, N = C.North - CamN;
				const double Dist = FMath::Sqrt(E * E + N * N);
				if (Dist < Looks.ShaftNearestM + C.RadiusM * 0.5 || Dist > Looks.ShaftFarthestM) continue;
				TorqueSky::RainShaft R;
				R.East = E;
				R.North = N;
				R.Strength = FMath::Lerp(0.35, 1.0, FMath::SmoothStep(0.0, 1.0, (C.Rain - Looks.ShaftRainMm) / FMath::Max(Looks.ShaftFullMm - Looks.ShaftRainMm, 0.1)));
				R.RadiusM = C.RadiusM * Wx->GetField().Looks().CellCoreShare * Wx->GetField().Looks().CellRainShare;   // (the rain's own width, under the middle of the cloud)
				R.White = FMath::Max(TorqueStorm::Snowy(WeatherNow), C.bStorm ? 0.15 : 0.0);   // (snow's white curtains; hail in the storms')
				Found.push_back(R);
				FoundTau.push_back(C.bStorm ? 80.f * 1.8f : 80.f);
			}
			// (sorted strongest first, each keeping its own cloud's depth)
			std::vector<size_t> Order(Found.size());
			for (size_t I = 0; I < Order.size(); ++I) Order[I] = I;
			std::sort(Order.begin(), Order.end(), [&Found](size_t A, size_t B) { return Found[A].Strength > Found[B].Strength; });
			if (Order.size() > static_cast<size_t>(Looks.ShaftMost)) Order.resize(static_cast<size_t>(Looks.ShaftMost));
			std::vector<TorqueSky::RainShaft> Kept;
			std::vector<float> KeptTau;
			for (size_t I : Order) { Kept.push_back(Found[I]); KeptTau.push_back(FoundTau[I]); }
			Found.swap(Kept);
			FoundTau.swap(KeptTau);
		}
		else if (bOn)
		{
			Found = TorqueSky::FindRainShafts(G, Lat, Lon, Looks);
			FoundTau.assign(Found.size(), 80.f);
		}
		for (FShaftSlot& Slot : Shafts) Slot.bSeen = false;
		const double Ground = GroundAslNow - 300.0;   // (down into the glens round about; it fades into the land)
		const double TopZ = Last.Low.BaseAsl * 100.0 + 20000.0;   // (up into the base)
		const double BottomZ = Ground * 100.0;
		for (size_t K = 0; K < Found.size(); ++K)
		{
			const TorqueSky::RainShaft& R = Found[K];
			// (the same shower keeps its shaft: matched by where it stands, within a cell)
			const FVector At(Cam.X + R.East * 100.0, Cam.Y - R.North * 100.0, 0.0);
			FShaftSlot* Use = nullptr;
			for (FShaftSlot& Slot : Shafts)
				if (!Slot.bSeen && Slot.Want > 0.0f && FVector::Dist2D(Slot.At, At) < Looks.ShaftSpacingM * 50.0) { Use = &Slot; break; }
			if (!Use)
				for (FShaftSlot& Slot : Shafts)
					if (!Slot.bSeen && Slot.Now < 0.01f) { Use = &Slot; break; }
			if (!Use) continue;
			Use->bSeen = true;
			Use->At = FVector(At.X, At.Y, 0.5 * (TopZ + BottomZ));
			Use->Scale = FVector(R.RadiusM * 2.0, R.RadiusM * 2.0, FMath::Max(TopZ - BottomZ, 10000.0) / 100.0);
			Use->Want = (float)(R.Strength * Looks.ShaftOpacity);
			Use->White = (float)R.White;
			Use->Tau = K < FoundTau.size() ? FoundTau[K] : 80.f;
		}
		for (FShaftSlot& Slot : Shafts)
			if (!Slot.bSeen) Slot.Want = 0.0f;
	}
	// Faded in and out over some seconds, never popping.
	for (FShaftSlot& Slot : Shafts)
	{
		UStaticMeshComponent* M = Slot.Mesh.Get();
		if (!M) continue;
		Slot.Now = FMath::FInterpConstantTo(Slot.Now, Slot.Want, DeltaSeconds, 0.08f);
		const bool bShow = Slot.Now > 0.002f;
		if (M->IsVisible() != bShow) M->SetVisibility(bShow);
		if (!bShow) continue;
		if (!Slot.Mid) Slot.Mid = M->CreateAndSetMaterialInstanceDynamic(0);
		if (Slot.Mid)
		{
			Slot.Mid->SetScalarParameterValue(FName(TEXT("Strength")), Slot.Now);
			Slot.Mid->SetScalarParameterValue(FName(TEXT("White")), Slot.White);
			// [L4+ one picture] Its light: what comes through its own cloud from the budget's sun and sky (lux,
			// colour mixed white), not the clear-air sun the atmosphere gives (a pink dusk shaft under a black storm).
			const DILight::FRgb E = DILight::UnderShowerLux(Budget, Slot.Tau);
			Slot.Mid->SetVectorParameterValue(FName(TEXT("Light")), FLinearColor((float)E.R, (float)E.G, (float)E.B, 1.f));
		}
		M->SetWorldLocationAndRotation(Slot.At, FRotator::ZeroRotator);
		M->SetWorldScale3D(Slot.Scale);
	}
}

int32 ADISky::ShaftsShown() const
{
	int32 N = 0;
	for (const FShaftSlot& Slot : Shafts) N += Slot.Now > 0.002f ? 1 : 0;
	return N;
}

// --- The night --------------------------------------------------------------------------------------------

void ADISky::SetSkyClock(double UnixSeconds, double LatDeg, double LonDeg)
{
	bSkyClock = true;
	SkyUnix = UnixSeconds;
	SkyLat = LatDeg;
	SkyLon = LonDeg;
	MoonNow = TorqueNight::MoonAt(UnixSeconds, LatDeg, LonDeg);
	double SunE = 0.0, SunB = 0.0;
	TorqueNight::HorizonOf(MoonNow.SunRaDeg, MoonNow.SunDecDeg, UnixSeconds, LatDeg, LonDeg, SunE, SunB);
	auto Enu = [](double Elev, double Bear) {
		const double E = FMath::DegreesToRadians(Elev), B = FMath::DegreesToRadians(Bear);
		return FVector(FMath::Cos(E) * FMath::Sin(B), FMath::Cos(E) * FMath::Cos(B), FMath::Sin(E));
	};
	if (!SkyMpc) return;
	const FVector SunEnu = Enu(SunE, SunB);
	const FVector MoonEnu = Enu(MoonNow.Elevation, MoonNow.Bearing);
	SetSkyMpc(TEXT("Lst"), (float)TorqueNight::SiderealDeg(UnixSeconds, LonDeg));
	SetSkyMpc(TEXT("Lat"), (float)LatDeg);
	SetSkyMpc(TEXT("MoonE"), (float)MoonEnu.X);
	SetSkyMpc(TEXT("MoonN"), (float)MoonEnu.Y);
	SetSkyMpc(TEXT("MoonU"), (float)MoonEnu.Z);
	SetSkyMpc(TEXT("SunE"), (float)SunEnu.X);
	SetSkyMpc(TEXT("SunN"), (float)SunEnu.Y);
	SetSkyMpc(TEXT("SunU"), (float)SunEnu.Z);
}

bool ADISky::MoonLightsNow(double SunElevation, double& MoonElevation, double& MoonBearing) const
{
	MoonElevation = MoonNow.Elevation;
	MoonBearing = MoonNow.Bearing;
	return bSkyClock && SunElevation < Looks.MoonTakesOverDeg && MoonNow.Elevation > 0.5;
}

bool ADISky::NightLightNow(double SunElevation, double& Elevation, double& Bearing) const
{
	if (MoonLightsNow(SunElevation, Elevation, Bearing)) return true;
	if (!bSkyClock || SunElevation >= Looks.MoonTakesOverDeg || NightFloorLux <= 0.f) return false;
	// (18 Dec, the person: "Whatever the state of the moon it must not be pitch black".) No moon: the light of
	// the stars, the airglow and the towns' glow on the cloud comes from the whole sky, so the floor's light is
	// high up (and its shadows faint and soft), not from a point low on the horizon.
	Elevation = NightFloorDeg;
	Bearing = 180.0;
	return true;
}

void ADISky::TickStarDome()
{
	UWorld* W = GetWorld();
	UStaticMeshComponent* Dome = StarDome.Get();
	if (!W || !Dome || !SkyMpc || !bApplied) return;
	// Shown at night, and by day while the moon is up (its disc in the blue).
	const bool bShow = bSkyClock && StarsSeen > 0.001f && (Last.Stars > 0.001 || Last.Glow > 0.001 || (Last.MoonDisc > 0.0 && MoonNow.Elevation > -1.0)
		|| Last.Aurora > 0.001 || Last.Noctilucent > 0.001);
	if (Dome->IsVisible() != bShow) Dome->SetVisibility(bShow);
	if (!bShow) return;
	// [L4+ one picture, 19 Dec] the weather map in its own instance, so stars hide behind the cloud drawn
	// where the eye looks, not only behind the cover overhead (the lighting sweep: stars through a storm at dusk)
	if (!StarMid && MapTex)
	{
		if (UMaterialInterface* M = Dome->GetMaterial(0))
		{
			StarMid = UMaterialInstanceDynamic::Create(M, Dome);
			if (StarMid)
			{
				StarMid->SetTextureParameterValue(FName(TEXT("WeatherMap")), MapTex);
				Dome->SetMaterial(0, StarMid);
			}
		}
	}
	const APlayerController* PC = W->GetFirstPlayerController();
	if (PC && PC->PlayerCameraManager) Dome->SetWorldLocation(PC->PlayerCameraManager->GetCameraLocation());
}

void ADISky::TickRainbow()
{
	UWorld* W = GetWorld();
	UStaticMeshComponent* Bow = Rainbow.Get();
	if (!W || !Bow || !SkyMpc || !bApplied) return;
	const float Strength = (float)(Last.Rainbow * Looks.RainbowOpacity);
	const bool bShow = Strength > 0.005f || Last.Fogbow > 0.005 || Last.Glory > 0.005;   // (the same sphere draws them)
	if (Bow->IsVisible() != bShow) Bow->SetVisibility(bShow);
	if (FMath::Abs(Strength - RainbowApplied) > 0.002f || (Strength > 0.005f) != (RainbowApplied > 0.005f))
	{
		SetSkyMpc(TEXT("Rainbow"), Strength);
		RainbowApplied = Strength;
	}
	if (!bShow) return;
	const APlayerController* PC = W->GetFirstPlayerController();
	if (PC && PC->PlayerCameraManager) Bow->SetWorldLocation(PC->PlayerCameraManager->GetCameraLocation());
}

void ADISky::TickHighSheet()
{
	UWorld* W = GetWorld();
	UStaticMeshComponent* Sheet = HighSheet.Get();
	if (!W || !Sheet || !bApplied) return;
	// Hidden on a sky without high cloud, or where there is no MPC_Sky to draw it by.
	const bool bShow = SkyMpc && Last.HighShown > 0.005;
	if (Sheet->IsVisible() != bShow) Sheet->SetVisibility(bShow);
	if (!bShow) return;
	const APlayerController* PC = W->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager) return;
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	// Over the camera, at the high cloud's height above the sea (UE Z 0 is Ordnance Datum).
	const FVector At(Cam.X, Cam.Y, Last.High.BaseAsl * 100.0);
	if (FVector::DistSquared(At, Sheet->GetComponentLocation()) > 100.0 * 100.0) Sheet->SetWorldLocation(At);
}

// --- Valley mist ----------------------------------------------------------------------------------------------

void ADISky::TickMist()
{
	UWorld* W = GetWorld();
	if (!W || !bApplied) return;
	const APlayerController* PC = W->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager) return;
	// How much: the valley mist, or fog lying with a top (thicker); none, and the pool hides.
	const bool bFogTop = Last.FogTopAsl >= 0.0;
	const float Amount = (float)FMath::Max(Last.Mist, bFogTop ? 1.0 : 0.0);
	const double TopAsl = bFogTop ? FMath::Max(Last.FogTopAsl, Last.MistTopAsl) : Last.MistTopAsl;
	if (Amount < 0.02f && MistApplied <= 0.0f) return;
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	const double Now = W->GetTimeSeconds();
	if (MistPool.Num() == 0)
	{
		UClass* FogClass = FindObject<UClass>(nullptr, TEXT("/Script/Engine.LocalFogVolume"));
		if (!FogClass)
		{
			MistApplied = 0.0f;
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] sky: no Local Fog Volume in this engine: no valley mist"));
			return;
		}
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		P.ObjectFlags |= RF_Transient;
		for (int32 I = 0; I < 12; ++I)
			if (AActor* A = W->SpawnActor<AActor>(FogClass, FTransform(FVector(0.0, 0.0, -1e7)), P))
			{
				A->SetActorHiddenInGame(true);
				MistPool.Add(A);
			}
		// The volume's own size at scale 1 (its sphere's radius, cm), to scale it to the hollows.
		if (MistPool.Num() > 0 && MistPool[0].IsValid())
		{
			FVector Origin, Extent;
			MistPool[0]->GetActorBounds(false, Origin, Extent, true);
			MistBaseRadius = FMath::Max(Extent.X, 1.0);
		}
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] sky: valley mist pool of %d (radius %.0f cm at scale 1)"), MistPool.Num(), MistBaseRadius);
	}
	// Re-laid when the camera has moved 1.5 km, or every minute.
	const bool bPlace = FVector::Dist2D(Cam, MistPlacedAt) > 150000.0 || Now - MistPlacedTime > 60.0;
	const double TopZ = TopAsl * 100.0;
	if (bPlace && Amount >= 0.02f)
	{
		MistPlacedAt = Cam;
		MistPlacedTime = Now;
		// The ground on a 13 x 13 lattice 400 m apart round the camera; hollows are points below the fog's
		// (or mist's) top, the lowest first, no two within 700 m.
		struct FSpot { FVector At; double Below; };
		TArray<FSpot> Spots;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIMist), false);
		if (APawn* Pawn = PC->GetPawn()) Q.AddIgnoredActor(Pawn);
		for (int32 X = -6; X <= 6; ++X)
			for (int32 Y = -6; Y <= 6; ++Y)
			{
				const FVector From(Cam.X + X * 40000.0, Cam.Y + Y * 40000.0, Cam.Z + 300000.0);
				FHitResult Hit;
				if (!W->LineTraceSingleByChannel(Hit, From, From - FVector(0.0, 0.0, 800000.0), ECC_Visibility, Q)) continue;
				const double Below = TopZ - Hit.ImpactPoint.Z;
				if (Below > 300.0) Spots.Add({Hit.ImpactPoint, Below});
			}
		Spots.Sort([](const FSpot& A, const FSpot& B) { return A.Below > B.Below; });
		TArray<FVector> Chosen;
		for (const FSpot& Spot : Spots)
		{
			if (Chosen.Num() >= MistPool.Num()) break;
			bool bNear = false;
			for (const FVector& C : Chosen) bNear = bNear || FVector::Dist2D(C, Spot.At) < 70000.0;
			if (!bNear) Chosen.Add(Spot.At);
		}
		const double Radius = 45000.0;   // each a lens of mist 900 m across
		for (int32 I = 0; I < MistPool.Num(); ++I)
		{
			AActor* A = MistPool[I].Get();
			if (!A) continue;
			if (I >= Chosen.Num())
			{
				A->SetActorHiddenInGame(true);
				continue;
			}
			// Centred on the ground, its top at the fog's top: a flattened lens, half of it below ground.
			const double Depth = FMath::Max(TopZ - Chosen[I].Z, 500.0);
			const double Base = FMath::Max(MistBaseRadius, 1.0);
			A->SetActorLocation(Chosen[I]);
			A->SetActorScale3D(FVector(Radius / Base, Radius / Base, Depth / Base));
			A->SetActorHiddenInGame(false);
		}
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] sky: valley mist %.2f%s, top %.0f m: %d hollows"), Amount, bFogTop ? TEXT(" (fog lying with a top)") : TEXT(""), TopAsl, Chosen.Num());
	}
	// How thick (the engine's radial fog, by name: mist_extinction in sky_looks.json).
	const float Thick = Amount < 0.02f ? 0.0f : Amount * (float)Looks.MistExtinction * (bFogTop ? 3.0f : 1.0f);
	if (FMath::Abs(Thick - MistApplied) > 0.005f)
	{
		MistApplied = Thick;
		for (const TWeakObjectPtr<AActor>& Ptr : MistPool)
			if (AActor* A = Ptr.Get())
			{
				if (Thick <= 0.0f) A->SetActorHiddenInGame(true);
				if (UActorComponent* C = A->GetRootComponent())
				{
					SetFloatProperty(C, TEXT("RadialFogExtinction"), Thick);
					SetFloatProperty(C, TEXT("HeightFogExtinction"), 0.0f);
					C->MarkRenderStateDirty();
				}
			}
	}
}

// --- Lightning and thunder, meteors -----------------------------------------------------------------------

double ADISky::StormClock() const
{
	// The server's seconds: every machine sees the same flash at the same moment.
	if (const ADIWeather* Wx = Weather()) return Wx->ServerSeconds();
	const UWorld* W = GetWorld();
	return W ? W->GetTimeSeconds() : 0.0;
}

bool ADISky::IsFlashVisible() const { return FlashLight && FlashLight->IsVisible(); }

void ADISky::TickLightning(float DeltaSeconds)
{
	UWorld* W = GetWorld();
	if (!W || !bApplied) return;
	// (-DINoLightning: no flashes, bolts or thunder, so a reference picture of a storm is the same every run;
	// the storm's cloud, rain and light are untouched)
	static const bool bNoLightning = FParse::Param(FCommandLine::Get(), TEXT("DINoLightning"));
	if (bNoLightning)
	{
		SetSkyMpc(TEXT("Flash"), 0.f);
		return;
	}
	FVector Cam = FVector::ZeroVector;
	double Lat = 0.0, Lon = 0.0;
	if (!CameraGeo(Cam, Lat, Lon)) return;
	const double Clock = StormClock();
	const double Now = W->GetTimeSeconds();
	// The storm cells round about, every few seconds.
	if (Now - CellsFoundAt > 5.0)
	{
		CellsFoundAt = Now;
		const size_t Before = StormCellsNow.size();
		const TorqueSky::MapGrids G = Grids();
		// (the fast grids: TorqueStorm::StormCells walked each grid's wind ~140 times here, ~60 ms every 5 s)
		StormCellsNow = G.Any() ? DIWeatherMap::StormCells(G, WeatherNow, Lat, Lon, Looks) : std::vector<TorqueStorm::Cell>();
		if ((Before == 0) != StormCellsNow.empty())
		{
			UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] sky: %d thundery storm cells within %.0f km"), int32(StormCellsNow.size()), Looks.StormFarthestM / 1000.0);
		}
	}
	// (joining, or after a hitch: carry on from now, no burst of flashes all at once)
	if (StrikeClock < 0.0 || Clock < StrikeClock || Clock - StrikeClock > 2.0) StrikeClock = Clock;
	const float Scale = LumScale();   // (Q2: the glows' nits as tuned under the old sun and camera)
	if (!StormCellsNow.empty())
		for (const TorqueStorm::Strike& St : TorqueStorm::StrikesBetween(StormCellsNow, StrikeClock, Clock, Looks))
		{
			double E = 0.0, N = 0.0;
			TorqueWeather::MetresBetween(Lat, Lon, St.Lat, St.Lon, E, N);
			FFlash F;
			F.S = St;
			F.Where = FVector(Cam.X + E * 100.0, Cam.Y - N * 100.0, St.BaseAsl * 100.0);
			const double Up = St.BaseAsl - Cam.Z / 100.0;
			F.Dist = FMath::Sqrt(E * E + N * N + Up * Up);
			// A full storm spans ~140 cells. Distant flashes lose contrast through rain
			// before reaching the viewer. Keep the same strike for the cloud, land,
			// fork and delayed thunder, independent of frame rate and iteration order.
			const double Transmission = FMath::Exp(-FMath::Square(F.Dist / 10000.0));
			if (Transmission * St.Power < 0.15) continue;
			F.S.Power *= Transmission;
			if (Flashes.Num() < 8) Flashes.Add(F);
			++FlashCount;
			// Its thunder, on its way at the speed of sound (a flash in the cloud rumbles softer).
			const float Loud = (float)(TorqueStorm::ThunderLoudness(F.Dist, St.Power, Looks) * (St.bGround ? 1.0 : 0.7));
			if (Loud > 0.02f && ThunderDue.Num() < 12)
			{
				FThunderDue Due;
				Due.At = St.At + TorqueStorm::ThunderDelay(F.Dist, Looks);
				Due.Dist = F.Dist;
				Due.Loud = Loud;
				Due.Seed = St.Seed;
				ThunderDue.Add(Due);
			}
			// A fork to the ground near enough to see: one of the bolts stood up there.
			if (St.bGround && FMath::Sqrt(E * E + N * N) < Looks.BoltFarthestM)
				for (FBoltSlot& Slot : Bolts)
					if (!Slot.bOn && Slot.Mesh)
					{
						Slot.bOn = true;
						Slot.S = F.S;
						Slot.Top = F.Where;
						Slot.Ground = FVector(F.Where.X, F.Where.Y, (GroundAslNow - 80.0) * 100.0);
						break;
					}
		}
	StrikeClock = Clock;
	// The light now: the cloud lit round the brightest flash, and the land by the nearest bright one.
	double Glow = 0.0, Land = 0.0;
	const FFlash* GlowAt = nullptr;
	const FFlash* LandAt = nullptr;
	for (const FFlash& F : Flashes)
	{
		const double B = TorqueStorm::FlashAt(F.S, Clock - F.S.At) * F.S.Power;
		if (B > Glow) { Glow = B; GlowAt = &F; }
		const double Near = B / FMath::Max(FMath::Square(F.Dist / 3000.0), 1.0);
		if (Near > Land) { Land = Near; LandAt = &F; }
	}
	// The volumetric cloud history retains emissive flashes across dark
	// frames. At night use only the direct strike light and visible fork.
	const ADIWeather* Wx = Weather();
	const float CloudShare = Wx ? FMath::SmoothStep(0.f, 0.25f, Wx->GetDayLight()) : 0.f;
	SetSkyMpc(TEXT("Flash"), (float)(Glow * Looks.FlashCloudGlow) * Scale * CloudShare);
	if (GlowAt)
	{
		SetSkyMpc(TEXT("FlashX"), (float)((GlowAt->Where.X - Cam.X) / 100.0));
		SetSkyMpc(TEXT("FlashY"), (float)((GlowAt->Where.Y - Cam.Y) / 100.0));
		SetSkyMpc(TEXT("FlashR"), (float)Looks.FlashRadiusM);
	}
	if (UPointLightComponent* L = FlashLight.Get())
	{
		const bool bLit = LandAt && Land > 0.012;
		if (L->IsVisible() != bLit) L->SetVisibility(bLit);
		if (bLit)
		{
			const double Peak = TorqueStorm::FlashAt(LandAt->S, Clock - LandAt->S.At) * LandAt->S.Power;
			L->SetWorldLocation(LandAt->Where);
			L->SetIntensity((float)(Looks.FlashLightCd * Peak * TunedLux / 75000.0) * LumScale());
		}
	}
	Flashes.RemoveAll([Clock](const FFlash& F) { return Clock < F.S.At || Clock - F.S.At >= 0.18; });
	// The forks: stood up between the cloud base and the ground, facing the camera, flickering with their flash.
	for (FBoltSlot& Slot : Bolts)
	{
		UStaticMeshComponent* M = Slot.Mesh.Get();
		if (!M) continue;
		const double Age = Clock - Slot.S.At;
		if (Slot.bOn && (Age < 0.0 || Age >= 0.18)) Slot.bOn = false;
		const double Pulse = Slot.bOn ? TorqueStorm::FlashAt(Slot.S, Age) : 0.0;
		const bool bShow = Pulse > 0.0;
		if (M->IsVisible() != bShow) M->SetVisibility(bShow);
		if (!bShow) continue;
		if (!Slot.Mid) Slot.Mid = M->CreateAndSetMaterialInstanceDynamic(0);
		const FVector Mid = (Slot.Top + Slot.Ground) * 0.5;
		const double HeightM = FMath::Max((Slot.Top.Z - Slot.Ground.Z) / 100.0, 100.0);
		const FVector ToCam = Cam - Mid;
		const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(ToCam.Y, ToCam.X));
		M->SetWorldLocationAndRotation(Mid, FRotator(90.0, Yaw, 0.0));
		M->SetWorldScale3D(FVector(HeightM, Looks.BoltWidthM, 1.0));
		if (Slot.Mid)
		{
			Slot.Mid->SetScalarParameterValue(FName(TEXT("Seed")), (float)(Slot.S.Seed % 100000u));
			Slot.Mid->SetScalarParameterValue(FName(TEXT("Strength")), (float)(Pulse * Slot.S.Power * Looks.BoltNits) * Scale);
		}
	}
	// The thunder, as it arrives; and those that have rolled away, stopped.
	for (int32 I = ThunderDue.Num() - 1; I >= 0; --I)
		if (ThunderDue[I].At <= Clock)
		{
			PlayThunder(ThunderDue[I]);
			ThunderDue.RemoveAt(I);
		}
	for (int32 I = ThunderOn.Num() - 1; I >= 0; --I)
		if (Now >= ThunderOn[I].StopAt || !ThunderOn[I].Audio.IsValid())
		{
			if (UAudioComponent* Au = ThunderOn[I].Audio.Get()) Au->Stop();
			ThunderOn.RemoveAt(I);
		}
}

void ADISky::PlayThunder(const FThunderDue& Due)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_DedicatedServer) return;
	// (three rolling at once is a storm overhead already: a quiet fourth isn't missed)
	if (ThunderOn.Num() >= 3 && Due.Loud < 0.4f) return;
	int32 Rate = 22050;
	std::vector<int16_t> Pcm = TorqueStorm::ThunderSound(Due.Dist, 1.0, Due.Seed, Rate);
	if (Pcm.empty()) return;
	// The soundscape's recorded thunder where it is read (Data/Sounds/Nature/thunder_*.wav): one of the rolls, duller
	// the further off, as loud as the computed roll for this distance (its rms). The computed roll otherwise.
	const DeadIronSim::FRecordedNature* Rec = DIRecordedNature();
	if (Rec && !Rec->Thunder.empty())
	{
		double Want = 0;
		for (int16_t V : Pcm) Want += double(V) * V;
		Want = FMath::Sqrt(Want / double(Pcm.size())) / 32768.0;
		const std::vector<float>& Take = Rec->Thunder[Due.Seed % uint32(Rec->Thunder.size())];
		const double Hz = FMath::Clamp(6000.0 * FMath::Exp(-double(Due.Dist) / 2500.0), 300.0, 6000.0);
		const double K = 1.0 - FMath::Exp(-2.0 * PI * Hz / Rec->Rate);
		std::vector<float> Y(Take.size());
		double L1 = 0, L2 = 0, Sum = 0;
		for (size_t i = 0; i < Take.size(); i++)
		{
			L1 += (Take[i] - L1) * K;
			L2 += (L1 - L2) * K;
			Y[i] = float(L2);
			Sum += L2 * L2;
		}
		const double Got = FMath::Sqrt(Sum / double(FMath::Max<size_t>(1, Y.size())));
		const double G = Got > 1e-6 ? Want / Got : 0.0;
		Rate = int32(Rec->Rate);
		Pcm.resize(Y.size());
		for (size_t i = 0; i < Y.size(); i++) Pcm[i] = int16_t(FMath::Clamp(double(Y[i]) * G, -1.0, 1.0) * 32767.0);
	}
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(Rate);
	Wave->NumChannels = 1;
	Wave->Duration = (float)Pcm.size() / (float)Rate;
	Wave->SoundGroup = SOUNDGROUP_Default;
	Wave->bLooping = false;
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Pcm.data()), (int32)(Pcm.size() * sizeof(int16_t)));
	// (muffled a little under a roof)
	// (At the World slider's volume, taken here: Game/DISettings.h OwnVolumeClass.)
	Wave->SoundClassObject = FDISettings::OwnVolumeClass();
	const float Volume = Due.Loud * FMath::Lerp(0.45f, 1.0f, FMath::Clamp(OpenNow, 0.0f, 1.0f)) * FMath::Max(0.0005f, FDISettings::Get().VolumeFor(FDISettings::SoundWorld));
	UAudioComponent* Audio = UGameplayStatics::SpawnSound2D(this, Wave, Volume);   // sound-reach: 2D, thunder fills the sky
	// (Never the voice stolen when voices run short: Config/DefaultEngine.ini AudioMaxChannels.)
	if (Audio) { Audio->bOverridePriority = true; Audio->Priority = 50.f; }
	ThunderWaves.Add(Wave);
	if (ThunderWaves.Num() > 6) ThunderWaves.RemoveAt(0);
	FThunderOn On;
	On.Audio = Audio;
	On.StopAt = W->GetTimeSeconds() + Wave->Duration + 0.5;
	ThunderOn.Add(On);
	++ThunderCount;
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] sky: thunder from %.1f km (%.1f s after its flash), loudness %.2f"), Due.Dist / 1000.0,
		TorqueStorm::ThunderDelay(Due.Dist, Looks), Due.Loud);
}

void ADISky::TickMeteors()
{
	if (!SkyMpc || !bApplied) return;
	// (MeteorAt takes seconds since 1970: the server's seconds put about in this century, the same on
	// every machine and in real time, not the game's quick clock)
	const TorqueStorm::Meteor M = TorqueStorm::MeteorAt(StormClock() + 1.7e9, Last.MeteorsPerHour);
	SetSkyMpc(TEXT("Meteor"), M.bOn ? (float)(M.Bright * Looks.MeteorGain) : 0.0f);
	if (!M.bOn) return;
	SetSkyMpc(TEXT("MeteorEl"), (float)M.El);
	SetSkyMpc(TEXT("MeteorAz"), (float)M.Az);
	SetSkyMpc(TEXT("MeteorDir"), (float)M.Dir);
	SetSkyMpc(TEXT("MeteorLen"), (float)M.Length);
	SetSkyMpc(TEXT("MeteorAlong"), (float)M.Along);
}

FString ADISky::Describe() const
{
	const TorqueSky::Sky& S = Last;
	const FString CloudsWhy = CloudsWhyNot();
	const FString DrawnText = CloudsWhy.IsEmpty() ? FString(TEXT("drawn")) : TEXT("not drawn: ") + CloudsWhy;
	return FString::Printf(TEXT("sun %.1f deg (light at %.1f), block %.2f, dull %.2f, %.0f lux (EV100 %.1f; clear sky %.0f), day light %.2f, sun x%.2f, sky light x%.2f (shade x%.2f), exposure %+.2f (may open %.1f), mie x%.2f, rayleigh x%.2f, fog x%.2f; cloud %.0f%% (drawn %.2f, shape %.2f, density %.2f) %.0f-%.0f m, drifting %.1f m/s E %.1f m/s N, its shadows %.2f; clouds %s"),
		S.SunElevation, S.LightElevation, S.Block, S.Dull, S.GroundLux, TorqueSky::Ev100(S.GroundLux), S.ClearLux, S.DayLight, S.SunScale, S.SkyLightScale, S.SkyFill,
		S.ExposureStops, S.ExposureOpenStops, S.MieScale, S.RayleighScale, S.FogScale, S.Cover * 100.0, S.CoverShown, S.Shape, S.Density, S.BaseAsl, S.TopAsl, S.DriftE, S.DriftN,
		S.CloudShadows, *DrawnText)
		+ FString::Printf(TEXT("; kinds: low %s, middle %s, high %s (veil %.2f, halo %.2f)"),
			UTF8_TO_TCHAR(TorqueSky::KindName(S.Dominant(0))), UTF8_TO_TCHAR(TorqueSky::KindName(S.Dominant(1))), UTF8_TO_TCHAR(TorqueSky::KindName(S.Dominant(2))),
			S.HighSheet, S.Halo)
		+ FString::Printf(TEXT("; light budget: tau %.1f closed %.2f, sun %.0f lux, sky %.0f lux, global %.0f lux, shade %.2f, base %.0f cd/m2, ground %.0f cd/m2, haze %.0f cd/m2, %.0f K"),
			Budget.Tau, Budget.Closed, Budget.SunLux, Budget.SkyLux, Budget.GlobalLux, Budget.ShadeRatio, Budget.BaseLum, Budget.GroundLum, Budget.HazeLum, Budget.WhiteK)
		+ FString::Printf(TEXT("; mist %.2f (top %.0f m), fog top %.0f m, rainbow %.2f; showers round about %s (wettest %.1f mm/h), weather map %s, rain shafts %d"),
			S.Mist, S.MistTopAsl, S.FogTopAsl, S.Rainbow, Ring.Valid() ? TEXT("yes") : TEXT("no"), RainNear, MapOnApplied > 0.0f ? TEXT("on") : TEXT("off"), ShaftsShown())
		+ FString::Printf(TEXT("; moon %.1f deg up, bearing %.0f, %.0f%% lit%s, light x%.5f; stars %.2f, Milky Way %.2f, glow %.3f"),
			MoonNow.Elevation, MoonNow.Bearing, MoonNow.Lit * 100.0, S.MoonTakeover > 0.5 ? TEXT(" (lighting the night)") : TEXT(""), S.MoonLight, S.Stars, S.MilkyWay, S.Glow)
		+ FString::Printf(TEXT("; storms: thunder %.2f, anvil %.2f, %d storm cells near, %d flashes and %d thunder so far"),
			S.Thunder, S.Anvil, int32(StormCellsNow.size()), FlashCount, ThunderCount);
}
