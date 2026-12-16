// A player's paper map and CB (Docs/Director.md): added to every player controller by the host's
// UDIDirectorSubsystem, so it is with the player on foot and in a seat alike.
//
// The owner's machine: the Map key (M, or the pad's D-pad down on foot; rebindable in Settings > Key
// bindings) opens the paper map (Chart/SDIChart), with the CB beside it while they are at a set (in any
// cab, or by the shed's set by the noticeboard). At the shed's set, looking at it, Interact opens it too.
// A call heard while at a set comes up on the prompt band for a few seconds.
// What is picked on the panel goes to the host (call back, take a bearing, answer and take the job, a
// pencil mark), which checks it and says back what happened.
// Holding the talk key (Caps Lock) at a set talks to the despatcher (Radio/DIDespatcher, Docs/Despatcher.md):
// the microphone's words go to the host (ServerTalkChunk, ServerTalkEnd), whose line to Despatch hears them,
// answers and sends her voice to every player at a set (HostVoice -> ClientVoice), each through their own
// set's CB filter. So every player in co-op talks to her and hears her, with the keys on the host's PC only.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Radio/DIDespatcher.h"
#include "DIRadioHands.generated.h"

class APlayerController;
class USoundWaveProcedural;
class APawn;
class ADIRadioState;
struct FDIRadioCall;

// A voice on its way down to a player's set (the host).
struct FDIVoiceOut
{
	int32 Id = 0;
	TArray<uint8> Bytes;
	int32 Sent = 0;
	float Weak = 0.f;
};

UCLASS(ClassGroup = (DeadIron))
class UDIRadioHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIRadioHands();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	static UDIRadioHands* Of(const APlayerController* PC);

	// The owner's machine.
	void OpenChart();
	void CloseChart();
	bool IsChartUp() const;
	// Whether they are at a CB now (in a cab, or by the shed's set).
	bool AtSet() const;
	bool InCabAway() const;
	APawn* Pawn() const;
	// The panel's buttons.
	void CallBack(int32 Deal) { ServerCallBack(Deal); }
	void Bearing(int32 Deal) { ServerBearing(Deal); }
	void Take(int32 Deal) { ServerTake(Deal); }
	void Pencil(float X, float Z) { ServerPencil(X, Z); }
	// The last thing the host said back (the panel shows it).
	const FString& LastSaid() const { return Said; }
	// A line on the prompt band for a while (the owner's machine).
	void Show(const FString& Line, float Seconds);

	// The host's line to Despatch (Radio/DIDespatcher) to this player: a line on their prompt band, a voice
	// for their set's speaker (16 kHz mu-law, sent a little at a time), their question answered (or turned
	// away), and who they're put through to ("" Despatch).
	void HostLine(const FString& Line, float Seconds) { ClientLine(Line, Seconds); }
	void HostVoice(int32 Id, const TArray<uint8>& MuLaw, float Weak);
	void HostAnswered() { ClientAnswered(); }
	void HostCallerMode(const FString& Name) { ClientCallerMode(Name); }
	// How fast a voice crosses the network each way (bytes a second: about three times as fast as it plays).
	static constexpr int32 VoiceBytesPerSecond = 48000;
	static constexpr int32 VoiceChunk = 2048;

private:
	APlayerController* LocalPC() const;
	TWeakObjectPtr<ADIRadioState> Bound;
	FDelegateHandle HeardHandle;
	FString Toast;
	float ToastLeft = 0.f;
	FString Said;
	TSharedPtr<class SDIChart> Panel;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundWaveProcedural>> Voices;
	void Heard(const FDIRadioCall& C);

	// The talk key (the owner's machine): the microphone, what's still to go up to the host, and waiting for her.
	TUniquePtr<FDIDespatchMic> Mic;
	float TalkTime = 0.f;
	bool bWarned = false;
	TArray<uint8> UpOut;
	int32 UpSent = 0, UpId = 0;
	float UpSeconds = 0.f, UpBudget = 0.f;
	bool bUpEnd = false;
	bool bWaiting = false;
	float WaitTime = 0.f;
	FString PutThroughTo;
	void TickTalk(float Dt, bool bTalkHeld, bool bAtSet);
	void PumpUp(float Dt);
	// A voice arriving (the owner's machine): its bytes so far by id.
	TMap<int32, TArray<uint8>> VoiceIn;
	void Play(const TArray<uint8>& MuLaw, float Weak);
	void KeepVoice(USoundWaveProcedural* Voice);

	// The host: a question arriving, and voices still to go down to this player.
	TArray<uint8> UpIn;
	int32 UpInId = 0;
	TArray<FDIVoiceOut> DownOut;
	float DownBudget = 0.f;
	void PumpDown(float Dt);

	UFUNCTION(Server, Reliable) void ServerCallBack(int32 Deal);
	UFUNCTION(Server, Reliable) void ServerBearing(int32 Deal);
	UFUNCTION(Server, Reliable) void ServerTake(int32 Deal);
	UFUNCTION(Server, Reliable) void ServerPencil(float X, float Z);
	UFUNCTION(Client, Reliable) void ClientSay(const FString& S);
	UFUNCTION(Server, Reliable) void ServerTalkChunk(int32 Id, const TArray<uint8>& Bytes);
	UFUNCTION(Server, Reliable) void ServerTalkEnd(int32 Id, float Seconds);
	UFUNCTION(Client, Reliable) void ClientVoice(int32 Id, const TArray<uint8>& Bytes, bool bLast, float Weak);
	UFUNCTION(Client, Reliable) void ClientLine(const FString& Line, float Seconds);
	UFUNCTION(Client, Reliable) void ClientAnswered();
	UFUNCTION(Client, Reliable) void ClientCallerMode(const FString& Name);
};
