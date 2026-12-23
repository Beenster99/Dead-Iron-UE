#include "Ground/GroundMemorySubsystem.h"

#include "Weather/DIWeather.h"
#include "Game/DISaveGames.h"

#include "Ground/GroundSyncComponent.h"
#include "Ground/DIGroundLookTest.h"
#include "Ground/RutPatch.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Vehicle/DITruck.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInstanceDynamic.h"

FVector DIGround::SurfaceCentre(const APlayerController& PC)
{
	FVector Eye;
	FRotator Rotation;
	PC.GetPlayerViewPoint(Eye, Rotation);
	// Keep the same high-resolution ground under the vehicle in chase and cab.
	// Detached and distant cameras still need the surface at the viewer.
	const AActor* Target = PC.GetViewTarget();
	if (Target && !Target->IsA<ADITruck>()) Target = Target->GetAttachParentActor();
	if (Target && Target->IsA<ADITruck>() && FVector::DistSquared(Eye, Target->GetActorLocation()) <= FMath::Square(1500.0))
		return Target->GetActorLocation();
	return Eye;
}

namespace
{
// Deltas go at this rate (Hz): often enough that a rut appears under a guest's eyes as the truck
// makes it, rarely enough to keep the reliable channel light.
TAutoConsoleVariable<float> CVarGroundSendHz(TEXT("di.Ground.SendHz"), 30.f, TEXT("Rut deltas sent to clients per second."));
// A joiner's map comes in chunks of at most this many bytes, a few a tick.
constexpr size_t ChunkBytes = 16 * 1024;
} // namespace

UGroundMemorySubsystem* UGroundMemorySubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UGroundMemorySubsystem>() : nullptr;
}

void UGroundMemorySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Receiver = MakeUnique<DeadIronSim::FDigReceiver>(DigMap);
	// The grey-box yard: its pad's top is 5 cm up. The map's terrain replaces this.
	SurveyPtr = MakeShared<DeadIronSim::FFlatSurvey>(0.05, 2.0);
	// Ruts last (Docs/Ground.md "Deep mud"): the host's map goes in the saved game whole, as a joiner gets it
	// (DigWire's snapshot, one chunk: a rutted 8 m tile is about a kilobyte), and comes back with it.
	static bool bOnce = false;
	if (bOnce) return;
	bOnce = true;
	UDISaveGames::RegisterSection(TEXT("ground"),
		[](UWorld* W, TArray<uint8>& Bytes) {
			UGroundMemorySubsystem* Sub = Get(W);
			if (!Sub || !Sub->IsHost()) return;
			const std::vector<std::vector<uint8_t>> Chunks = DeadIronSim::DigWire::EncodeSnapshot(Sub->DigMap, size_t(1) << 30);
			if (Chunks.size() == 1) Bytes.Append(Chunks[0].data(), static_cast<int32>(Chunks[0].size()));
		},
		[](UWorld* W, const TArray<uint8>& Bytes) {
			UGroundMemorySubsystem* Sub = Get(W);
			if (!Sub || !Sub->IsHost() || Bytes.Num() == 0) return;
			DeadIronSim::FDigReceiver Loader(Sub->DigMap);
			if (!Loader.OnSnapshot(Bytes.GetData(), static_cast<size_t>(Bytes.Num())))
			{
				// (A save from an older wire version, or damaged: the ground as surveyed rather than half a map.)
				Sub->DigMap.Clear();
				UE_LOG(LogTemp, Warning, TEXT("DI GROUND: the saved ruts could not be read; the ground starts as surveyed."));
			}
			else
			{
				UE_LOG(LogTemp, Log, TEXT("DI GROUND: loaded %d rutted tiles from the save."), Sub->DigMap.Size());
			}
			// (Anything the load left in the outbox is not news to anyone: a joiner gets the map whole.)
			Sub->DigMap.Outbox.clear();
		});
}

void UGroundMemorySubsystem::Deinitialize()
{
	if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this)) Trucks->SetDig(nullptr);
	Listeners.Reset();
	Receiver.Reset();
	Super::Deinitialize();
}

void UGroundMemorySubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// The host's trucks press and read the real map; a client's copy is only drawn.
	if (IsHost())
		if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this)) Trucks->SetDig(&DigMap);
	if (InWorld.GetNetMode() == NM_DedicatedServer) return;
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	InWorld.SpawnActor<ARutPatch>(ARutPatch::StaticClass(), FTransform::Identity, Params);
	// (The mud a wheel flings is Mud/DIMudSubsystem's: Docs/Mud.md.)
	ADIGroundLookTest::StartIfAsked(&InWorld);
}

bool UGroundMemorySubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UGroundMemorySubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGroundMemorySubsystem, STATGROUP_Tickables);
}

void UGroundMemorySubsystem::SetSurvey(TSharedPtr<DeadIronSim::IGroundSurvey> InSurvey)
{
	if (InSurvey)
	{
		SurveyPtr = MoveTemp(InSurvey);
		bLevelSurvey = true;
	}
	DigMap.bWiped = true; // the drawing reads its window again
}

void UGroundMemorySubsystem::SetWorn(TSharedPtr<const DeadIronSim::IWornGround> InWorn)
{
	// (The map keeps a plain pointer: held here for as long as the map reads it.)
	DigMap.SetWorn(InWorn.Get());
	WornPtr = MoveTemp(InWorn);
}

void UGroundMemorySubsystem::WearWornGround()
{
	if (!DigMap.Worn()) return;
	const ADIWeather* Wx = ADIWeather::Get(this);
	if (!Wx) return;
	const int32 Level = DeadIronSim::FDigMap::WornLevelOf(Wx->GetState().Open, DigMap.WornWet());
	if (Level != DigMap.WornWet()) DigMap.SetWornWet(Level);
}

