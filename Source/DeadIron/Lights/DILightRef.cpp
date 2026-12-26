#include "Lights/DILightRef.h"

#include "DeadIron.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "CoreGlobals.h"
#include "RHI.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Fix/DIFixComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Lights/DIWorkLight.h"
#include "Lights/DIWorkLightSubsystem.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Map/DIEstate.h"
#include "Misc/App.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UObjectIterator.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Sim/Map/EstateGround.h"
#include "UnrealClient.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Weather/DISky.h"

namespace
{
constexpr double SettleSeconds = 25.0;    // the level streamed in, shaders compiled, the sky settled
constexpr double WriteTimeout = 20.0;
constexpr double FpsSeconds = 4.0;
constexpr double PathTimeout = 420.0;     // the most a path-traced picture may take

FString ShortMap(const UWorld* W)
{
	return W ? FPackageName::GetShortName(W->GetPackage()->GetName()) : FString();
}

FVector Vec(const TSharedPtr<FJsonObject>& O, const TCHAR* Name, const FVector& Default)
{
	const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
	if (!O.IsValid() || !O->TryGetArrayField(Name, A) || A->Num() != 3) return Default;
	return FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
}

ADILightRef::EFrame FrameOf(const FString& S, ADILightRef::EFrame Default)
{
	if (S == TEXT("world")) return ADILightRef::EFrame::World;
	if (S == TEXT("shed")) return ADILightRef::EFrame::Shed;
	if (S == TEXT("truck")) return ADILightRef::EFrame::Truck;
	if (S == TEXT("abs")) return ADILightRef::EFrame::Abs;
	return Default;
}
} // namespace

// ---- starting it ----

bool UDILightRefSubsystem::Wanted()
{
	FString Want;
	return FParse::Value(FCommandLine::Get(), TEXT("DILightRef="), Want, false);
}

void UDILightRefSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	FString Want;
	if (!FParse::Value(FCommandLine::Get(), TEXT("DILightRef="), Want, false)) return;
	if (InWorld.GetNetMode() == NM_Client) return;
	for (TActorIterator<ADILightRef> It(&InWorld); It; ++It) return;
	ADILightRef* R = InWorld.SpawnActor<ADILightRef>();
	if (!R) return;
	TArray<FString> Errors;
	TArray<ADILightRef::FMoment> All = ADILightRef::LoadMoments(Errors);
	for (const FString& E : Errors) UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED lightref:file: %s"), *E);
	TArray<FString> Ids;
	Want.ParseIntoArray(Ids, TEXT(","));
	const FString Map = ShortMap(&InWorld);
	for (const ADILightRef::FMoment& M : All)
		if ((Want == TEXT("all") && M.Map == Map) || Ids.Contains(M.Id)) R->Moments.Add(M);
	R->bPathTrace = !FParse::Param(FCommandLine::Get(), TEXT("DILightRefNoPath"));
	FParse::Value(FCommandLine::Get(), TEXT("DILightRefSpp="), R->Spp);
	R->bProfileGpu = FParse::Param(FCommandLine::Get(), TEXT("DILightRefProfile"));
	R->bAlbedo = FParse::Param(FCommandLine::Get(), TEXT("DILightRefAlbedo"));
	R->Spp = FMath::Clamp(R->Spp, 16, 16384);
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: light references, %d moments on %s (path traced: %s, %d spp)"),
		R->Moments.Num(), *Map, R->bPathTrace ? TEXT("yes") : TEXT("no"), R->Spp);
}

FString ADILightRef::OutDir()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("LightRef"));
}

