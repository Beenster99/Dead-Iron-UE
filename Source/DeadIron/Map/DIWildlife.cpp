#include "Map/DIWildlife.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Map/DIEstate.h"
#include "Map/DIMaps.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sim/Map/EstateGround.h"
#include "Sim/Weather/EstateWeather.h"
#include "Sim/Wildlife/Wildlife.h"
#include "Weather/DIWeather.h"

static TAutoConsoleVariable<int32> CVarWildlife(
	TEXT("di.Wildlife"), 1, TEXT("Draw the map's wildlife (Docs/Wildlife.md): 1 on, 0 off."), ECVF_Default);

namespace
{
constexpr int32 MaxClouds = 4;
constexpr double CloudReach = 80.0;    // m from the camera that a midge spot gets its cloud
constexpr float MidgeLife = 7.0f;      // s

int32 Key(int32 Model, int32 Pose, int32 Variant) { return (Model * 16 + Pose) * 4 + Variant; }
}

ADIWildlife::ADIWildlife()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	bReplicates = false;
}

void ADIWildlife::BeginPlay()
{
	using namespace DeadIronSim;
	Super::BeginPlay();
	int32 Flag = 1;
	if (FParse::Value(FCommandLine::Get(), TEXT("-DIWildlife="), Flag) && Flag == 0) bOn = false;
	if (GetNetMode() == NM_DedicatedServer) bOn = false;   // (nobody to see them)
	if (!bOn) return;
	for (int32 I = 0; I < Models.Num(); ++I)
		if (Models[I].Mesh) ModelIndex.Add(Models[I].Name, I);
	const FString Path = FDIMaps::DataFile(this, WildlifeFile);
	Sim = std::make_shared<FWildlife>();
	std::string Err;
	if (!Sim->Load(TCHAR_TO_UTF8(*Path), &Err))
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] wildlife: none (%s: %s)"), *Path, UTF8_TO_TCHAR(Err.c_str()));
		Sim.reset();
		return;
	}
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] wildlife: %d groups, %d midge spots, %d skeins from %s; %d models"),
		int32(Sim->Groups().size()), int32(Sim->MidgeSpots().size()), int32(Sim->Skeins().size()), *Path, ModelIndex.Num());
}

void ADIWildlife::EndPlay(const EEndPlayReason::Type Reason)
{
	Sim.reset();
	Super::EndPlay(Reason);
}

UInstancedStaticMeshComponent* ADIWildlife::MakePart(UStaticMesh* Mesh)
{
	UInstancedStaticMeshComponent* Ism = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	Ism->SetMobility(EComponentMobility::Movable);
	Ism->SetupAttachment(RootComponent);
	Ism->SetStaticMesh(Mesh);
	Ism->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ism->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Ism->SetCanEverAffectNavigation(false);
	Ism->SetGenerateOverlapEvents(false);
	Ism->SetCastShadow(bShadows);
	Ism->bReceivesDecals = false;
	Ism->bAffectDistanceFieldLighting = false;
	Ism->bVisibleInRayTracing = false;
	Ism->NumCustomDataFloats = 1;   // the fade (M_DIWildlife's PerInstanceCustomData 0)
	Ism->RegisterComponent();
	AddInstanceComponent(Ism);
	return Ism;
}

int32 ADIWildlife::PartFor(int32 Model, int32 Pose, int32 Variant)
{
	using namespace DeadIronSim;
	const int32 K = Key(Model, Pose, Variant);
	if (const int32* Found = PartOf.Find(K)) return *Found;
	const EWildModel M = EWildModel(Model);
	const bool bBird = WildModelIsBird(M);
	auto NameOf = [&](int32 P, int32 V) {
		if (bBird) return FName(FString::Printf(TEXT("SM_Bird_%s_%s"), UTF8_TO_TCHAR(WildModelName(M)), UTF8_TO_TCHAR(BirdPoseName(EBirdPose(P)))));
		const FString Var = WildModelVariants(M) > 1 ? FString::Printf(TEXT("_%d"), V) : FString();
		return FName(FString::Printf(TEXT("SM_Beast_%s_%s%s"), UTF8_TO_TCHAR(WildModelName(M)), UTF8_TO_TCHAR(BeastPoseName(EBeastPose(P))), *Var));
	};
	// The pose asked for, or the nearest the model has (a lamb has no alert; a goose or a grouse no perch).
	const int32* Idx = ModelIndex.Find(NameOf(Pose, Variant));
	if (!Idx) Idx = ModelIndex.Find(NameOf(Pose, 0));
	if (!Idx) Idx = ModelIndex.Find(NameOf(bBird ? int32(EBirdPose::Glide) : int32(EBeastPose::Stand), Variant));
	if (!Idx) Idx = ModelIndex.Find(NameOf(bBird ? int32(EBirdPose::Glide) : int32(EBeastPose::Stand), 0));
	int32 Part = -1;
	if (Idx)
	{
		// Two poses falling back to the same model share its component.
		UStaticMesh* Mesh = Models[*Idx].Mesh;
		for (int32 I = 0; I < Parts.Num(); ++I)
			if (Parts[I] && Parts[I]->GetStaticMesh() == Mesh) Part = I;
		if (Part < 0)
		{
			Part = Parts.Add(MakePart(Mesh));
			PartXf.AddDefaulted();
			PartFade.AddDefaulted();
		}
	}
	PartOf.Add(K, Part);
	return Part;
}

