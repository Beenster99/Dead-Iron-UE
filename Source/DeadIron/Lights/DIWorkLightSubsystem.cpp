#include "Lights/DIWorkLightSubsystem.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Lights/DIWorkLight.h"
#include "Lights/DIWorkLightHands.h"
#include "Lights/DIWorkLightTest.h"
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

void UDIWorkLightSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	ADIWorkLight::Kinds();   // (read now, not on the first look)
	if (InWorld.GetNetMode() == NM_Client) return;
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
		FVector At(S.X, S.Y, S.Z);
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkLightStand), false);
		if (World.LineTraceSingleByChannel(Hit, At + FVector(0, 0, 150), At - FVector(0, 0, 150), ECC_WorldStatic, Q)) At.Z = Hit.ImpactPoint.Z;
		At.Z += ADIWorkLight::FloorLift;
		if (ADIWorkLight* L = ADIWorkLight::SpawnKind(&World, FName(UTF8_TO_TCHAR(S.Kind.c_str())), At, float(S.Yaw), bOn))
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