TArray<ADILightRef::FMoment> ADILightRef::LoadMoments(TArray<FString>& OutErrors)
{
	TArray<FMoment> Out;
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Lights/moments.json"));
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutErrors.Add(TEXT("no ") + Path);
		return Out;
	}
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		OutErrors.Add(Path + TEXT(" isn't JSON"));
		return Out;
	}
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!Root->TryGetArrayField(TEXT("moments"), List)) return Out;
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		if (!O.IsValid()) continue;
		FMoment M;
		O->TryGetStringField(TEXT("id"), M.Id);
		O->TryGetStringField(TEXT("map"), M.Map);
		O->TryGetStringField(TEXT("title"), M.Title);
		O->TryGetStringField(TEXT("proves"), M.Proves);
		O->TryGetStringField(TEXT("weather"), M.Weather);
		FString F;
		if (O->TryGetStringField(TEXT("frame"), F)) M.Frame = FrameOf(F, M.Frame);
		M.From = Vec(O, TEXT("from"), M.From);
		M.Look = Vec(O, TEXT("look"), M.Look);
		double N = 0.0;
		if (O->TryGetNumberField(TEXT("fov"), N)) M.Fov = N;
		if (O->TryGetNumberField(TEXT("clock"), N)) M.Clock = N;
		if (O->TryGetNumberField(TEXT("day"), N)) M.Day = (int32)N;
		if (O->TryGetNumberField(TEXT("wait"), N)) M.Wait = N;
		O->TryGetBoolField(TEXT("path"), M.bPath);
		O->TryGetBoolField(TEXT("work_lights"), M.bWorkLights);
		const TSharedPtr<FJsonObject>* Pre = nullptr;
		if (O->TryGetObjectField(TEXT("pre"), Pre))
		{
			(*Pre)->TryGetStringField(TEXT("weather"), M.PreWeather);
			if ((*Pre)->TryGetNumberField(TEXT("hours"), N)) M.PreHours = N;
		}
		const TSharedPtr<FJsonObject>* T = nullptr;
		if (O->TryGetObjectField(TEXT("truck"), T))
		{
			(*T)->TryGetStringField(TEXT("kind"), M.TruckKind);
			if ((*T)->TryGetStringField(TEXT("frame"), F)) M.TruckFrame = FrameOf(F, M.TruckFrame);
			M.TruckAt = Vec(*T, TEXT("at"), M.TruckAt);
			if ((*T)->TryGetNumberField(TEXT("yaw"), N)) M.TruckYaw = N;
			(*T)->TryGetBoolField(TEXT("lamps"), M.bLamps);
			(*T)->TryGetBoolField(TEXT("cab_light"), M.bCabLight);
		}
		const TSharedPtr<FJsonObject>* W = nullptr;
		if (O->TryGetObjectField(TEXT("walk"), W))
		{
			M.bWalk = true;
			M.bPath = false;
			M.WalkTo = Vec(*W, TEXT("to"), M.From);
			M.WalkLookTo = Vec(*W, TEXT("look"), M.Look);
			if ((*W)->TryGetNumberField(TEXT("seconds"), N)) M.WalkSeconds = FMath::Max(N, 0.5);
			if ((*W)->TryGetNumberField(TEXT("hold"), N)) M.WalkHold = FMath::Max(N, 0.0);
			if ((*W)->TryGetNumberField(TEXT("every"), N)) M.WalkEvery = FMath::Max(N, 0.05);
		}
		if (M.Id.IsEmpty() || M.Map.IsEmpty()) OutErrors.Add(TEXT("a moment without an id or a map"));
		else if (M.Frame == EFrame::Truck && M.TruckKind.IsEmpty()) OutErrors.Add(M.Id + TEXT(": frame truck without a truck"));
		else Out.Add(M);
	}
	return Out;
}

// ---- where things are ----

ADILightRef::ADILightRef()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

bool ADILightRef::Exec(const FString& Cmd)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (PC)
	{
		PC->ConsoleCommand(Cmd, false);
		return true;
	}
	return GEngine && GEngine->Exec(World, *Cmd);
}

bool ADILightRef::ShedFrame(FVector& Origin, float& Yaw) const
{
	// As Tools/shed/ue_shed.py anchor_of: the estate's barn stands where Data/Maps/Estate/sites.json's
	// shed.yard_barn says (sim metres to Unreal cm), turned by its yaw. On the Yard map the frame is the level's.
	if (ShortMap(GetWorld()) != TEXT("Estate"))
	{
		Origin = FVector::ZeroVector;
		Yaw = 0.f;
		return true;
	}
	static FVector CachedOrigin;
	static float CachedYaw = 0.f;
	static bool bCached = false;
	if (!bCached)
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Maps/Estate/sites.json"));
		if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return false;
		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		if (!Root->TryGetArrayField(TEXT("items"), Items)) return false;
		for (const TSharedPtr<FJsonValue>& V : *Items)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			FString Id;
			if (!O.IsValid() || !O->TryGetStringField(TEXT("id"), Id) || Id != TEXT("shed.yard_barn")) continue;
			CachedOrigin = FVector(O->GetNumberField(TEXT("x")) * 100.0, O->GetNumberField(TEXT("z")) * 100.0, O->GetNumberField(TEXT("y")) * 100.0);
			CachedYaw = (float)O->GetNumberField(TEXT("yaw"));
			bCached = true;
		}
		if (!bCached) return false;
	}
	Origin = CachedOrigin;
	Yaw = CachedYaw;
	return true;
}

FVector ADILightRef::ToWorld(EFrame F, const FVector& P) const
{
	switch (F)
	{
	case EFrame::World:
	{
		// [x m east, z m south, metres above the ground there]: the map's own ground (not a trace, which would
		// meet the spruce's crowns).
		double H = 0.0;
		if (const ADIEstate* E = ADIEstate::Find(GetWorld()))
			if (const DeadIronSim::FEstateGround* G = E->Ground()) H = G->Height(P.X, P.Y);
		return FVector(P.X * 100.0, P.Y * 100.0, (H + P.Z) * 100.0);
	}
	case EFrame::Shed:
	{
		FVector O;
		float Yaw = 0.f;
		if (!ShedFrame(O, Yaw)) return P;
		return O + FRotator(0.f, Yaw, 0.f).RotateVector(P);
	}
	case EFrame::Truck:
		// (its design frame: origin on its ground line midway between its axles, its nose -Y; its driver's eye is
		// Data/Vehicles/cabs.json's eye through DITruckFrame::ToUnreal, e.g. the Ranger's (-50, -42, 233))
		if (Truck) return Truck->DesignFrame().TransformPosition(P);
		return P;
	default:
		return P;
	}
}

