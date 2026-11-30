#include "Lights/DIWorkLightSubsystem.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Lights/DIWorkLight.h"
#include "Lights/DIWorkLightHands.h"
#include "Lights/DIWorkLightTest.h"
#include "Lights/DIWorkPower.h"
#include "Game/DISaveGames.h"
#include "Vehicle/DITruck.h"
#include "Lights/WorkLights.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Net/DISession.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Vehicle/SimJson.h"

UDIWorkLightSubsystem* UDIWorkLightSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIWorkLightSubsystem>() : nullptr;
}

bool UDIWorkLightSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDIWorkLightSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIWorkLightSubsystem, STATGROUP_Tickables); }

bool UDIWorkLightSubsystem::Wanted()
{
	if (!UDISession::IsTestRun()) return true;
	const TCHAR* Cmd = FCommandLine::Get();
	FString Shots;
	return FParse::Param(Cmd, TEXT("DIWorkLightTest")) || FParse::Value(Cmd, TEXT("DIHelpShots="), Shots) || FParse::Param(Cmd, TEXT("DIHelpShots"))
		|| FParse::Param(Cmd, TEXT("DIPropCheck"));
}

FString UDIWorkLightSubsystem::MapOf(const UWorld* World)
{
	if (!World) return FString();
	return UWorld::RemovePIEPrefix(World->GetPackage()->GetName());
}

void UDIWorkLightSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	static bool bOnce = false;
	if (bOnce) return;
	bOnce = true;
	UDISaveGames::RegisterSection(TEXT("worklights"),
		[](UWorld* W, TArray<uint8>& Bytes) {
			if (UDIWorkLightSubsystem* Sub = Get(W))
			{
				const FTCHARToUTF8 T(*Sub->SaveText());
				Bytes.Append(reinterpret_cast<const uint8*>(T.Get()), T.Length());
			}
		},
		[](UWorld* W, const TArray<uint8>& Bytes) {
			if (UDIWorkLightSubsystem* Sub = Get(W))
			{
				const FUTF8ToTCHAR T(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
				Sub->HostLoad(FString(T.Length(), T.Get()));
			}
		});
}

void UDIWorkLightSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	ADIWorkLight::Kinds();   // (read now, not on the first look)
	ADIWorkPower::Rules();
	if (InWorld.GetNetMode() == NM_Client) return;
	// The level's power: the shed's sockets and its generator (every level; it costs nothing without lights).
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	InWorld.SpawnActor<ADIWorkPower>(ADIWorkPower::StaticClass(), FTransform::Identity, SP);
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { Arrived.Add(A); }));
	for (TActorIterator<ADICharacter> It(&InWorld); It; ++It) Arrived.Add(*It);
	ADIWorkLightTest::StartIfAsked(&InWorld);
}

void UDIWorkLightSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
	Super::Deinitialize();
}

void UDIWorkLightSubsystem::Tick(float)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client) return;
	// (On the first tick, once the level's floors are all there.)
	// In a game they are the shed's "Work lights" upgrade (Data/Upgrades/upgrades.json): stood once the team
	// owns it, a saved game's too. A hands-off test run has them from the start, as its checks expect.
	if (!bStood)
	{
		const UDIUpgradeSubsystem* Up = UDIUpgradeSubsystem::Get(this);
		if (!Wanted()) bStood = true;
		else if (UDISession::IsTestRun() || (Up && Up->Owns(TEXT("work_lights"))))
		{
			bStood = true;
			StandLights(*W);
		}
	}
	if (!PendingLoad.IsEmpty() && (bStood || !bPowerLoaded))
	{
		const FString T = MoveTemp(PendingLoad);
		PendingLoad.Reset();
		HostLoad(T);
	}
	if (Arrived.Num() == 0) return;
	TArray<TWeakObjectPtr<AActor>> Now = MoveTemp(Arrived);
	Arrived.Reset();
	for (const TWeakObjectPtr<AActor>& A : Now)
	{
		ADICharacter* P = Cast<ADICharacter>(A.Get());
		if (!P || P->FindComponentByClass<UDIWorkLightHands>()) continue;
		UDIWorkLightHands* H = NewObject<UDIWorkLightHands>(P, TEXT("WorkLightHands"));
		P->AddInstanceComponent(H);
		H->RegisterComponent();
	}
}

