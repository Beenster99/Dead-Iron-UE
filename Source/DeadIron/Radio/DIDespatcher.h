// The despatcher's end of the CB on the owner's machine (Docs/Despatcher.md; Sim/Radio/Despatcher.h).
// Owned by the player's UDIRadioHands.
//
//   Hold the talk key (EDIKey::Talk, Caps Lock by default) at a set: the microphone records. Let go: the
//   words go to ElevenLabs' speech to text, then to the host (UDIRadioHands::ServerAsk), which picks the job
//   and says back the fact sheet, where you are and her scripted answer. With a Claude key the AI words the
//   reply from those (Sim Despatcher::Check keeps it honest, else the scripted one is used); ElevenLabs
//   speaks it in her voice (or, put through to the caller, theirs), and the CB filter (Sim/Radio/CBVoice) puts it through the set's speaker. Her
//   words also show on the prompt band.
//
// Keys live only on this PC, never in the repository: <user settings>/DeadIron/despatcher-keys.json
// ({"elevenlabs": "...", "anthropic": "...", "sessionCredits": 3000}), or the ELEVENLABS_API_KEY and
// ANTHROPIC_API_KEY environment variables. No ElevenLabs key, no talking (the CB's call-ins go on as
// before); no Claude key, or no connection, or the session's credits spent: her scripted answers.
#pragma once

#include "CoreMinimal.h"
#include "Radio/Despatcher.h"

class UDIRadioHands;
class USoundWaveProcedural;
namespace Audio { class FAudioCapture; }

class FDIDespatcher
{
public:
	explicit FDIDespatcher(UDIRadioHands* InHands);
	~FDIDespatcher();

	// Every frame on the owner's machine: whether the talk key is held and they are at a set.
	void Tick(float Dt, bool bTalkHeld, bool bAtSet);
	// The host's answer to a question (UDIRadioHands::ClientDespatch). bCaller: asked of the caller.
	void Answer(const FString& Question, bool bCaller, const FString& System, const FString& Turn, const FString& SheetText, const FString& Scripted, const FString& Caller, float Weak);
	// A call-in (or a call back's answer) heard at the set: spoken in the caller's own voice, if the set is
	// free and there are credits.
	void SpeakCall(const FString& Caller, const FString& Text, float Weak);

	bool HasVoice() const { return !ElevenKey.IsEmpty(); }
	bool HasAi() const { return !ClaudeKey.IsEmpty(); }
	double CreditsUsed() const { return Credits.Used(); }
	// What the prompt band shows while talking or waiting ("" nothing).
	const FString& Status() const { return StatusLine; }
	// The keys file's path (shown in the manual and the log).
	static FString KeysPath();

private:
	UDIRadioHands* Hands = nullptr;
	TSharedRef<bool> Alive;   // (the HTTP replies check it: this may be gone when they come)
	DeadIronRadio::Despatcher Des;
	DeadIronRadio::Spend Credits;
	bool bLoaded = false;
	FString ElevenKey, ClaudeKey;
	TUniquePtr<Audio::FAudioCapture> Mic;
	bool bTalking = false, bBusy = false, bWarned = false;
	float TalkTime = 0.f, BusyTime = 0.f;
	FCriticalSection MicLock;
	TArray<float> MicFrames;
	int32 MicRate = 48000, MicChannels = 1;
	FString StatusLine;
	// Put through to the caller: who, and how long since they last spoke (back to Despatch after a while).
	bool bCallerMode = false;
	FString CallerName;
	float CallerIdle = 0.f;
	static constexpr float CallerHangUp = 90.f;

	void LoadKeys();
	bool StartMic();
	void StopMic(bool bSend);
	void Hear(const TArray<uint8>& WavBytes, double Seconds);
	void Think(const FString& System, const FString& Turn, const FString& SheetText, const FString& Scripted, const FString& Voice, const FString& Label, float Weak);
	// Voice: an ElevenLabs voice ("" Despatch's); Label: who it shows as on the prompt band ("" not shown).
	void Speak(const FString& Reply, float Weak, const FString& Voice = FString(), const FString& Label = TEXT("Despatch"));
	void Play(TArray<int16>& Pcm, float Weak);
	void Say(const FString& Line, float Seconds = 6.f);
};