void ADILightRef::StandTruck(const FMoment& M)
{
	if (Truck && (M.TruckKind.IsEmpty() || FVector::Dist2D(Truck->DesignFrame().GetLocation(), ToWorld(M.TruckFrame, M.TruckAt)) > 300.0))
	{
		const FString Was = Truck->GetName();
		const bool bGone = Truck->Destroy();
		UE_LOG(LogDeadIron, Display, TEXT("lightref:%s: the last moment's truck %s taken away (%s)"), *M.Id, *Was, bGone ? TEXT("destroyed") : TEXT("WOULDN'T GO"));
		Truck = nullptr;
	}
	int32 Trucks = 0;
	for (TActorIterator<ADITruck> It(GetWorld()); It; ++It)
		if (!It->IsActorBeingDestroyed()) ++Trucks;
	UE_LOG(LogDeadIron, Display, TEXT("lightref:%s: %d trucks in the world"), *M.Id, Trucks);
	if (M.TruckKind.IsEmpty() || Truck) return;
	UDITruckSubsystem* TruckSys = GetWorld()->GetSubsystem<UDITruckSubsystem>();
	if (!TruckSys) return;
	float Yaw = M.TruckYaw;
	if (M.TruckFrame == EFrame::Shed)
	{
		FVector O;
		float ShedYaw = 0.f;
		// (Spawn's yaw is the nose's heading, 0 = +X; in the shed's frame 0 is nose to its open front, -y)
		if (ShedFrame(O, ShedYaw)) Yaw += ShedYaw - 90.f;
	}
	const FVector At = ToWorld(M.TruckFrame, M.TruckAt);
	for (TActorIterator<ADITruck> It(GetWorld()); It; ++It)
	{
		if (*It != Truck && !It->IsActorBeingDestroyed() && FVector::Dist2D(It->GetActorLocation(), At) < 800.0)
		{
			// (a truck dropped onto another rolls over: a test run, nothing saved, so the one in the way goes)
			const FString Name = It->GetName();
			const float Cm = FVector::Dist2D(It->GetActorLocation(), At);
			const bool bGone = It->Destroy();
			UE_LOG(LogDeadIron, Display, TEXT("lightref:%s: %s stood %.0f cm from where the moment's truck goes: taken out of the way (%s)"), *M.Id, *Name, Cm, bGone ? TEXT("destroyed") : TEXT("WOULDN'T GO"));
		}
	}
	Truck = TruckSys->Spawn(FName(*M.TruckKind), At + FVector(0, 0, 60), Yaw);
	if (!Truck) { UE_LOG(LogDeadIron, Warning, TEXT("lightref:%s: no %s stood"), *M.Id, *M.TruckKind); }
}

void ADILightRef::PlaceCamera(const FVector& At, const FVector& LookAt, float Fov)
{
	UWorld* World = GetWorld();
	if (!Camera) Camera = World->SpawnActor<ACameraActor>();
	if (!Camera) return;
	Camera->SetActorLocationAndRotation(At, (LookAt - At).Rotation());
	Camera->GetCameraComponent()->SetFieldOfView(Fov);
	Camera->GetCameraComponent()->bConstrainAspectRatio = false;
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		if (PC->GetViewTarget() != Camera) PC->SetViewTarget(Camera);
		if (PC->GetHUD()) PC->GetHUD()->bShowHUD = false;
		if (APawn* P = PC->GetPawn()) P->SetActorHiddenInGame(true);
	}
}


// ---- the same scene for the path tracer ----

