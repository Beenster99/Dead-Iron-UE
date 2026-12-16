#include "Radio/DIDespatcher.h"

#include "AudioCaptureCore.h"
#include "Director/DIDirectorSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Radio/CBVoice.h"
#include "Radio/DIRadioHands.h"
#include "Radio/DIRadioState.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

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

FString DataPath(const TCHAR* Rel) { return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / Rel); }

// What a player is called on the CB (their name on the team, else "Your mate").
FString NameOf(const UDIRadioHands* H)
{
	const APlayerController* PC = H ? Cast<APlayerController>(H->GetOwner()) : nullptr;
	const FString N = PC && PC->PlayerState ? PC->PlayerState->GetPlayerName() : FString();
	return N.IsEmpty() ? FString(TEXT("Your mate")) : N;
}
} // namespace

// ---- the microphone, on the owner's machine ----

FDIDespatchMic::FDIDespatchMic()
{
	DeadIronRadio::Despatcher D;
	if (D.Load(Std(DataPath(TEXT("Data/Radio/despatcher.json"))))) Most = float(D.Limits().TalkSeconds);
}

FDIDespatchMic::~FDIDespatchMic()
{
	if (Mic && Mic->IsStreamOpen())
	{
		Mic->StopStream();
		Mic->CloseStream();
	}
}

bool FDIDespatchMic::Start(FString& Why)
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
		Why = TEXT("No microphone found for the CB.");
		return false;
	}
	{
		FScopeLock L(&Lock);
		Frames.Reset();
		Rate = Info.PreferredSampleRate > 0 ? Info.PreferredSampleRate : 48000;
		Channels = FMath::Max(1, Info.InputChannels);
	}
	Audio::FAudioCaptureDeviceParams Params;
	Audio::FOnAudioCaptureFunction OnCapture = [this](const void* InAudio, int32 NumFrames, int32 NumChannels, int32 SampleRate, double, bool) {
		FScopeLock L(&Lock);
		Rate = SampleRate;
		Channels = FMath::Max(1, NumChannels);
		// (At most the talk limit's worth: a stuck key can't fill memory.)
		if (Frames.Num() < SampleRate * NumChannels * 30) Frames.Append(static_cast<const float*>(InAudio), NumFrames * NumChannels);
	};
	if (!Mic->IsStreamOpen() && !Mic->OpenAudioCaptureStream(Params, MoveTemp(OnCapture), 1024))
	{
		Why = TEXT("The microphone wouldn't open for the CB.");
		return false;
	}
	bOn = Mic->StartStream();
	if (!bOn) Why = TEXT("The microphone wouldn't start for the CB.");
	return bOn;
}

void FDIDespatchMic::Stop(TArray<uint8>& Out, float& Seconds)
{
	Out.Reset();
	Seconds = 0.f;
	if (!bOn) return;
	bOn = false;
	if (Mic && Mic->IsStreamOpen())
	{
		Mic->StopStream();
		Mic->CloseStream();
	}
	TArray<float> Got;
	int32 R, C;
	{
		FScopeLock L(&Lock);
		Got = MoveTemp(Frames);
		R = Rate;
		C = Channels;
	}
	const int32 NumFrames = Got.Num() / FMath::Max(1, C);
	Seconds = float(double(NumFrames) / FMath::Max(1, R));
	if (Seconds < 0.4f) return;   // (a tap of the key, not a question)
	const std::vector<int16_t> Pcm = DeadIronRadio::ToMono16(Got.GetData(), NumFrames, C, R, VoiceRate);
	const std::vector<uint8_t> Mu = DeadIronRadio::MuLaw(Pcm);
	Out.Append(Mu.data(), int32(Mu.size()));
}

// ---- the team's line to Despatch, on the host ----

FDIDespatcher::FDIDespatcher(UDIDirectorSubsystem* InDirector) : Director(InDirector), Alive(MakeShared<bool>(true))
{
	std::string Err;
	bLoaded = Des.Load(Std(DataPath(TEXT("Data/Radio/despatcher.json"))), &Err);
	if (!bLoaded)
	{
		UE_LOG(LogDIDespatcher, Warning, TEXT("despatcher.json did not load: %s"), *Un(Err));
	}
	LoadKeys();
}