void ADIWildlife::Tick(float DeltaSeconds)
{
	using namespace DeadIronSim;
	Super::Tick(DeltaSeconds);
	if (!Sim) return;
	UWorld* World = GetWorld();
	const bool bWanted = CVarWildlife.GetValueOnGameThread() != 0;
	const ADIEstate* Estate = ADIEstate::Find(this);
	const FEstateGround* Ground = Estate ? Estate->Ground() : nullptr;
	APlayerController* Local = World ? World->GetFirstPlayerController() : nullptr;
	if (!bWanted || !Ground || !Local || !Local->PlayerCameraManager)
	{
		for (UInstancedStaticMeshComponent* P : Parts)
			if (P && P->GetInstanceCount()) P->ClearInstances();
		for (UNiagaraComponent* C : Clouds)
			if (C) C->Deactivate();
		return;
	}

	// Everyone about: every player's pawn (on foot, or the truck or bike they drive), and how fast.
	std::vector<FWildObserver> People;
	FVector LocalFeet = FVector::ZeroVector;
	float LocalSpeed = 0.0f;
	if (AGameStateBase* Gs = World->GetGameState())
		for (APlayerState* Ps : Gs->PlayerArray)
		{
			APawn* Pawn = Ps ? Ps->GetPawn() : nullptr;
			if (!Pawn) continue;
			const FVector At = Pawn->GetActorLocation();
			FVector& Was = LastPos.FindOrAdd(Pawn, At);
			const float Speed = DeltaSeconds > 1e-4f ? float(FVector::Dist2D(At, Was) / 100.0 / DeltaSeconds) : 0.0f;
			Was = At;
			FWildObserver O;
			O.X = At.X / 100.0;
			O.Z = At.Y / 100.0;
			O.Y = At.Z / 100.0;
			O.Speed = FMath::Min(Speed, 60.0f);
			People.push_back(O);
			if (Pawn == Local->GetPawn())
			{
				LocalFeet = At;
				LocalSpeed = O.Speed;
			}
		}
	if (People.empty())
	{
		const FVector C = Local->PlayerCameraManager->GetCameraLocation();
		People.push_back(FWildObserver{C.X / 100.0, C.Z / 100.0, C.Y / 100.0, 0.0});
	}

	// The world: the ground, the clock and the weather.
	FWildWorld W;
	W.Height = [Ground](double X, double Z) { return Ground->Height(X, Z); };
	W.Type = [Ground](double X, double Z) { return Ground->HasTypes() ? Ground->TypeAt(X, Z) : -1; };
	double Now = World->GetTimeSeconds();
	FVector WindCm = FVector::ZeroVector;
	if (const ADIWeather* Wx = ADIWeather::Get(this))
	{
		Now = Wx->ServerSeconds();
		W.Hour = Wx->ClockHour();
		W.DayOfYear = Wx->GetClock().DayOfYear(EstateCalendar());
		const TorqueWeather::State& S = Wx->GetSkyWeather();
		W.Wind = S.Wind;
		W.Air = S.Air;
		W.Humidity = S.Humidity;
		W.Rain01 = Wx->Rain01Here();
		W.DayLight = Wx->GetDayLight();
		// (where it blows to: from WindFrom, degrees from north clockwise; north is -y in the level)
		const double To = FMath::DegreesToRadians(S.WindFrom + 180.0);
		WindCm = FVector(FMath::Sin(To), -FMath::Cos(To), 0.0) * FMath::Min(S.Wind, 4.0) * 50.0;
	}
	const FVector Cam = Local->PlayerCameraManager->GetCameraLocation();
	Sim->Update(Now, DeltaSeconds, People, W, Cam.X / 100.0, Cam.Z / 100.0, Cam.Y / 100.0);

	// Draw: every animal's instance where it is, in its pose, with its fade.
	for (TArray<FTransform>& X : PartXf) X.Reset();
	for (TArray<float>& F : PartFade) F.Reset();
	Nearest = 1e9f;
	for (const FWildDraw& D : Sim->Drawn())
	{
		const int32 Part = PartFor(int32(D.Model), int32(D.Pose), int32(D.Variant));
		if (Part < 0) continue;
		const float Sc = float(D.Scale) * FrameScale;
		const FRotator Rot(FMath::RadiansToDegrees(D.Pitch), FMath::RadiansToDegrees(D.Heading) + FrameYaw, FMath::RadiansToDegrees(D.Roll));
		PartXf[Part].Add(FTransform(Rot.Quaternion(), FVector(D.X * 100.0, D.Z * 100.0, D.Y * 100.0), FVector(Sc, Sc * FrameMirror, Sc)));
		PartFade[Part].Add(float(D.Fade));
		Nearest = FMath::Min(Nearest, float(FVector::Dist(Cam, FVector(D.X * 100.0, D.Z * 100.0, D.Y * 100.0)) / 100.0));
	}
	Drawn = 0;
	for (int32 I = 0; I < Parts.Num(); ++I)
	{
		UInstancedStaticMeshComponent* P = Parts[I];
		if (!P) continue;
		const TArray<FTransform>& Xf = PartXf[I];
		Drawn += Xf.Num();
		if (P->GetInstanceCount() != Xf.Num())
		{
			P->ClearInstances();
			if (Xf.Num()) P->AddInstances(Xf, false, true);
		}
		else if (Xf.Num())
			P->BatchUpdateInstancesTransforms(0, Xf, true, false, true);
		for (int32 K = 0; K < Xf.Num(); ++K) P->SetCustomDataValue(K, 0, PartFade[I][K], false);
		if (Xf.Num()) P->MarkRenderStateDirty();
	}

	UpdateMidges(Now, DeltaSeconds, Cam, LocalFeet, LocalSpeed, FWildlife::MidgeLevel(W), WindCm);

	if (Now - LogAt > 30.0 || Now < LogAt)
	{
		LogAt = Now;
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] wildlife: %d groups awake, %d animals, %d drawn (nearest %.0f m), midges %.2f"),
			Sim->AwakeGroups(), Sim->AnimalsAwake(), Drawn, Nearest, FWildlife::MidgeLevel(W));
	}
}

