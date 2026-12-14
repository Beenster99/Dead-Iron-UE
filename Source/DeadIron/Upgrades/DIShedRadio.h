// The workshop radio (the "radio" upgrade; the person, 2026-12-03: "Replace the weather glass and wireless
// upgrades with an actual radio (from torque shed0 with streaming internet channels) - add radio sound slider
// to settings"). Ported from Torque Shed's ATorqueShedRadio: it stands on the shed_radio prop (Data/Upgrades/
// layout_upgrades.json), and plays SomaFM's internet stations, each machine streaming and decoding the MP3
// itself (Sim/Radio/RadioStream, minimp3). Whether it is on and which station is the team's (ADIUpgradeState),
// so everyone hears the same; no signal and it hisses. Its volume is the Radio slider (FDISettings::Radio).
//
// Not the engine's media player: closing one while a station is still starting blocked the game thread (Torque
// Shed build 134 froze the whole PC). Changing station here only drops a download; nothing waits on the network.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HAL/CriticalSection.h"
#include "DIShedRadio.generated.h"

class IHttpRequest;
class UAudioComponent;
class USoundWaveProcedural;
class UTextRenderComponent;
namespace DeadIronRadio { class FIcyMp3Decoder; }

namespace DIShedRadio
{
struct FStation
{
	FString Name, Genre, Url;
};
// The stations it tunes to, in dial order (SomaFM's: listener supported and free to listen to).
const TArray<FStation>& Stations();
}

// The stream's mailbox: the HTTP thread writes what comes, the game thread takes it each frame.
struct FDIRadioPipe
{
	FCriticalSection Lock;
	TArray<uint8> Bytes;
	int32 MetaInt = -1;   // the stream's "icy-metaint" (-1: not heard yet)
	int64 Total = 0;      // bytes so far
	bool bEnded = false;
	bool bOverflow = false;
};

UCLASS(NotPlaceable)
class ADIShedRadio : public AActor
{
	GENERATED_BODY()

public:
	ADIShedRadio();
	// Every machine: the radio on Prop (made once, attached to it).
	static ADIShedRadio* MakeOn(AActor* Prop);
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Why) override;
	virtual void Tick(float DeltaSeconds) override;

	// "Groove Salad: Ambient and downtempo", then the song (or "Tuning in...", "No signal"); "Off" when off.
	FString NowPlaying() const;
	bool IsLive() const { return bLive; }
	AActor* Prop() const { return On.Get(); }

private:
	TWeakObjectPtr<AActor> On;
	UPROPERTY(Transient) USoundWaveProcedural* MusicWave = nullptr;
	UPROPERTY(Transient) UAudioComponent* Speaker = nullptr;
	UPROPERTY(Transient) USoundWaveProcedural* HissWave = nullptr;
	UPROPERTY(Transient) UAudioComponent* Hiss = nullptr;
	UPROPERTY(Transient) UTextRenderComponent* Display = nullptr;
	float SpeakerVolume = -1.0f;

	FString Sig;
	int32 Station = 0;
	bool bOn = false;
	FString Status, Title, Shown;
	double TunedAt = 0.0, RetryAt = 0.0, ConnectAt = 0.0, StarvedAt = 0.0;
	bool bLive = false;
	uint32 HissSeed = 12345;
	float HissLow = 0.0f;
	uint64 HissAt = 0;   // where in the recorded hiss
	TSharedPtr<FDIRadioPipe, ESPMode::ThreadSafe> Pipe;
	TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> StreamRequest;
	TSharedPtr<DeadIronRadio::FIcyMp3Decoder> Decoder;

	void Sync();
	void Tune();
	void StopAll();
	void Fail(const TCHAR* Why);
	void UpdateLooks();
	void FeedHiss(float Dt);
	void Connect();
	void Pump();
	void StopStream();
};