FDIDespatcher::~FDIDespatcher() { *Alive = false; }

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
	UE_LOG(LogDIDespatcher, Log, TEXT("Despatcher (the team's line, on this host): voice %s, AI %s, %.0f credits a session (keys: %s)"), HasVoice() ? TEXT("on") : TEXT("off"),
		HasAi() ? TEXT("on") : TEXT("off, scripted replies"), Limit, *KeysPath());
}

bool FDIDespatcher::Spent() const { return !Credits.Afford(Des.HearCost(4) + Des.SpeakCost(std::string(size_t(Des.Limits().ReplyChars), 'x'))); }

template <typename F> void FDIDespatcher::ForEachAtSet(F&& Fn) const
{
	UWorld* W = Director ? Director->GetWorld() : nullptr;
	if (!W) return;
	for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
		if (APlayerController* PC = It->Get())
			if (UDIRadioHands* H = UDIRadioHands::Of(PC))
				if (Director->AtSet(PC->GetPawn())) Fn(H, Director->WeakAt(PC->GetPawn()));
}

void FDIDespatcher::Tick(float Dt, ADIRadioState* State)
{
	HoldLeft = FMath::Max(0.f, HoldLeft - Dt);
	if (bBusy)
	{
		BusyTime += Dt;
		// (A lost request never holds the channel.)
		if (BusyTime > float(Des.AiTimeout()) + 30.f) Done(TEXT("CB: nothing but static. Try again."));
	}
	for (auto It = PutThrough.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
			continue;
		}
		const bool bTheirs = bBusy && Asker == It.Key();
		if (!bTheirs && (It.Value().Idle += Dt) > CallerHangUp)
		{
			It.Key()->HostCallerMode(FString());
			It.RemoveCurrent();
		}
	}
	if (State) State->HostSetLine(!bLoaded || !HasVoice() ? 0 : Spent() ? 2 : 1, IsBusy());
}

void FDIDespatcher::Done(const FString& Why)
{
	if (UDIRadioHands* A = Asker.Get())
	{
		if (!Why.IsEmpty()) A->HostLine(Why, 4.f);
		A->HostAnswered();
	}
	Asker.Reset();
	bBusy = false;
	BusyTime = 0.f;
}

void FDIDespatcher::ToAllLine(const FString& Text, float Seconds, const UDIRadioHands* Except) const
{
	ForEachAtSet([&](UDIRadioHands* H, float) {
		if (H != Except) H->HostLine(Text, Seconds);
	});
}

void FDIDespatcher::ToAllVoice(const TArray<uint8>& MuLaw, const UDIRadioHands* Except)
{
	const int32 Id = NextVoice++;
	ForEachAtSet([&](UDIRadioHands* H, float Weak) {
		if (H != Except) H->HostVoice(Id, MuLaw, Weak);
	});
}

