#include "Radio/DIDespatcher.h"

#include "AudioCaptureCore.h"
#include "Dom/JsonObject.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"
#include "Misc/Paths.h"
#include "Radio/CBVoice.h"
#include "Radio/DIRadioHands.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Sound/SoundWaveProcedural.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIDespatcher, Log, All);

namespace
{
std::string Std(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
FString Un(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
constexpr int32 VoiceRate = 16000;

FString JsonText(const TSharedRef<FJsonObject>& O)
{
	FString Out;
	const TSharedRef<TJsonWriter<>> W = TJsonWriterFactory<>::Create(&Out);
	FJsonSerializer::Serialize(O, W);
	return Out;
}

void AddText(TArray<uint8>& Body, const FString& S)
{
	const FTCHARToUTF8 U(*S);
	Body.Append(reinterpret_cast<const uint8*>(U.Get()), U.Length());
}
} // namespace

FDIDespatcher::FDIDespatcher(UDIRadioHands* InHands) : Hands(InHands), Alive(MakeShared<bool>(true))
{
	std::string Err;
	bLoaded = Des.Load(Std(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Radio/despatcher.json"))), &Err);
	if (!bLoaded)
	{
		UE_LOG(LogDIDespatcher, Warning, TEXT("despatcher.json did not load: %s"), *Un(Err));
	}
	LoadKeys();
}

FDIDespatcher::~FDIDespatcher()
{
	*Alive = false;
	StopMic(false);
}

FString FDIDespatcher::KeysPath() { return FPaths::Combine(FPlatformProcess::UserSettingsDir(), TEXT("DeadIron"), TEXT("despatcher-keys.json")); }

void FDIDespatcher::LoadKeys()
{
	double Limit = Des.Limits().SessionCredits;
	FString Text;
	if (FFileHelper::LoadFileToString(Text, *KeysPath()))
	{
		TSharedPtr<FJsonObject> O;
		if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), O) && O.IsValid())
		{
			O->TryGetStringField(TEXT("elevenlabs"), ElevenKey);
			O->TryGetStringField(TEXT("anthropic"), ClaudeKey);
			O->TryGetNumberField(TEXT("sessionCredits"), Limit);
		}
		else
		{
			UE_LOG(LogDIDespatcher, Warning, TEXT("%s does not read as JSON"), *KeysPath());
		}
	}
	if (ElevenKey.IsEmpty()) ElevenKey = FPlatformMisc::GetEnvironmentVariable(TEXT("ELEVENLABS_API_KEY"));
	if (ClaudeKey.IsEmpty()) ClaudeKey = FPlatformMisc::GetEnvironmentVariable(TEXT("ANTHROPIC_API_KEY"));
	Credits.SetLimit(Limit);
	UE_LOG(LogDIDespatcher, Log, TEXT("Despatcher: voice %s, AI %s, %.0f credits a session (keys: %s)"), HasVoice() ? TEXT("on") : TEXT("off"),
		HasAi() ? TEXT("on") : TEXT("off, scripted replies"), Limit, *KeysPath());
}

void FDIDespatcher::Say(const FString& Line, float Seconds)
{
	if (Hands) Hands->Show(Line, Seconds);
}

void FDIDespatcher::Tick(float Dt, bool bTalkHeld, bool bAtSet)
{
	if (bBusy)
	{
		BusyTime += Dt;
		if (BusyTime > float(Des.AiTimeout()) + 20.f) bBusy = false;   // (a lost request never holds the set)
	}
	if (bCallerMode && !bBusy && !bTalking && (CallerIdle += Dt) > CallerHangUp) bCallerMode = false;
	if (bTalking)
	{
		TalkTime += Dt;
		StatusLine = bCallerMode ? FString::Printf(TEXT("CB: talking to %s... let go to finish (\"back to Despatch\" to return)"), *CallerName) : FString(TEXT("CB: talking... let go to finish"));
		if (!bTalkHeld || !bAtSet || TalkTime > float(Des.Limits().TalkSeconds)) StopMic(bAtSet);
		return;
	}
	StatusLine = bBusy ? (bCallerMode ? FString::Printf(TEXT("CB: waiting for %s..."), *CallerName) : FString(TEXT("CB: waiting for Despatch..."))) : FString();
	if (!bTalkHeld || !bAtSet || bBusy) return;
	if (!bLoaded) return;
	if (!HasVoice())
	{
		if (!bWarned) Say(TEXT("The despatcher's line isn't set up on this PC: see Help > The CB despatcher."), 6.f);
		bWarned = true;
		return;
	}
	if (!Credits.Afford(Des.HearCost(4) + Des.SpeakCost(std::string(size_t(Des.Limits().ReplyChars), 'x'))))
	{
		if (!bWarned) Say(TEXT("Despatch is off the air for now (this session's voice credits are spent)."), 6.f);
		bWarned = true;
		return;
	}
	bWarned = false;
	if (StartMic())
	{
		bTalking = true;
		TalkTime = 0.f;
	}
}

bool FDIDespatcher::StartMic()
{
	// (The capture's platform side registers itself only once its module is loaded: build 28's microphone was
	// silent. The plugin's module first, then Windows' own, whichever this engine has.)
	static bool bCaptureLoaded = false;
	if (!bCaptureLoaded)
	{
		bCaptureLoaded = true;
		for (const TCHAR* Name : {TEXT("AudioCapture"), TEXT("AudioCaptureWasapi"), TEXT("AudioCaptureRtAudio")})
		{
			// (LoadModule, not ModuleExists first: in a packaged game the modules are linked in, not files.)
			const bool bModuleLoaded = FModuleManager::Get().LoadModule(Name) != nullptr;
			UE_LOG(LogDIDespatcher, Log, TEXT("Microphone module %s: %s"), Name, bModuleLoaded ? TEXT("loaded") : TEXT("not in this build"));
		}
	}
	if (!Mic) Mic = MakeUnique<Audio::FAudioCapture>();
	Audio::FCaptureDeviceInfo Info;
	if (!Mic->GetCaptureDeviceInfo(Info))
	{
		Say(TEXT("No microphone found for the CB."), 5.f);
		return false;
	}
	{
		FScopeLock L(&MicLock);
		MicFrames.Reset();
		MicRate = Info.PreferredSampleRate > 0 ? Info.PreferredSampleRate : 48000;
		MicChannels = FMath::Max(1, Info.InputChannels);
	}
	Audio::FAudioCaptureDeviceParams Params;
	Audio::FOnAudioCaptureFunction OnCapture = [this](const void* InAudio, int32 NumFrames, int32 NumChannels, int32 SampleRate, double, bool) {
		FScopeLock L(&MicLock);
		MicRate = SampleRate;
		MicChannels = FMath::Max(1, NumChannels);
		// (At most the talk limit's worth: a stuck key can't fill memory.)
		if (MicFrames.Num() < SampleRate * NumChannels * 30) MicFrames.Append(static_cast<const float*>(InAudio), NumFrames * NumChannels);
	};
	if (!Mic->IsStreamOpen() && !Mic->OpenAudioCaptureStream(Params, MoveTemp(OnCapture), 1024))
	{
		Say(TEXT("The microphone wouldn't open for the CB."), 5.f);
		return false;
	}
	return Mic->StartStream();
}

void FDIDespatcher::StopMic(bool bSend)
{
	if (!bTalking) return;
	bTalking = false;
	if (Mic && Mic->IsStreamOpen())
	{
		Mic->StopStream();
		Mic->CloseStream();
	}
	if (!bSend) return;
	TArray<float> Frames;
	int32 Rate, Channels;
	{
		FScopeLock L(&MicLock);
		Frames = MoveTemp(MicFrames);
		Rate = MicRate;
		Channels = MicChannels;
	}
	const int32 NumFrames = Frames.Num() / FMath::Max(1, Channels);
	const double Seconds = double(NumFrames) / FMath::Max(1, Rate);
	if (Seconds < 0.4) return;   // (a tap of the key, not a question)
	const std::vector<int16_t> Pcm = DeadIronRadio::ToMono16(Frames.GetData(), NumFrames, Channels, Rate, VoiceRate);
	const std::vector<uint8_t> Bytes = DeadIronRadio::Wav(Pcm, VoiceRate);
	Hear(TArray<uint8>(Bytes.data(), int32(Bytes.size())), Seconds);
}

void FDIDespatcher::Hear(const TArray<uint8>& WavBytes, double Seconds)
{
	bBusy = true;
	BusyTime = 0.f;
	Credits.Add(Des.HearCost(Seconds));
	const FString Boundary = TEXT("----DeadIronCB") + FString::FromInt(FMath::Rand());
	TArray<uint8> Body;
	AddText(Body, FString::Printf(TEXT("--%s\r\nContent-Disposition: form-data; name=\"model_id\"\r\n\r\n%s\r\n"), *Boundary, *Un(Des.SttModel())));
	AddText(Body, FString::Printf(TEXT("--%s\r\nContent-Disposition: form-data; name=\"language_code\"\r\n\r\neng\r\n"), *Boundary));
	AddText(Body, FString::Printf(TEXT("--%s\r\nContent-Disposition: form-data; name=\"file\"; filename=\"cb.wav\"\r\nContent-Type: audio/wav\r\n\r\n"), *Boundary));
	Body.Append(WavBytes);
	AddText(Body, FString::Printf(TEXT("\r\n--%s--\r\n"), *Boundary));
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(TEXT("https://api.elevenlabs.io/v1/speech-to-text"));
	Req->SetVerb(TEXT("POST"));
	Req->SetHeader(TEXT("xi-api-key"), ElevenKey);
	Req->SetHeader(TEXT("Content-Type"), TEXT("multipart/form-data; boundary=") + Boundary);
	Req->SetContent(Body);
	Req->SetTimeout(20.f);
	TWeakPtr<bool> Live = Alive;
	Req->OnProcessRequestComplete().BindLambda([this, Live](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk) {
		if (!Live.IsValid() || !*Live.Pin()) return;
		FString Text;
		TSharedPtr<FJsonObject> O;
		if (bOk && Resp.IsValid() && Resp->GetResponseCode() == 200 && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Resp->GetContentAsString()), O) && O.IsValid())
			O->TryGetStringField(TEXT("text"), Text);
		else
		{
			UE_LOG(LogDIDespatcher, Warning, TEXT("Speech to text failed (%d)"), Resp.IsValid() ? Resp->GetResponseCode() : 0);
		}
		Text = Un(Des.Tidy(Std(Text)));
		if (Text.IsEmpty())
		{
			bBusy = false;
			Say(TEXT("CB: nothing but static. Try again."), 4.f);
			return;
		}
		Say(FString::Printf(TEXT("You: \"%s\""), *Text), 5.f);
		if (Des.WhatKind(Std(Text)) == DeadIronRadio::Ask::Back)
		{
			bCallerMode = false;
			Speak(Un(Des.BackLine()), 0.f);
			return;
		}
		// (Put through: Despatch answers that herself; anything else goes to whoever is on the line.)
		const bool bToCaller = bCallerMode && Des.WhatKind(Std(Text)) == DeadIronRadio::Ask::Question;
		if (Hands) Hands->Ask(Text, bToCaller);
	});
	Req->ProcessRequest();
}