void ADILightRef::PathParity(bool bOn)
{
	// What the game draws but keeps out of ray tracing for speed (the ground plants, far trees: Lumen doesn't need
	// them) goes into it for the path-traced picture, so the truth has the same grass; and the game's own light
	// effects drawn as unlit see-through cards (lamp beams, glare, haze sprites: the game's stand-ins for light in
	// the air, which the path tracer computes itself) come out of it, so they don't hang in the truth as panels.
	// The clouds: the path tracer's reference clouds (r.PathTracing.EnableReferenceClouds), so a grey sky dims the
	// sun in the truth as in the game. The height fog it takes from the first height fog when that fog has
	// volumetric fog on (UE 5.8 PathTracing.cpp): logged, with any local fog volumes. All put back afterwards.
	static IConsoleVariable* Fog = IConsoleManager::Get().FindConsoleVariable(TEXT("r.PathTracing.EnableReferenceClouds"));
	// (the game's Niagara sprites, the shed's haze among them, are big see-through cards to a path tracer)
	// and the truth at the screen's own resolution: no upscaler's screen percentage, no dynamic resolution.
	static const TCHAR* const ForPath[][2] = {{TEXT("r.RayTracing.Geometry.NiagaraSprites"), TEXT("0")}, {TEXT("r.RayTracing.Geometry.NiagaraRibbons"), TEXT("0")},
		{TEXT("r.RayTracing.Geometry.NiagaraMeshes"), TEXT("0")}, {TEXT("r.DynamicRes.OperationMode"), TEXT("0")}, {TEXT("r.ScreenPercentage"), TEXT("100")}};
	if (bOn)
	{
		if (Fog) { FogWas = Fog->GetInt(); Fog->Set(1, ECVF_SetByCode); }
		// (dynamic resolution held still, or it keeps the screen percentage as its own)
		if (GEngine) GEngine->PauseDynamicResolution();
		CVarWas.Reset();
		for (const auto& N : ForPath)
		{
			if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(N[0]))
			{
				CVarWas.Add(N[0], V->GetString());
				V->Set(N[1], ECVF_SetByCode);
			}
		}
		Toggled.Reset();
		int32 Plants = 0, Cards = 0;
		const FVector Cam = Camera ? Camera->GetActorLocation() : FVector::ZeroVector;
		for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
		{
			UPrimitiveComponent* C = *It;
			if (!C || C->GetWorld() != GetWorld() || !C->IsRegistered() || !C->IsVisible() || C->bHiddenInGame) continue;
			const double D2 = FVector::DistSquared(C->Bounds.Origin, Cam);
			if (!C->bVisibleInRayTracing && C->IsA<UInstancedStaticMeshComponent>() && D2 < FMath::Square(400.0 * 100.0 + C->Bounds.SphereRadius))
			{
				C->bVisibleInRayTracing = true;
				C->MarkRenderStateDirty();
				Toggled.Add({C, false});
				++Plants;
				continue;
			}
			if (!C->bVisibleInRayTracing || D2 > FMath::Square(30.0 * 100.0 + C->Bounds.SphereRadius)) continue;
			bool bCard = C->GetNumMaterials() > 0, bSeeThrough = false;
			const UMaterialInterface* SeeThrough = nullptr;
			for (int32 I = 0; I < C->GetNumMaterials(); ++I)
			{
				const UMaterialInterface* M = C->GetMaterial(I);
				const bool bT = M && M->GetBlendMode() != BLEND_Opaque && M->GetBlendMode() != BLEND_Masked;
				bSeeThrough |= bT;
				if (bT && !SeeThrough) SeeThrough = M;
				bCard &= bT && M->GetShadingModels().IsUnlit();
			}
			// (what else near the camera is see-through to the path tracer: logged, to find any other stand-ins)
			// (a truck's glass is meant to be: not logged)
			if (bSeeThrough && !bCard && !Cast<ADITruck>(C->GetOwner()))
			{
				UE_LOG(LogDeadIron, Log, TEXT("lightref: see-through near the camera: %s (%s, %s)"), *C->GetName(), *GetNameSafe(C->GetOwner()), *GetNameSafe(SeeThrough));
			}
			if (!bCard) continue;
			UE_LOG(LogDeadIron, Log, TEXT("lightref: path traced without %s (%s, %s): an unlit see-through card"), *C->GetName(), *GetNameSafe(C->GetOwner()), *GetNameSafe(C->GetMaterial(0)));
			C->bVisibleInRayTracing = false;
			C->MarkRenderStateDirty();
			Toggled.Add({C, true});
			++Cards;
		}
		UE_LOG(LogDeadIron, Display, TEXT("lightref: for the path tracer %d plant/tree instance sets put into ray tracing, %d light cards taken out, reference clouds %s"), Plants, Cards, Fog ? TEXT("on") : TEXT("(no r.PathTracing.EnableReferenceClouds)"));
		int32 Fogs = 0;
		for (TObjectIterator<UExponentialHeightFogComponent> F; F; ++F)
		{
			if (F->GetWorld() != GetWorld() || !F->IsRegistered()) continue;
			UE_LOG(LogDeadIron, Display, TEXT("lightref: height fog %d %s: density %.4f, volumetric %d, distance %.0f, extinction %.2f, second layer %.4f"), Fogs++, *GetNameSafe(F->GetOwner()),
				F->FogDensity, F->bEnableVolumetricFog ? 1 : 0, F->VolumetricFogDistance, F->VolumetricFogExtinctionScale, F->SecondFogData.FogDensity);
		}
		int32 Locals = 0;
		if (UClass* LocalClass = FindObject<UClass>(nullptr, TEXT("/Script/Engine.LocalFogVolume")))
		{
			for (TActorIterator<AActor> A(GetWorld(), LocalClass); A; ++A) ++Locals;
		}
		UE_LOG(LogDeadIron, Display, TEXT("lightref: %d height fog(s), %d local fog volume(s) in the scene"), Fogs, Locals);
		return;
	}
	if (Fog && FogWas >= 0) Fog->Set(FogWas, ECVF_SetByCode);
	if (GEngine) GEngine->ResumeDynamicResolution();
	for (const TPair<FString, FString>& N : CVarWas)
	{
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(*N.Key)) V->Set(*N.Value, ECVF_SetByCode);
	}
	for (const TPair<TWeakObjectPtr<UPrimitiveComponent>, bool>& T : Toggled)
		if (UPrimitiveComponent* C = T.Key.Get())
		{
			C->bVisibleInRayTracing = T.Value;
			C->MarkRenderStateDirty();
		}
	Toggled.Reset();
}