void FDIDespatcher::Heard(UDIRadioHands* By, const TArray<uint8>& MuLaw, float Seconds)
{
	if (!By) return;
	if (!bLoaded || !HasVoice())
	{
		By->HostLine(TEXT("The despatcher's line isn't set up on the host's PC: see Help > The CB despatcher."), 6.f);
		By->HostAnswered();
		return;
	}
	if (IsBusy())
	{
		By->HostLine(TEXT("CB: someone's on the channel. Wait for them to finish."), 4.f);
		By->HostAnswered();
		return;
	}
	if (Spent())
	{
		By->HostLine(TEXT("Despatch is off the air for now (this session's voice credits are spent)."), 6.f);
		By->HostAnswered();
		return;
	}
	if (!Director || !Director->AtSet(By->Pawn()) || MuLaw.Num() < VoiceRate / 4)
	{
		By->HostAnswered();
		return;
	}
	bBusy = true;
	BusyTime = 0.f;
	Asker = By;
	if (FPutThrough* P = PutThrough.Find(By)) P->Idle = 0.f;
	// Everyone else at a set hears the question as it was said (it's an open channel).
	ToAllVoice(MuLaw, By);
	HoldLeft = FMath::Max(HoldLeft, Seconds);
	Credits.Add(Des.HearCost(Seconds));
	const std::vector<int16_t> Pcm = DeadIronRadio::UnMuLaw(MuLaw.GetData(), size_t(MuLaw.Num()));
	const std::vector<uint8_t> Wav = DeadIronRadio::Wav(Pcm, VoiceRate);
	const FString Boundary = TEXT("----DeadIronCB") + FString::FromInt(FMath::Rand());
	TArray<uint8> Body;
	AddText(Body, FString::Printf(TEXT("--%s\r\nContent-Disposition: form-data; name=\"model_id\"\r\n\r\n%s\r\n"), *Boundary, *Un(Des.SttModel())));
	AddText(Body, FString::Printf(TEXT("--%s\r\nContent-Disposition: form-data; name=\"language_code\"\r\n\r\neng\r\n"), *Boundary));
	AddText(Body, FString::Printf(TEXT("--%s\r\nContent-Disposition: form-data; name=\"file\"; filename=\"cb.wav\"\r\nContent-Type: audio/wav\r\n\r\n"), *Boundary));
	Body.Append(Wav.data(), int32(Wav.size()));
	AddText(Body, FString::Printf(TEXT("\r\n--%s--\r\n"), *Boundary));
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(TEXT("https://api.elevenlabs.io/v1/speech-to-text"));
	Req->SetVerb(TEXT("POST"));
	Req->SetHeader(TEXT("xi-api-key"), ElevenKey);
	Req->SetHeader(TEXT("Content-Type"), TEXT("multipart/form-data; boundary=") + Boundary);
	Req->SetContent(Body);
	Req->SetTimeout(20.f);
	TWeakPtr<bool> Live = Alive;
	TWeakObjectPtr<UDIRadioHands> Who = By;
	Req->OnProcessRequestComplete().BindLambda([this, Live, Who](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk) {
		if (!Live.IsValid() || !*Live.Pin()) return;
		UDIRadioHands* H = Who.Get();
		if (!H || Asker != Who)
		{
			Done();
			return;
		}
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
			Done(TEXT("CB: nothing but static. Try again."));
			return;
		}
		H->HostLine(FString::Printf(TEXT("You: \"%s\""), *Text), 5.f);
		ToAllLine(FString::Printf(TEXT("%s: \"%s\""), *NameOf(H), *Text), 5.f, H);
		if (Des.WhatKind(Std(Text)) == DeadIronRadio::Ask::Back)
		{
			if (PutThrough.Remove(H) > 0) H->HostCallerMode(FString());
			Speak(Un(Des.BackLine()));
			return;
		}
		// (Put through: Despatch answers that herself; anything else goes to whoever is on the line.)
		const bool bToCaller = PutThrough.Contains(H) && Des.WhatKind(Std(Text)) == DeadIronRadio::Ask::Question;
		Answer(H, Text, bToCaller);
	});
	Req->ProcessRequest();
}

void FDIDespatcher::Answer(UDIRadioHands* By, const FString& Question, bool bCaller)
{
	FString System, Turn, SheetText, Scripted, Caller;
	float Weak = 0.f;
	if (Director) Director->HostDespatch(By->Pawn(), Question.Left(400), bCaller, System, Turn, SheetText, Scripted, Caller, Weak);
	// "Put me through": Despatch says so, and from now on the caller answers that player.
	if (!bCaller && Des.WhatKind(Std(Question)) == DeadIronRadio::Ask::PutThrough)
	{
		if (!Turn.IsEmpty())
		{
			int32 Space;
			const FString Name = Caller.FindChar(TCHAR(' '), Space) && !Caller.StartsWith(TEXT("a ")) ? Caller.Left(Space) : Caller;
			PutThrough.Add(TWeakObjectPtr<UDIRadioHands>(By), FPutThrough{Name, 0.f});
			By->HostCallerMode(Name);
		}
		Speak(Scripted);
		return;
	}
	const FPutThrough* P = PutThrough.Find(By);
	const FString TheirVoice = bCaller ? Un(Des.CallerVoice(Std(Caller))) : FString();
	const FString Label = bCaller && P ? P->Name : FString(TEXT("Despatch"));
	if (Turn.IsEmpty() || !HasAi())
	{
		Speak(Scripted, TheirVoice, Label);
		return;
	}
	Think(System, Turn, SheetText, Scripted, TheirVoice, Label);
}

