// The despatcher's end of the CB (Docs/Despatcher.md; Sim/Radio/Despatcher.h), in two halves so that every
// player on the team talks to her and hears her (co-op, 2026-12-15: "we need to fix the coop players hearing
// and being able to speak to the dispatcher"):
//
//   FDIDespatchMic (every machine, owned by the player's UDIRadioHands): while the talk key (EDIKey::Talk,
//     Caps Lock by default) is held at a set, the microphone records. Let go, and the words go to the host as
//     16 kHz mu-law (Sim/Radio/CBVoice MuLaw), a few kilobytes a frame (UDIRadioHands::ServerTalkChunk).
//
//   FDIDespatcher (the host only, owned by UDIDirectorSubsystem): the one despatcher's line the team shares.
//     The host's PC holds the keys. Everyone else at a set hears the question as it was said, over the air.
//     ElevenLabs' speech to text hears it; UDIDirectorSubsystem::HostDespatch picks the job and gives the fact
//     sheet, where the asker is and her scripted answer; with a Claude key the AI words the reply (Sim
//     Despatcher::Check keeps it honest, else the scripted one); ElevenLabs speaks it in her voice (or, put
//     through to the caller, theirs). The voice goes to every player at a set (UDIRadioHands::HostVoice), and
//     each puts it through their own set's CB filter (static grows with their distance from the yard). Her
//     words show on everyone's prompt band too. A call-in, and Despatch's call to a cab, is spoken the same way.
//     One conversation on the channel at a time, as on a real CB.
//
// Keys live only on the host's PC, never in the repository: <user settings>/DeadIron/despatcher-keys.json
// ({"elevenlabs": "...", "anthropic": "...", "sessionCredits": 3000}), or the ELEVENLABS_API_KEY and
// ANTHROPIC_API_KEY environment variables. No ElevenLabs key, no talking (the CB's call-ins go on as
// before); no Claude key, or no connection, or the session's credits spent: her scripted answers.
#pragma once

#include "CoreMinimal.h"
#include "Radio/Despatcher.h"

class UDIRadioHands;
class UDIDirectorSubsystem;
class ADIRadioState;
struct FDIRadioCall;
namespace Audio { class FAudioCapture; }

// The microphone, on the owner's machine.
class FDIDespatchMic
{
public:
	FDIDespatchMic();
	~FDIDespatchMic();
	// Opens and starts the microphone. Why: what to show if it can't.
	bool Start(FString& Why);
	// Stops it; Out: what it heard as 16 kHz mu-law (empty for a tap of the key), Seconds: how long.
	void Stop(TArray<uint8>& Out, float& Seconds);
	bool IsOn() const { return bOn; }
	// The longest one go at the key (despatcher.json limits.talkSeconds).
	float MostSeconds() const { return Most; }

private:
	TUniquePtr<Audio::FAudioCapture> Mic;
	FCriticalSection Lock;
	TArray<float> Frames;
	int32 Rate = 48000, Channels = 1;
	bool bOn = false;
	float Most = 15.f;
};

// The team's line to Despatch, on the host.
class FDIDespatcher
{
public:
	explicit FDIDespatcher(UDIDirectorSubsystem* InDirector);
	~FDIDespatcher();

	// Every frame on the host: hang up callers nobody has spoken to, keep the radio state's line up to date.
	void Tick(float Dt, ADIRadioState* State);
	// A question heard from a player's set (mu-law, 16 kHz).
	void Heard(UDIRadioHands* By, const TArray<uint8>& MuLaw, float Seconds);
	// A call heard on the radio (ADIRadioState::OnHeard on the host): a call-in, a call back's answer, or
	// Despatch's call to a cab, spoken to everyone at a set, if the channel is free and there are credits.
	void Call(const FDIRadioCall& C);

	bool HasVoice() const { return !ElevenKey.IsEmpty(); }
	bool HasAi() const { return !ClaudeKey.IsEmpty(); }
	bool IsBusy() const { return bBusy || HoldLeft > 0.f; }
	bool Spent() const;
	double CreditsUsed() const { return Credits.Used(); }
	// The keys file's path (shown in the manual and the log).
	static FString KeysPath();

private:
	UDIDirectorSubsystem* Director = nullptr;
	TSharedRef<bool> Alive;   // (the HTTP replies check it: this may be gone when they come)
	DeadIronRadio::Despatcher Des;
	DeadIronRadio::Spend Credits;
	bool bLoaded = false;
	FString ElevenKey, ClaudeKey;
	// One conversation on the channel at a time: who is asking (null for a call-in being spoken).
	bool bBusy = false;
	float BusyTime = 0.f;
	// After a voice is sent: the channel stays busy while it plays out on everyone's set (s).
	float HoldLeft = 0.f;
	TWeakObjectPtr<UDIRadioHands> Asker;
	// Put through to a caller, per player: who, and how long since they last spoke (back to Despatch after a while).
	struct FPutThrough
	{
		FString Name;
		float Idle = 0.f;
	};
	TMap<TWeakObjectPtr<UDIRadioHands>, FPutThrough> PutThrough;
	static constexpr float CallerHangUp = 90.f;
	int32 NextVoice = 1;

	void LoadKeys();
	void Done(const FString& Why = FString());
	void Answer(UDIRadioHands* By, const FString& Question, bool bCaller);
	void Think(const FString& System, const FString& Turn, const FString& SheetText, const FString& Scripted, const FString& TheirVoice, const FString& Label);
	// Voice: an ElevenLabs voice ("" Despatch's); Label: who it shows as on the prompt band ("" not shown).
	void Speak(const FString& Reply, const FString& TheirVoice = FString(), const FString& Label = TEXT("Despatch"));
	// To every player at a set (but Except): a line on the prompt band, and a voice.
	void ToAllLine(const FString& Text, float Seconds, const UDIRadioHands* Except = nullptr) const;
	void ToAllVoice(const TArray<uint8>& MuLaw, const UDIRadioHands* Except = nullptr);
	template <typename F> void ForEachAtSet(F&& Fn) const;
};
