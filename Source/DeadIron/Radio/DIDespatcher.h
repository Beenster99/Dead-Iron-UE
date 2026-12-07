// The despatcher's end of the CB on the owner's machine (Docs/Despatcher.md; Sim/Radio/Despatcher.h).
// Owned by the player's UDIRadioHands.
//
//   Hold the talk key (EDIKey::Talk, Caps Lock by default) at a set: the microphone records. Let go: the
//   words go to ElevenLabs' speech to text, then to the host (UDIRadioHands::ServerAsk), which picks the job
//   and says back the fact sheet, where you are and her scripted answer. With a Claude key the AI words the
//   reply from those (Sim Despatcher::Check keeps it honest, else the scripted one is used); ElevenLabs
//   speaks it in her voice, and the CB filter (Sim/Radio/CBVoice) puts it through the set's speaker. Her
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
	// The host's answer to a question (UDIRadioHands::ClientDespatch).
	void Answer(const FString& Question, const FString& Turn, const FString& SheetText, const FString& Scripted, float Weak);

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

	void LoadKeys();
	bool StartMic();
	void StopMic(bool bSend);
	void Hear(const TArray<uint8>& WavBytes, double Seconds);
	void Think(const FString& Question, const FString& Turn, const FString& SheetText, const FString& Scripted, float Weak);
	void Speak(const FString& Reply, float Weak);
	void Play(TArray<int16>& Pcm, float Weak);
	void Say(const FString& Line, float Seconds = 6.f);
};
