#include "Bike/DIBikeSubsystem.h"

#include "Bike/DIBike.h"
#include "Bike/DIBikeTest.h"
#include "Bike/DIBikeHands.h"
#include "Game/DICharacter.h"
#include "Bike/DIBikePhysics.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIBike, Log, All);

namespace DIBikeSubsystemDetail
{
const FName LeanToTag(TEXT("DIBikeLeanTo"));


} // namespace DIBikeSubsystemDetail
using namespace DIBikeSubsystemDetail;

UDIBikeSubsystem* UDIBikeSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIBikeSubsystem>() : nullptr;
}

bool UDIBikeSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDIBikeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadPlaces();
}

void UDIBikeSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld(); W && SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
	DIBikePhysics::UnregisterCallback(GetWorld(), Callback);
	Callback = nullptr;
	Super::Deinitialize();
}

void UDIBikeSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Callback = DIBikePhysics::RegisterCallback(&InWorld, this);
	// Every player's hands by the bikes (each machine: the owner's says what the keys do).
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) {
		if (Cast<ADICharacter>(A)) Arrived.Add(A);
	}));
	for (TActorIterator<ADICharacter> It(&InWorld); It; ++It) Arrived.Add(*It);
	// (The shed's props, the lean-to's marker among them, are in the level; the trucks' ground is ready a moment on.)
	StandAt = 2.f;
	// The ride check (-DIBikeTest, Tools/bike_test.ps1).
	ADIBikeTest::StartIfAsked(&InWorld);
}

TStatId UDIBikeSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIBikeSubsystem, STATGROUP_Tickables); }

void UDIBikeSubsystem::Register(ADIBike* Bike)
{
	if (Bike) Bikes.AddUnique(Bike);
}

void UDIBikeSubsystem::Unregister(ADIBike* Bike)
{
	Bikes.Remove(Bike);
	FScopeLock L(&StepLock);
	Stepping.Remove(Bike);
}

void UDIBikeSubsystem::Tick(float DeltaTime)
{
	UWorld* W = GetWorld();
	if (!W) return;
	{
		FScopeLock L(&StepLock);
		Stepping.Reset();
		for (ADIBike* B : Bikes)
			if (IsValid(B) && B->UsesBody()) Stepping.Add(B);
	}
	if (Arrived.Num())
	{
		TArray<TWeakObjectPtr<AActor>> Now = MoveTemp(Arrived);
		Arrived.Reset();
		for (const TWeakObjectPtr<AActor>& A : Now)
			if (AActor* P = A.Get(); P && !UDIBikeHands::Of(P))
			{
				UDIBikeHands* H = NewObject<UDIBikeHands>(P, TEXT("BikeHands"));
				P->AddInstanceComponent(H);
				H->RegisterComponent();
			}
	}
	if (W->GetNetMode() == NM_Client || bStood) return;
	// No bikes on a level that asks for none (-DINoBikes), nor in the hands-off tests that don't ride them.
	static const bool bNone = FParse::Param(FCommandLine::Get(), TEXT("DINoBikes"));
	if (bNone) return;
	StandAt -= DeltaTime;
	if (StandAt <= 0.f) HostStandLeanTo();
}

void UDIBikeSubsystem::PhysicsSubstep(double Dt)
{
	UWorld* W = GetWorld();
	if (!W || Dt <= 0.0) return;
	FScopeLock L(&StepLock);
	const bool bGuest = W->GetNetMode() == NM_Client;
	for (const TWeakObjectPtr<ADIBike>& Wb : Stepping)
	{
		ADIBike* B = Wb.Get();
		if (!B) continue;
		if (bGuest) B->GuestSubstep();
		else if (!W->IsPaused()) B->PhysicsSubstep(Dt);
	}
}

bool UDIBikeSubsystem::LoadPlaces()
{
	FString Text;
	TSharedPtr<FJsonObject> J;
	const FString Path = FPaths::ProjectDir() / TEXT("Data/Bikes/places.json");
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J) return false;
	const TSharedPtr<FJsonObject>* L = nullptr;
	if (!J->TryGetObjectField(TEXT("leanTo"), L)) return false;
	const double Spacing = (*L)->GetNumberField(TEXT("spacing"));
	const TArray<TSharedPtr<FJsonValue>>* Ids = nullptr;
	if (!(*L)->TryGetArrayField(TEXT("bikes"), Ids)) return false;
	TArray<FString> All;
	for (const TSharedPtr<FJsonValue>& V : *Ids) All.Add(V->AsString());
	// (M4) The person's bought bikes, after the repo's own: Data/Bikes/Bought/places.json "bikes" (on their PC only,
	// written by Tools/bikes/bought/install.py), each only if its ride is there.
	{
		FString BText;
		TSharedPtr<FJsonObject> B;
		const TArray<TSharedPtr<FJsonValue>>* BIds = nullptr;
		if (FFileHelper::LoadFileToString(BText, *(FPaths::ProjectDir() / TEXT("Data/Bikes/Bought/places.json"))) &&
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(BText), B) && B && B->TryGetArrayField(TEXT("bikes"), BIds))
			for (const TSharedPtr<FJsonValue>& V : *BIds)
				if (FPaths::FileExists(FPaths::ProjectDir() / TEXT("Data/Bikes/Bought") / V->AsString() / TEXT("ride.json"))) All.AddUnique(V->AsString());
	}
	const int32 N = All.Num();
	Places.Reset();
	for (int32 I = 0; I < N; ++I)
	{
		FPlace P;
		P.Id = FName(*All[I]);
		P.Local = FVector(0.0, (I - (N - 1) * 0.5) * Spacing, 0.0);
		P.Yaw = 0.f;
		Places.Add(P);
	}
	bPlaces = N > 0;
	return bPlaces;
}