// ---- taking them ----

void ADILightRef::Fail(const FString& Why)
{
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED lightref:%s: %s"), Moments.IsValidIndex(Next) ? *Moments[Next].Id : TEXT("?"), *Why);
	if (Current.IsValid()) Current->SetStringField(TEXT("failed"), Why);
	Finish(false);
}

void ADILightRef::RestoreDlss()
{
	if (DlssWas < 0) return;
	if (IConsoleVariable* Dl = IConsoleManager::Get().FindConsoleVariable(TEXT("r.NGX.DLSS.Enable"))) Dl->Set(DlssWas, ECVF_SetByCode);
	DlssWas = -1;
}

void ADILightRef::Finish(bool bOk)
{
	if (bOk) ++Passed;
	else ++Failed;
	if (Current.IsValid()) Summary.Add(MakeShared<FJsonValueObject>(Current));
	Current.Reset();
	if (UWorld* World = GetWorld())
	{
		if (UGameViewportClient* V = World->GetGameViewport())
		{
			V->EngineShowFlags.SetPathTracing(false);
			V->EngineShowFlags.SetVisualizeBuffer(false);
		}
		RestoreDlss();
		PathParity(false);
		UGameplayStatics::SetGamePaused(this, false);
	}
	Phase = EPhase::Begin;
}

void ADILightRef::Quit()
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("map"), ShortMap(GetWorld()));
	Root->SetNumberField(TEXT("spp"), bPathTrace ? Spp : 0);
	Root->SetArrayField(TEXT("moments"), Summary);
	FString Text;
	FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Text));
	FFileHelper::SaveStringToFile(Text, *(OutDir() / FString::Printf(TEXT("moments_%s.json"), *ShortMap(GetWorld()))));
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST light references done: %d taken, %d failed"), Passed, Failed);
	Phase = EPhase::Done;
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
	SetActorTickEnabled(false);
}

// TEMP one-picture sweep, not committed: what the lights and the white balance really are at each picture.
static void TempLights(UWorld* W, const FString& Id)
{
	for (TActorIterator<ADISky> It(W); It; ++It)
	{
		const DILight::FLightBudget& B = It->GetLightBudget();
		UE_LOG(LogDeadIron, Display, TEXT("lightref-beam:%s: SunThrough %.3f BeamClosed %.3f Closed %.3f cover %.3f tau %.2f sun %.0f lx sky %.0f lx"), *Id, B.SunThrough, B.BeamClosed, B.Closed, B.Cover, B.Tau, B.SunLux, B.SkyLux);
	}
	for (TObjectIterator<UDirectionalLightComponent> It; It; ++It)
		if (It->GetWorld() == W) UE_LOG(LogDeadIron, Display, TEXT("lightref-width:%s: %s source angle %.2f spec %.3f on-surface %.2f"), *Id, *It->GetOwner()->GetName(), It->LightSourceAngle, It->SpecularScale, [&]{ const FFloatProperty* P = FindFProperty<FFloatProperty>(UDirectionalLightComponent::StaticClass(), TEXT("CloudShadowOnSurfaceStrength")); return P ? P->GetPropertyValue_InContainer(*It) : -1.f; }());
	for (TObjectIterator<UDirectionalLightComponent> It; It; ++It)
		if (It->GetWorld() == W) UE_LOG(LogDeadIron, Display, TEXT("lightref-sun:%s: %s intensity %.4f colour %s cloud-scale %s visible %d"), *Id, *It->GetOwner()->GetName(), It->Intensity, *It->GetLightColor().ToString(), *It->CloudScatteredLuminanceScale.ToString(), It->IsVisible());
	for (TObjectIterator<USkyLightComponent> It; It; ++It)
		if (It->GetWorld() == W) UE_LOG(LogDeadIron, Display, TEXT("lightref-sky:%s: %s intensity %.4f colour %s"), *Id, *It->GetOwner()->GetName(), It->Intensity, *It->GetLightColor().ToString());
	auto Pp = [&Id](const FString& N, const FPostProcessSettings& P) {
		if (P.bOverride_WhiteTemp || P.bOverride_WhiteTint) UE_LOG(LogDeadIron, Display, TEXT("lightref-white:%s: %s temp %.0f tint %.3f bias %.2f"), *Id, *N, P.WhiteTemp, P.WhiteTint, P.AutoExposureBias);
	};
	for (TObjectIterator<UPostProcessComponent> It; It; ++It) if (It->GetWorld() == W) Pp(It->GetName(), It->Settings);
	for (TActorIterator<APostProcessVolume> It(W); It; ++It) Pp(It->GetName(), It->Settings);
}