void UGroundMemorySubsystem::AddGroundMaterial(UMaterialInstanceDynamic* Material)
{
	if (!Material) return;
	GroundMaterials.RemoveAll([](const TWeakObjectPtr<UMaterialInstanceDynamic>& M) { return !M.IsValid(); });
	GroundMaterials.AddUnique(Material);
	if (UTexture* Tex = RutTex.Get()) Material->SetTextureParameterValue(TEXT("RutTex"), Tex);
	if (UTexture* Tex = WetTex.Get()) Material->SetTextureParameterValue(TEXT("WetTex"), Tex);
}

void UGroundMemorySubsystem::SetWetTexture(UTexture* Tex)
{
	WetTex = Tex;
	if (!Tex) return;
	for (const TWeakObjectPtr<UMaterialInstanceDynamic>& M : GroundMaterials)
		if (UMaterialInstanceDynamic* Mid = M.Get()) Mid->SetTextureParameterValue(TEXT("WetTex"), Tex);
}

void UGroundMemorySubsystem::SetRutTexture(UTexture* Tex)
{
	RutTex = Tex;
	if (!Tex) return;
	for (const TWeakObjectPtr<UMaterialInstanceDynamic>& M : GroundMaterials)
		if (UMaterialInstanceDynamic* Mid = M.Get()) Mid->SetTextureParameterValue(TEXT("RutTex"), Tex);
}

void UGroundMemorySubsystem::SettleWorkedGround()
{
	// Churned ground firms up again as it dries: a fully worked patch takes about WorkDryHours game hours
	// of ordinary weather (faster in sun and wind), and none while it rains. Sent as whole steps, a few at a time.
	static constexpr double WorkDryHours = 8.0;
	const ADIWeather* Wx = ADIWeather::Get(this);
	if (!Wx) return;
	const double Hour = Wx->ClockHour();
	if (SettleClock < 0.0)
	{
		SettleClock = Hour;
		return;
	}
	const double Hours = FMath::Fmod(Hour - SettleClock + 48.0, 24.0);
	SettleClock = Hour;
	if (Hours > 1.0) return; // a jump of the clock (a save loaded, the time set): not weather
	const DeadIronSim::FWeatherNow Now = Wx->GetNow();
	const double Dry = FMath::Clamp(1.0 - 2.5 * Now.Rain, 0.0, 1.0) * (0.6 + 0.4 * FMath::Clamp((double)Wx->GetDayLight(), 0.0, 1.0));
	SettleOwed += Hours * Dry * 255.0 / WorkDryHours;
	if (SettleOwed < 4.0) return;
	const int32 Steps = FMath::Min(255, FMath::FloorToInt(SettleOwed));
	SettleOwed -= Steps;
	DigMap.Settle(Steps);
}

bool UGroundMemorySubsystem::IsHost() const
{
	const UWorld* World = GetWorld();
	return World && World->GetNetMode() != NM_Client;
}

void UGroundMemorySubsystem::NewGame()
{
	if (IsHost()) DigMap.Clear();
}

void UGroundMemorySubsystem::AddListener(UGroundSyncComponent* Sync)
{
	Listeners.AddUnique(Sync);
}

void UGroundMemorySubsystem::RemoveListener(UGroundSyncComponent* Sync)
{
	Listeners.Remove(Sync);
}

TArray<TArray<uint8>> UGroundMemorySubsystem::EncodeSnapshot() const
{
	TArray<TArray<uint8>> Out;
	for (const std::vector<uint8_t>& Chunk : DeadIronSim::DigWire::EncodeSnapshot(DigMap, ChunkBytes))
		Out.Emplace(Chunk.data(), static_cast<int32>(Chunk.size()));
	return Out;
}

bool UGroundMemorySubsystem::ReceiveSnapshot(const TArray<uint8>& Bytes)
{
	return !IsHost() && Receiver->OnSnapshot(Bytes.GetData(), static_cast<size_t>(Bytes.Num()));
}

bool UGroundMemorySubsystem::ReceiveDelta(const TArray<uint8>& Bytes)
{
	return !IsHost() && Receiver->OnDelta(Bytes.GetData(), static_cast<size_t>(Bytes.Num())) && !Receiver->NeedsMap();
}

void UGroundMemorySubsystem::Tick(float DeltaTime)
{
	if (!IsHost()) return;
	SettleWorkedGround();
	WearWornGround();
	// Deep mud slumps toward its angle of rest, wetter lower (Docs/Ground.md "Deep mud"): eight tiles each
	// tenth of a second (~0.1 ms), the ground's softness (weather in) from the trucks' own ground.
	SlumpClock += DeltaTime;
	if (SlumpClock >= 0.1 && DigMap.UnsettledCount() > 0)
	{
		SlumpClock = 0.0;
		if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this)) DigMap.Slump(Trucks->GroundAround(0.0), 8);
	}
	SendClock += DeltaTime;
	const float Hz = FMath::Max(1.f, CVarGroundSendHz.GetValueOnGameThread());
	if (SendClock < 1.0 / Hz) return;
	SendClock = 0.0;
	if (DigMap.Outbox.empty()) return;
	// Taken even with nobody listening, so the outbox never grows; a joiner gets the map whole.
	const std::vector<uint8_t> Delta = DeadIronSim::DigWire::TakeDelta(DigMap);
	const TArray<uint8> Bytes(Delta.data(), static_cast<int32>(Delta.size()));
	Listeners.RemoveAll([](const TWeakObjectPtr<UGroundSyncComponent>& L) { return !L.IsValid(); });
	for (const TWeakObjectPtr<UGroundSyncComponent>& L : Listeners) L->SendDelta(Bytes);
}