void FDIDespatcher::Answer(const FString& Question, bool bCaller, const FString& System, const FString& Turn, const FString& SheetText, const FString& Scripted, const FString& Caller, float Weak)
{
	bBusy = true;
	BusyTime = 0.f;
	CallerIdle = 0.f;
	// "Put me through": Despatch says so, and from now on the caller answers.
	if (!bCaller && Des.WhatKind(Std(Question)) == DeadIronRadio::Ask::PutThrough)
	{
		if (!Turn.IsEmpty())
		{
			bCallerMode = true;
			int32 Space;
			CallerName = Caller.FindChar(TCHAR(' '), Space) && !Caller.StartsWith(TEXT("a ")) ? Caller.Left(Space) : Caller;
		}
		Speak(Scripted, Weak);
		return;
	}
	const FString Voice = bCaller ? Un(Des.CallerVoice(Std(Caller))) : FString();
	const FString Label = bCaller ? CallerName : FString(TEXT("Despatch"));
	if (Turn.IsEmpty() || !HasAi())
	{
		Speak(Scripted, Weak, Voice, Label);
		return;
	}
	Think(System, Turn, SheetText, Scripted, Voice, Label, Weak);
}

void FDIDespatcher::SpeakCall(const FString& Caller, const FString& Text, float Weak)
{
	if (!bLoaded || bBusy || bTalking || !HasVoice()) return;
	const FString Voice = Un(Des.CallerVoice(Std(Caller)));
	if (Voice.IsEmpty() || Text.IsEmpty()) return;
	bBusy = true;
	BusyTime = 0.f;
	Speak(Text, Weak, Voice, FString());
}

