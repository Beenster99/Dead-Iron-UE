#include "Ground/GroundMemorySubsystem.h"

#include "Ground/GroundSyncComponent.h"
#include "Ground/DIGroundLookTest.h"
#include "Ground/MudSpray.h"
#include "Ground/RutPatch.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInstanceDynamic.h"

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
	InWorld.SpawnActor<AMudSpray>(AMudSpray::StaticClass(), FTransform::Identity, Params);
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