void FDIDespatcher::Call(const FDIRadioCall& C)
{
	if (C.Clue < 0 || C.Text.IsEmpty()) return;
	if (!bLoaded || IsBusy() || !HasVoice()) return;
	// Despatch passing a job on to a cab speaks in her own voice; a caller in theirs.
	const FString V = C.bDespatch ? FString() : Un(Des.CallerVoice(Std(C.Caller)));
	if (!C.bDespatch && V.IsEmpty()) return;
	bBusy = true;
	BusyTime = 0.f;
	Asker.Reset();
	Speak(C.Text, V, FString());
}

void FDIDespatcher::Think(const FString& System, const FString& Turn, const FString& SheetText, const FString& Scripted, const FString& TheirVoice, const FString& Label)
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
	Req->OnProcessRequestComplete().BindLambda([this, Live, SheetText, Scripted, TheirVoice, Label](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk) {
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
		if (!Reply.IsEmpty() && Des.Check(Std(Reply), Sh, Checked)) Speak(Un(Checked), TheirVoice, Label);
		else
		{
			if (!Reply.IsEmpty())
			{
				UE_LOG(LogDIDespatcher, Log, TEXT("An AI reply was turned down: \"%s\""), *Reply);
			}
			Speak(Scripted, TheirVoice, Label);
		}
	});
	Req->ProcessRequest();
}

void FDIDespatcher::Speak(const FString& Reply, const FString& VoiceIn, const FString& Label)
{
	// Her words on everyone's prompt band (a call-in's are on it already, from the call itself).
	if (!Label.IsEmpty()) ToAllLine(FString::Printf(TEXT("%s: \"%s\""), *Label, *Reply), 8.f);
	const std::string R = Std(Reply);
	const FString VoiceId = VoiceIn.IsEmpty() ? Un(Des.VoiceId()) : VoiceIn;
	if (!HasVoice() || VoiceId.IsEmpty() || !Credits.Afford(Des.SpeakCost(R)))
	{
		Done();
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
	Req->OnProcessRequestComplete().BindLambda([this, Live, Guess](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk) {
		if (!Live.IsValid() || !*Live.Pin()) return;
		if (!bOk || !Resp.IsValid() || Resp->GetResponseCode() != 200)
		{
			UE_LOG(LogDIDespatcher, Warning, TEXT("Text to speech failed (%d): the words are on screen only"), Resp.IsValid() ? Resp->GetResponseCode() : 0);
			Done();
			return;
		}
		// (What ElevenLabs says it cost, else the guess from despatcher.json.)
		const FString Cost = Resp->GetHeader(TEXT("character-cost"));
		Credits.Add(Cost.IsNumeric() ? FCString::Atod(*Cost) : Guess);
		const TArray<uint8>& Bytes = Resp->GetContent();
		std::vector<int16_t> Pcm(size_t(Bytes.Num() / 2));
		if (!Pcm.empty()) FMemory::Memcpy(Pcm.data(), Bytes.GetData(), Pcm.size() * 2);
		const std::vector<uint8_t> Mu = DeadIronRadio::MuLaw(Pcm);
		TArray<uint8> Out;
		Out.Append(Mu.data(), int32(Mu.size()));
		// Every set hears it, the asker's too; the channel is busy until it has played out (sent at about
		// three times its own speed, UDIRadioHands::VoiceBytesPerSecond).
		if (Out.Num() > 0) ToAllVoice(Out);
		HoldLeft = float(Out.Num()) / VoiceRate + 1.5f;
		Done();
	});
	Req->ProcessRequest();
}