void FDIDespatcher::Think(const FString& System, const FString& Turn, const FString& SheetText, const FString& Scripted, const FString& Voice, const FString& Label, float Weak)
{
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetStringField(TEXT("model"), Un(Des.AiModel()));
	O->SetNumberField(TEXT("max_tokens"), Des.AiMaxTokens());
	O->SetStringField(TEXT("system"), System.IsEmpty() ? Un(Des.System()) : System);
	const TSharedRef<FJsonObject> Msg = MakeShared<FJsonObject>();
	Msg->SetStringField(TEXT("role"), TEXT("user"));
	Msg->SetStringField(TEXT("content"), Turn);
	TArray<TSharedPtr<FJsonValue>> Messages;
	Messages.Add(MakeShared<FJsonValueObject>(Msg));
	O->SetArrayField(TEXT("messages"), Messages);
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	Out->SetStringField(TEXT("effort"), Un(Des.AiEffort()));
	O->SetObjectField(TEXT("output_config"), Out);
	// (A declined request goes to another model by itself; anything else wrong, her scripted line.)
	O->SetStringField(TEXT("fallbacks"), TEXT("default"));
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(TEXT("https://api.anthropic.com/v1/messages"));
	Req->SetVerb(TEXT("POST"));
	Req->SetHeader(TEXT("x-api-key"), ClaudeKey);
	Req->SetHeader(TEXT("anthropic-version"), TEXT("2023-06-01"));
	Req->SetHeader(TEXT("anthropic-beta"), TEXT("server-side-fallback-2026-07-01"));
	Req->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Req->SetContentAsString(JsonText(O));
	Req->SetTimeout(float(Des.AiTimeout()));
	TWeakPtr<bool> Live = Alive;
	Req->OnProcessRequestComplete().BindLambda([this, Live, SheetText, Scripted, Voice, Label, Weak](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk) {
		if (!Live.IsValid() || !*Live.Pin()) return;
		FString Reply;
		TSharedPtr<FJsonObject> R;
		if (bOk && Resp.IsValid() && Resp->GetResponseCode() == 200 && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Resp->GetContentAsString()), R) && R.IsValid() &&
			R->GetStringField(TEXT("stop_reason")) != TEXT("refusal"))
		{
			const TArray<TSharedPtr<FJsonValue>>* Blocks = nullptr;
			if (R->TryGetArrayField(TEXT("content"), Blocks))
				for (const TSharedPtr<FJsonValue>& B : *Blocks)
				{
					const TSharedPtr<FJsonObject>* Bo = nullptr;
					if (B->TryGetObject(Bo) && (*Bo)->GetStringField(TEXT("type")) == TEXT("text")) Reply += (*Bo)->GetStringField(TEXT("text"));
				}
		}
		else
		{
			UE_LOG(LogDIDespatcher, Warning, TEXT("The AI's reply failed (%d): her scripted line instead"), Resp.IsValid() ? Resp->GetResponseCode() : 0);
		}
		DeadIronRadio::Sheet Sh;
		Sh.Facts.push_back({"sheet", Std(SheetText)});
		std::string Checked;
		if (!Reply.IsEmpty() && Des.Check(Std(Reply), Sh, Checked)) Speak(Un(Checked), Weak, Voice, Label);
		else
		{
			if (!Reply.IsEmpty())
			{
				UE_LOG(LogDIDespatcher, Log, TEXT("An AI reply was turned down: \"%s\""), *Reply);
			}
			Speak(Scripted, Weak, Voice, Label);
		}
	});
	Req->ProcessRequest();
}