bool UDIBikeSubsystem::ShedFrame(FTransform& Out) const
{
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		if (It->ActorHasTag(LeanToTag))
		{
			Out = FTransform(FRotator(0.f, It->GetActorRotation().Yaw, 0.f), It->GetActorLocation());
			return true;
		}
	return false;
}

bool UDIBikeSubsystem::LeanToPlace(FName Id, FVector& At, float& YawDeg) const
{
	FTransform F;
	if (!bPlaces || !ShedFrame(F)) return false;
	for (const FPlace& P : Places)
		if (P.Id == Id)
		{
			At = F.TransformPosition(P.Local);
			YawDeg = F.Rotator().Yaw + P.Yaw;
			return true;
		}
	return false;
}

bool UDIBikeSubsystem::LeanToBox(FBox& Out) const
{
	FTransform F;
	if (!ShedFrame(F)) return false;
	// Under its roof (Tools/upgrades/blender_kit_models.py bike_lean_to: 2.7 m out from the wall, 6 m along it, 2.15 m
	// up at its low edge): the marker stands 1.25 m out from the wall in the middle of it (Data/Shed/layout.json).
	Out = FBox(ForceInit);
	for (const double X : {-125.0, 145.0})
		for (const double Y : {-300.0, 300.0})
			for (const double Z : {-20.0, 240.0}) Out += F.TransformPosition(FVector(X, Y, Z));
	return true;
}

ADIBike* UDIBikeSubsystem::HostSpawn(FName Id, const FVector& At, float YawDeg)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client) return nullptr;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	P.bDeferConstruction = true;
	// (The bike's nose is its actor's -Y: a heading for the nose is the actor's yaw less 90.)
	const FTransform T(FRotator(0.f, YawDeg + 90.f, 0.f), At);
	ADIBike* B = W->SpawnActor<ADIBike>(ADIBike::StaticClass(), T, P);
	if (!B) return nullptr;
	B->BikeId = Id;
	B->FinishSpawning(T);
	B->PlaceAt(At, YawDeg);
	UE_LOG(LogDIBike, Log, TEXT("DI BIKE: %s stood at %s facing %.0f"), *Id.ToString(), *At.ToString(), YawDeg);
	return B;
}

void UDIBikeSubsystem::HostStandLeanTo()
{
	bStood = true;
	for (const FPlace& P : Places)
	{
		FVector At;
		float Yaw = 0.f;
		if (!LeanToPlace(P.Id, At, Yaw))
		{
			UE_LOG(LogDIBike, Log, TEXT("DI BIKE: no bike lean-to on this level (no actor tagged %s): no bikes stood"), *LeanToTag.ToString());
			return;
		}
		bool bThere = false;
		for (ADIBike* B : Bikes)
			bThere = bThere || (IsValid(B) && B->BikeId == P.Id);
		if (!bThere) HostSpawn(P.Id, At, Yaw);
	}
}

bool UDIBikeSubsystem::HostSendHome(ADIBike* Bike)
{
	if (!Bike || Bike->HasRider()) return false;
	FVector At;
	float Yaw = 0.f;
	if (!LeanToPlace(Bike->BikeId, At, Yaw)) return false;
	Bike->PlaceAt(At, Yaw);
	Bike->FillUp();
	return true;
}

ADIBike* UDIBikeSubsystem::InReach(const FVector& Where) const
{
	ADIBike* Best = nullptr;
	double BestD = TNumericLimits<double>::Max();
	for (ADIBike* B : Bikes)
	{
		if (!IsValid(B) || !B->InReach(Where)) continue;
		const double D = FVector::DistSquared(B->GetActorLocation(), Where);
		if (D < BestD)
		{
			BestD = D;
			Best = B;
		}
	}
	return Best;
}