void ADILightRef::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// (paused for the path tracer, the world's delta is 0: the real one)
	const double Dt = FApp::GetDeltaTime();
	Age += Dt;
	if (Phase == EPhase::Done) return;
	UWorld* World = GetWorld();
	const FMoment* M = Moments.IsValidIndex(Next) ? &Moments[Next] : nullptr;
	// The truck's switches, held every frame while the moment lasts (its controls are the driver's otherwise).
	if (M && Truck && Phase != EPhase::Begin)
	{
		FDITruckControls C = Truck->AppliedControls();
		C.bMaster = M->bLamps || M->bCabLight;
		C.bLights = M->bLamps;
		C.bCabLight = M->bCabLight;
		C.bHandbrake = true;
		Truck->HostSetControls(C);
	}
	auto Shot = [this](const FString& Name) {
		Pending = OutDir() / Name;
		IFileManager::Get().Delete(*Pending, false, true, true);
		FScreenshotRequest::RequestScreenshot(Pending, false, false);
		PhaseAt = Age;
	};
	auto Written = [this]() { return IFileManager::Get().FileSize(*Pending) > 0; };

	switch (Phase)
	{
	case EPhase::Settle:
		if (Age < SettleSeconds) return;
		IFileManager::Get().MakeDirectory(*OutDir(), true);
		Exec(TEXT("di.TimeScale 0"));
		Phase = EPhase::Begin;
		return;

	case EPhase::Begin:
	{
		++Next;
		if (!Moments.IsValidIndex(Next)) return Quit();
		M = &Moments[Next];
		Current = MakeShared<FJsonObject>();
		Current->SetStringField(TEXT("id"), M->Id);
		Current->SetStringField(TEXT("title"), M->Title);
		Current->SetStringField(TEXT("proves"), M->Proves);
		Current->SetNumberField(TEXT("clock"), M->Clock);
		Current->SetNumberField(TEXT("day"), M->Day);
		Current->SetStringField(TEXT("weather"), M->Weather);
		UE_LOG(LogDeadIron, Display, TEXT("lightref:%s: %s"), *M->Id, *M->Title);
		if (M->Day > 0) Exec(FString::Printf(TEXT("di.Date %d"), M->Day));
		if (!M->PreWeather.IsEmpty() && M->PreHours > 0.f)
		{
			// The weather before (a wet track after rain): it runs for its hours at speed first.
			Exec(FString::Printf(TEXT("di.Clock %.3f"), FMath::Fmod(M->Clock - M->PreHours + 24.f, 24.f)));
			Exec(TEXT("di.Weather ") + M->PreWeather);
			Exec(TEXT("di.TimeScale 20"));
			Phase = EPhase::Pre;
			PhaseAt = Age;
			return;
		}
		Phase = EPhase::Pre;
		PhaseAt = Age - 1e6;
		return;
	}

	case EPhase::Pre:
		// (1 game hour = 75 s at time scale 1: at 20, 3.75 s)
		if (M->PreHours > 0.f && Age - PhaseAt < M->PreHours * 3.75) return;
		Exec(TEXT("di.TimeScale 0"));
		Exec(FString::Printf(TEXT("di.Clock %.3f"), M->Clock));
		if (!M->Weather.IsEmpty()) Exec(TEXT("di.Weather ") + M->Weather);
		StandTruck(*M);
		if (UDIWorkLightSubsystem* WL = UDIWorkLightSubsystem::Get(this))
			for (ADIWorkLight* L : WL->Lights())
				if (L) L->HostSwitch(M->bWorkLights);
		if (Truck)
			if (UDIFixComponent* F = Truck->FindComponentByClass<UDIFixComponent>()) F->HostDeal(TEXT("healthy"));
		if (M->Frame == EFrame::Truck && !Truck) return Fail(TEXT("its truck wasn't stood"));
		PlaceCamera(ToWorld(M->Frame, M->From), ToWorld(M->Frame, M->Look), M->Fov);
		Phase = EPhase::Wait;
		PhaseAt = Age;
		return;

	case EPhase::Wait:
		// (the truck's frame moves as it settles on its wheels: the camera follows until the picture)
		if (M->Frame == EFrame::Truck) PlaceCamera(ToWorld(M->Frame, M->From), ToWorld(M->Frame, M->Look), M->Fov);
		if (Age - PhaseAt < M->Wait) return;
		if (M->bWalk)
		{
			UE_LOG(LogDeadIron, Display, TEXT("lightref-budget:%s"), *M->Id); Exec(TEXT("di.Forecast")); TempLights(World, M->Id);   // (TEMP one-picture sweep, not committed)
			Phase = EPhase::Walk;
			PhaseAt = Age;
			WalkShot = 0;
			NextWalkShot = 0.0;
			Current->SetArrayField(TEXT("walk"), TArray<TSharedPtr<FJsonValue>>());
			Current->SetNumberField(TEXT("walk_seconds"), M->WalkSeconds);
			Current->SetNumberField(TEXT("walk_hold"), M->WalkHold);
			return;
		}
		Frames.Reset();
		GpuMs = GameMs = RenderMs = 0.0;
		Phase = EPhase::Fps;
		PhaseAt = Age;
		return;

	case EPhase::Fps:
		Frames.Add((float)Dt);
		// (what each frame costs where: the frame rate alone can be held back by v-sync's steps or another program)
		GpuMs += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
		GameMs += FPlatformTime::ToMilliseconds(GGameThreadTime);
		RenderMs += FPlatformTime::ToMilliseconds(GRenderThreadTime);
		if (Age - PhaseAt < FpsSeconds) return;
		{
			TArray<float> S = Frames;
			S.Sort();
			double Sum = 0.0;
			for (float F : S) Sum += F;
			const double Avg = S.Num() / FMath::Max(Sum, 1e-6);
			const int32 Worst = FMath::Max(1, S.Num() / 100);
			double WSum = 0.0;
			for (int32 I = S.Num() - Worst; I < S.Num(); ++I) WSum += S[I];
			const double Low = Worst / FMath::Max(WSum, 1e-6);
			Current->SetNumberField(TEXT("fps"), Avg);
			Current->SetNumberField(TEXT("fps_low1"), Low);
			const double N = FMath::Max(1, S.Num());
			Current->SetNumberField(TEXT("gpu_ms"), GpuMs / N);
			Current->SetNumberField(TEXT("game_ms"), GameMs / N);
			Current->SetNumberField(TEXT("render_ms"), RenderMs / N);
			UE_LOG(LogDeadIron, Display, TEXT("lightref:%s: %.1f fps (1%% low %.1f): GPU %.1f ms, game thread %.1f ms, render thread %.1f ms a frame"), *M->Id, Avg, Low, GpuMs / N, GameMs / N, RenderMs / N);
			if (bProfileGpu && GEngine) GEngine->Exec(World, TEXT("ProfileGPU"));
			if (const UGameViewportClient* V = World->GetGameViewport())
			{
				FVector2D Size;
				V->GetViewportSize(Size);
				Current->SetStringField(TEXT("resolution"), FString::Printf(TEXT("%.0fx%.0f"), Size.X, Size.Y));
			}
		}
		UE_LOG(LogDeadIron, Display, TEXT("lightref-budget:%s"), *M->Id); Exec(TEXT("di.Forecast")); TempLights(World, M->Id);   // (TEMP one-picture sweep, not committed)
		Shot(M->Id + TEXT("_game.png"));
		Phase = EPhase::GameWrite;
		return;

	case EPhase::GameWrite:
		if (!Written())
		{
			if (Age - PhaseAt > WriteTimeout) return Fail(TEXT("nothing written to ") + Pending);
			return;
		}
		Current->SetStringField(TEXT("game"), FPaths::GetCleanFilename(Pending));
		if (bAlbedo)
		{
			// [one picture] The same view's base colour, as the G-buffer holds it (every material as drawn, its
			// textures and tints together): the light's raw material. light_ref_report.py scores it against real
			// surfaces' albedos (a shed dark enough to be a cave, or a wall saturated enough to tint it all).
			// (DLSS's upscaler asserts on a buffer view, "DLSS-SR requires TemporalUpscale": off for the shot, then back)
			if (IConsoleVariable* Dl = IConsoleManager::Get().FindConsoleVariable(TEXT("r.NGX.DLSS.Enable")))
			{
				DlssWas = Dl->GetInt();
				Dl->Set(0, ECVF_SetByCode);
			}
			Exec(TEXT("r.BufferVisualizationTarget BaseColor"));
			AlbedoFrames = 0;
			Phase = EPhase::Albedo;
			PhaseAt = Age;
			return;
		}
		[[fallthrough]];
	case EPhase::Albedo:
		if (Phase == EPhase::Albedo)
		{
			// (two frames for DLSS to be off before the buffer view goes on, then a few so the view is surely the buffer's)
			if (++AlbedoFrames == 2)
				if (UGameViewportClient* V = World->GetGameViewport()) V->EngineShowFlags.SetVisualizeBuffer(true);
			if (AlbedoFrames < 6) return;
			Shot(M->Id + TEXT("_albedo.png"));
			Phase = EPhase::AlbedoWrite;
			return;
		}
		[[fallthrough]];
	case EPhase::AlbedoWrite:
		if (Phase == EPhase::AlbedoWrite)
		{
			if (!Written())
			{
				if (Age - PhaseAt > WriteTimeout) return Fail(TEXT("nothing written to ") + Pending);
				return;
			}
			Current->SetStringField(TEXT("albedo"), FPaths::GetCleanFilename(Pending));
			if (UGameViewportClient* V = World->GetGameViewport()) V->EngineShowFlags.SetVisualizeBuffer(false);
			RestoreDlss();
		}
		if (!bPathTrace || !M->bPath)
		{
			UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS lightref:%s fps %.1f (1%% low %.1f)"), *M->Id, Current->GetNumberField(TEXT("fps")), Current->GetNumberField(TEXT("fps_low1")));
			return Finish(true);
		}
		// The truth: the same view path traced, the world still while it gathers its samples.
		Exec(FString::Printf(TEXT("r.PathTracing.SamplesPerPixel %d"), Spp));
		Exec(TEXT("r.PathTracing.ProgressDisplay 0"));
		UGameplayStatics::SetGamePaused(this, true);
		PathParity(true);
		if (UGameViewportClient* V = World->GetGameViewport()) V->EngineShowFlags.SetPathTracing(true);
		PathFrames = 0;
		Phase = EPhase::Path;
		PhaseAt = Age;
		return;

	case EPhase::Path:
		++PathFrames;
		// (each drawn frame is one more sample until the count; a few more so the last is surely in)
		if (PathFrames < Spp + 24 && Age - PhaseAt < PathTimeout) return;
		Current->SetNumberField(TEXT("path_seconds"), Age - PhaseAt);
		Current->SetBoolField(TEXT("path_complete"), PathFrames >= Spp + 24);
		Shot(M->Id + TEXT("_path.png"));
		Phase = EPhase::PathWrite;
		return;

	case EPhase::PathWrite:
		if (!Written())
		{
			if (Age - PhaseAt > WriteTimeout) return Fail(TEXT("nothing written to ") + Pending);
			return;
		}
		Current->SetStringField(TEXT("path"), FPaths::GetCleanFilename(Pending));
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS lightref:%s fps %.1f (1%% low %.1f), path traced in %.0f s%s"), *M->Id,
			Current->GetNumberField(TEXT("fps")), Current->GetNumberField(TEXT("fps_low1")), Current->GetNumberField(TEXT("path_seconds")),
			Current->GetBoolField(TEXT("path_complete")) ? TEXT("") : TEXT(" (TIMED OUT before all its samples)"));
		return Finish(true);

	case EPhase::Walk:
	{
		// From, to "to" in WalkSeconds, held WalkHold, back, held WalkHold: a picture every WalkEvery.
		const double T = Age - PhaseAt;
		const double S = M->WalkSeconds, H = M->WalkHold;
		double A = 0.0;   // 0 at from, 1 at to
		if (T < S) A = T / S;
		else if (T < S + H) A = 1.0;
		else if (T < 2 * S + H) A = 1.0 - (T - S - H) / S;
		const FVector P = FMath::Lerp(M->From, M->WalkTo, A);
		const FVector L = FMath::Lerp(M->Look, M->WalkLookTo, A);
		PlaceCamera(ToWorld(M->Frame, P), ToWorld(M->Frame, L), M->Fov);
		static const int32 Burst = [] { int32 B = 1; FParse::Value(FCommandLine::Get(), TEXT("DIWalkBurst="), B); return B; }();   // (TEMP moving test, not committed: consecutive frames)
		if (T >= NextWalkShot || (WalkShot % Burst) != 0)
		{
			const FString Name = FString::Printf(TEXT("%s_walk_%03d.png"), *M->Id, WalkShot++);
			Pending = OutDir() / Name;
			FScreenshotRequest::RequestScreenshot(Pending, false, false);
			TArray<TSharedPtr<FJsonValue>> W = Current->GetArrayField(TEXT("walk"));
			TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetNumberField(TEXT("t"), T);
			E->SetNumberField(TEXT("along"), A);
			E->SetStringField(TEXT("file"), Name);
			W.Add(MakeShared<FJsonValueObject>(E));
			Current->SetArrayField(TEXT("walk"), W);
			if ((WalkShot % Burst) == 0) NextWalkShot += M->WalkEvery;
		}
		if (T < 2 * S + 2 * H) return;
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS lightref:%s walk, %d pictures"), *M->Id, WalkShot);
		return Finish(true);
	}

	default:
		return;
	}
}