void FDIDespatcher::Speak(const FString& Reply, float Weak, const FString& Voice, const FString& Label)
{
	if (!Label.IsEmpty()) Say(FString::Printf(TEXT("%s: \"%s\""), *Label, *Reply), 8.f);
	const std::string R = Std(Reply);
	const FString VoiceId = Voice.IsEmpty() ? Un(Des.VoiceId()) : Voice;
	if (!HasVoice() || VoiceId.IsEmpty() || !Credits.Afford(Des.SpeakCost(R)))
	{
		bBusy = false;
		return;
	}
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetStringField(TEXT("text"), Reply);
	O->SetStringField(TEXT("model_id"), Un(Des.VoiceModel()));
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(FString::Printf(TEXT("https://api.elevenlabs.io/v1/text-to-speech/%s?output_format=pcm_16000"), *VoiceId));
	Req->SetVerb(TEXT("POST"));
	Req->SetHeader(TEXT("xi-api-key"), ElevenKey);
	Req->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Req->SetContentAsString(JsonText(O));
	Req->SetTimeout(20.f);
	TWeakPtr<bool> Live = Alive;
	const double Guess = Des.SpeakCost(R);
	Req->OnProcessRequestComplete().BindLambda([this, Live, Weak, Guess](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk) {
		if (!Live.IsValid() || !*Live.Pin()) return;
		bBusy = false;
		if (!bOk || !Resp.IsValid() || Resp->GetResponseCode() != 200)
		{
			UE_LOG(LogDIDespatcher, Warning, TEXT("Text to speech failed (%d): her words are on screen only"), Resp.IsValid() ? Resp->GetResponseCode() : 0);
			return;
		}
		// (What ElevenLabs says it cost, else the guess from despatcher.json.)
		const FString Cost = Resp->GetHeader(TEXT("character-cost"));
		Credits.Add(Cost.IsNumeric() ? FCString::Atod(*Cost) : Guess);
		const TArray<uint8>& Bytes = Resp->GetContent();
		TArray<int16> Pcm;
		Pcm.SetNumUninitialized(Bytes.Num() / 2);
		FMemory::Memcpy(Pcm.GetData(), Bytes.GetData(), Pcm.Num() * 2);
		Play(Pcm, Weak);
	});
	Req->ProcessRequest();
}

void FDIDespatcher::Play(TArray<int16>& Pcm, float Weak)
{
	if (!Hands || Pcm.Num() == 0) return;
	std::vector<int16_t> V(Pcm.GetData(), Pcm.GetData() + Pcm.Num());
	DeadIronRadio::CBFilter(V, VoiceRate, Weak, uint32(FMath::Rand()));
	USoundWaveProcedural* W = NewObject<USoundWaveProcedural>(Hands);
	W->SetSampleRate(VoiceRate);
	W->NumChannels = 1;
	W->Duration = float(V.size()) / VoiceRate;
	W->SoundGroup = SOUNDGROUP_Voice;
	W->bLooping = false;
	W->QueueAudio(reinterpret_cast<const uint8*>(V.data()), int32(V.size() * 2));
	Hands->KeepVoice(W);
	UGameplayStatics::PlaySound2D(Hands, W, 0.9f);   // sound-reach: 2D, the CB set's speaker beside you
}