void UDIWorkLightSubsystem::StandLights(UWorld& World)
{
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Lights/placed.json"));
	DeadIronSim::Json J;
	DeadIronLights::Placed Placed;
	std::string Err;
	if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err) || !DeadIronLights::ReadPlaced(J, Placed, &Err))
	{
		UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] work lights: can't read %s: %s"), *Path, UTF8_TO_TCHAR(Err.c_str()));
		return;
	}
	const FString Map = MapOf(&World);
	const std::vector<DeadIronLights::Spot>* Spots = Placed.Of(TCHAR_TO_UTF8(*Map));
	if (!Spots)
	{
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: none on %s"), *Map);
		return;
	}
	// The help's pictures show them lit.
	FString Shots;
	const bool bOn = FParse::Value(FCommandLine::Get(), TEXT("DIHelpShots="), Shots) || FParse::Param(FCommandLine::Get(), TEXT("DIHelpShots"));
	for (const DeadIronLights::Spot& S : *Spots)
	{
		// On the shed's floor: traced down from 1.5 m over the spot (its z is the floor's, in case the trace misses).
		// (A baked map's shed is carried to its own yard at load: its lights with it.)
		double X = S.X, Y = S.Y, Z = S.Z, Yaw = S.Yaw;
		ADIWorkPower::CarryToYard(&World, X, Y, Z, Yaw);
		FVector At(X, Y, Z);
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkLightStand), false);
		if (World.LineTraceSingleByChannel(Hit, At + FVector(0, 0, 150), At - FVector(0, 0, 150), ECC_WorldStatic, Q)) At.Z = Hit.ImpactPoint.Z;
		At.Z += ADIWorkLight::FloorLift;
		if (ADIWorkLight* L = ADIWorkLight::SpawnKind(&World, FName(UTF8_TO_TCHAR(S.Kind.c_str())), At, float(Yaw), bOn))
		{
			Stood.Add(L);
			UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: the %s stands at %s"), *L->Label(), *At.ToCompactString());
		}
	}
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: %d on %s"), Stood.Num(), *Map);
}

TArray<ADIWorkLight*> UDIWorkLightSubsystem::Lights() const
{
	TArray<ADIWorkLight*> Out;
	for (const TWeakObjectPtr<ADIWorkLight>& L : Stood)
		if (L.IsValid()) Out.Add(L.Get());
	return Out;
}

// ---- the save ----

FString UDIWorkLightSubsystem::SaveText() const
{
	// One light a line: "light <kind> x y z yaw tilt on riding" (in the order they were stood), then the generators.
	FString Out;
	for (const TWeakObjectPtr<ADIWorkLight>& W : Stood)
	{
		const ADIWorkLight* L = W.Get();
		if (!L) continue;
		const FVector P = L->GetActorLocation();
		Out += FString::Printf(TEXT("light %s %.1f %.1f %.1f %.2f %.1f %d %d\n"), *L->Kind().ToString(), P.X, P.Y, P.Z,
			L->GetActorRotation().Yaw, L->TiltDeg(), L->IsOn() ? 1 : 0, L->RidesOn() ? 1 : 0);
	}
	if (const ADIWorkPower* Pw = ADIWorkPower::Find(GetWorld())) Out += Pw->SaveText();
	return Out;
}

void UDIWorkLightSubsystem::HostLoad(const FString& Text)
{
	UWorld* W = GetWorld();
	if (!W) return;
	// The generators' tanks now (ADIWorkPower waits for its generator itself).
	if (!bPowerLoaded)
		if (ADIWorkPower* Pw = ADIWorkPower::Find(W))
		{
			bPowerLoaded = true;
			Pw->HostLoad(Text);
		}
	// The lights once they stand (the team owns them once its upgrades are loaded, or they never stand).
	if (!bStood || !bPowerLoaded)
	{
		PendingLoad = Text;
		return;
	}
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	TArray<ADIWorkLight*> Free = Lights();
	int32 N = 0;
	for (const FString& Line : Lines)
	{
		TArray<FString> F;
		Line.ParseIntoArrayWS(F);
		if (F.Num() != 9 || F[0] != TEXT("light")) continue;
		const FName Kind(*F[1]);
		ADIWorkLight** Hit = Free.FindByPredicate([Kind](const ADIWorkLight* L) { return L->Kind() == Kind; });
		if (!Hit) continue;
		ADIWorkLight* L = *Hit;
		Free.Remove(L);
		const FVector At(FCString::Atof(*F[2]), FCString::Atof(*F[3]), FCString::Atof(*F[4]));
		const float Yaw = FCString::Atof(*F[5]);
		L->HostSetTilt(FCString::Atof(*F[6]));
		L->HostSwitch(FCString::Atoi(*F[7]) != 0);
		// On a truck when saved: back on her (she's back where she was saved), else on the ground there.
		ADITruck* T = nullptr;
		if (FCString::Atoi(*F[8]) != 0)
		{
			FHitResult Hit2;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkLightLoadSave), false, L);
			if (W->LineTraceSingleByChannel(Hit2, At + FVector(0, 0, 30), At - FVector(0, 0, 60), ECC_Visibility, Q)) T = Cast<ADITruck>(Hit2.GetActor());
		}
		if (T) L->HostLoadOn(T, At, Yaw);
		else L->HostLay(At, Yaw);
		++N;
	}
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: %d back where they were saved"), N);
}