void ADIWildlife::UpdateMidges(double Now, float Dt, const FVector& Cam, const FVector& LocalFeet, float LocalSpeed, double Level, const FVector& Wind)
{
	using namespace DeadIronSim;
	if (!Midges) return;
	// Someone standing still by the water draws a cloud of their own after a little while.
	const bool bStill = LocalSpeed < 0.5f && !LocalFeet.IsZero();
	if (!bStill) StillSince = -1.0;
	else if (StillSince < 0.0) StillSince = Now;
	if (Now - CloudsAt > 0.5 || Now < CloudsAt)
	{
		CloudsAt = Now;
		std::vector<std::pair<double, double>> Near;
		if (Level > 0.05) Sim->MidgesNear(Cam.X / 100.0, Cam.Y / 100.0, CloudReach, MaxClouds, Near);
		TArray<FVector> Want;
		const ADIEstate* Estate = ADIEstate::Find(this);
		for (const auto& S : Near)
			Want.Add(FVector(S.first * 100.0, S.second * 100.0, Estate ? Estate->GroundZ(FVector(S.first * 100.0, S.second * 100.0, 0.0)) : Cam.Z - 170.0));
		const bool bOwn = Level > 0.3 && StillSince >= 0.0 && Now - StillSince > 4.0 && !Near.empty()
			&& FVector::Dist2D(LocalFeet, Want[0]) < 4000.0;
		if (bOwn && Want.Num() >= MaxClouds) Want.Pop();
		if (bOwn) Want.Add(FVector(LocalFeet.X, LocalFeet.Y, LocalFeet.Z - 90.0));   // (round them: the pawn's middle is ~90 cm up)
		while (Clouds.Num() < Want.Num())
		{
			UNiagaraComponent* C = UNiagaraFunctionLibrary::SpawnSystemAttached(Midges, RootComponent, NAME_None, FVector::ZeroVector,
				FRotator::ZeroRotator, EAttachLocation::KeepWorldPosition, false, false);
			if (!C) break;
			Clouds.Add(C);
			CloudAt.Add(FVector::ZeroVector);
		}
		for (int32 I = 0; I < Clouds.Num(); ++I)
		{
			UNiagaraComponent* C = Clouds[I];
			if (!C) continue;
			if (I < Want.Num())
			{
				CloudAt[I] = Want[I];
				C->SetWorldLocation(Want[I]);
				const bool bRound = bOwn && I == Want.Num() - 1;
				C->SetVariablePosition(TEXT("Origin"), Want[I]);
				C->SetVariableFloat(TEXT("Radius"), bRound ? 110.0f : 260.0f);
				C->SetVariableFloat(TEXT("Life"), MidgeLife);
				C->SetVariableFloat(TEXT("MidgeRate"), float((bRound ? 260.0 : 420.0) * Level / MidgeLife));
				if (!C->IsActive()) C->Activate(true);
			}
			else if (C->IsActive())
			{
				C->SetVariableFloat(TEXT("MidgeRate"), 0.0f);
				CloudAt[I] = FVector::ZeroVector;
				C->Deactivate();
			}
		}
	}
	for (int32 I = 0; I < Clouds.Num(); ++I)
		if (UNiagaraComponent* C = Clouds[I])
			if (C->IsActive())
			{
				C->SetVariableFloat(TEXT("Dt"), FMath::Min(Dt, 0.1f));
				C->SetVariableFloat(TEXT("Level"), float(Level));
				C->SetVariableVec3(TEXT("Wind"), Wind);
			}
}
