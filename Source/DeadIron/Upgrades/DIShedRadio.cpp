#include "Upgrades/DIShedRadio.h"

#include "Components/AudioComponent.h"
#include "Components/TextRenderComponent.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DISettings.h"
#include "Game/DISoundReach.h"
#include "HAL/PlatformTime.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Sim/Radio/RadioStream.h"
#include "Sim/TruckSound/Pieces.h"
#include "Sound/SoundWaveProcedural.h"
#include "Upgrades/DIUpgradeState.h"

namespace
{
constexpr double Timeout = 12.0;      // seconds to tune in before it's no signal
constexpr double Retry = 15.0;        // before trying a dead station again
constexpr double Settle = 0.35;       // the dial left alone this long before it connects (clicking through doesn't open a stream per click)
constexpr double Starved = 6.0;       // on air but nothing to play for this long: the stream's stopped
constexpr double Lead = 2.0;          // seconds of sound kept queued ahead
constexpr double StartWith = 0.5;     // queued before it starts playing
constexpr int32 PipeMax = 4 * 1024 * 1024;
constexpr int32 HissRate = 22050;
constexpr float MusicGain = 0.7f, HissGain = 0.12f;
const TCHAR* const Agent = TEXT("DeadIron/1.0");

} // namespace

const TArray<DIShedRadio::FStation>& DIShedRadio::Stations()
{
	static TArray<FStation> L;
	if (L.Num() > 0) return L;
	auto Add = [](const TCHAR* Name, const TCHAR* Genre, const TCHAR* Id) {
		FStation S;
		S.Name = Name;
		S.Genre = Genre;
		S.Url = FString::Printf(TEXT("https://ice1.somafm.com/%s-128-mp3"), Id);
		L.Add(S);
	};
	Add(TEXT("Groove Salad"), TEXT("Ambient and downtempo"), TEXT("groovesalad"));
	Add(TEXT("Left Coast 70s"), TEXT("Mellow album rock"), TEXT("seventies"));
	Add(TEXT("Underground 80s"), TEXT("Synthpop and new wave"), TEXT("u80s"));
	Add(TEXT("Indie Pop Rocks!"), TEXT("Indie pop and rock"), TEXT("indiepop"));
	Add(TEXT("Boot Liquor"), TEXT("Americana roots"), TEXT("bootliquor"));
	Add(TEXT("Seven Inch Soul"), TEXT("Vintage soul"), TEXT("7soul"));
	Add(TEXT("Secret Agent"), TEXT("Spy lounge"), TEXT("secretagent"));
	Add(TEXT("Metal Detector"), TEXT("Heavy metal"), TEXT("metal"));
	Add(TEXT("Folk Forward"), TEXT("Indie folk"), TEXT("folkfwd"));
	Add(TEXT("Sonic Universe"), TEXT("Jazz"), TEXT("sonicuniverse"));
	Add(TEXT("Beat Blender"), TEXT("Deep house"), TEXT("beatblender"));
	Add(TEXT("Drone Zone"), TEXT("Atmospheric ambient"), TEXT("dronezone"));
	return L;
}

ADIShedRadio::ADIShedRadio()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

ADIShedRadio* ADIShedRadio::MakeOn(AActor* Prop)
{
	UWorld* W = Prop ? Prop->GetWorld() : nullptr;
	if (!W) return nullptr;
	for (TActorIterator<ADIShedRadio> It(W); It; ++It)
		if (It->On.Get() == Prop) return *It;
	FVector Mid, Half;
	Prop->GetActorBounds(true, Mid, Half);
	// Facing out of the wall it stands against (its origin is on the wall).
	FVector Out = Mid - Prop->GetActorLocation();
	Out.Z = 0.0;
	Out = Out.Size() > 0.5 ? Out.GetSafeNormal() : Prop->GetActorForwardVector().GetSafeNormal2D();
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADIShedRadio* R = W->SpawnActor<ADIShedRadio>(ADIShedRadio::StaticClass(), FTransform(Out.Rotation(), Mid), P);
	if (!R) return nullptr;
	R->On = Prop;
	R->AttachToActor(Prop, FAttachmentTransformRules::KeepWorldTransform);
	if (R->Display) R->Display->SetRelativeLocation(FVector(Half.Size2D() * 0.2, 0.0, Half.Z + 6.0));
	return R;
}

void ADIShedRadio::BeginPlay()
{
	Super::BeginPlay();
	// The station and the song over it.
	Display = NewObject<UTextRenderComponent>(this);
	Display->SetupAttachment(GetRootComponent());
	Display->RegisterComponent();
	Display->SetRelativeLocation(FVector(0.0, 0.0, 30.0));
	Display->SetHorizontalAlignment(EHTA_Center);
	Display->SetVerticalAlignment(EVRTA_TextBottom);
	Display->SetWorldSize(4.5f);
	Display->SetTextRenderColor(FColor(255, 217, 140));
	Display->SetCastShadow(false);
	Display->SetText(FText::GetEmpty());

	auto Voice = [this](const TCHAR* Name) {
		UAudioComponent* A = NewObject<UAudioComponent>(this, Name);
		A->bAutoActivate = false;
		A->SetupAttachment(GetRootComponent());
		A->bAllowSpatialization = true;
		// (Heard round the shed and the yard, as a small engine is: Docs/Sound.md "How far sounds carry".)
		DISoundReach::Apply(A, DeadIronSim::EReach::Machine);
		// (Its own volume, the Radio slider: the sound classes' keeper leaves it alone.)
		A->SoundClassOverride = FDISettings::OwnVolumeClass();
		A->RegisterComponent();
		return A;
	};
	Speaker = Voice(TEXT("RadioSpeaker"));
	Hiss = Voice(TEXT("RadioHiss"));
	HissWave = NewObject<USoundWaveProcedural>(this);
	HissWave->SetSampleRate(HissRate);
	HissWave->NumChannels = 1;
	HissWave->Duration = INDEFINITELY_LOOPING_DURATION;
	HissWave->SoundGroup = SOUNDGROUP_Default;
	HissWave->bLooping = false;
	HissWave->SoundClassObject = FDISettings::OwnVolumeClass();
	Hiss->SetSound(HissWave);
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] radio: on its shelf, %d stations"), DIShedRadio::Stations().Num());
	Sync();
}

void ADIShedRadio::EndPlay(const EEndPlayReason::Type Why)
{
	StopStream();
	if (Speaker) Speaker->Stop();
	if (Hiss) Hiss->Stop();
	Super::EndPlay(Why);
}

FString ADIShedRadio::NowPlaying() const
{
	const TArray<DIShedRadio::FStation>& L = DIShedRadio::Stations();
	if (!bOn || !L.IsValidIndex(Station)) return TEXT("Off");
	FString Line = FString::Printf(TEXT("%s: %s"), *L[Station].Name, *L[Station].Genre);
	if (bLive && !Title.IsEmpty()) Line += TEXT(". ") + Title.Left(60);
	else if (!Status.IsEmpty() && Status != TEXT("On air")) Line += TEXT(". ") + Status;
	return Line;
}

void ADIShedRadio::Sync()
{
	const ADIUpgradeState* St = ADIUpgradeState::Find(this);
	// (Hidden: the upgrade isn't the team's, or it was sold: silent.)
	const bool bShown = On.IsValid() && !On->IsHidden();
	const bool bWantOn = bShown && St && St->RadioOn() && DIShedRadio::Stations().IsValidIndex(St->RadioStation());
	const int32 Want = St ? St->RadioStation() : 0;
	const FString NewSig = FString::Printf(TEXT("%d|%d"), bWantOn ? 1 : 0, Want);
	if (NewSig == Sig) return;
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] radio: %s, station %d"), bWantOn ? TEXT("on") : TEXT("off"), Want);
	Sig = NewSig;
	bOn = bWantOn;
	Station = Want;
	if (bOn) Tune();
	else StopAll();
	UpdateLooks();
}

void ADIShedRadio::Tune()
{
	StopAll();
	Status = TEXT("Tuning in...");
	TunedAt = FPlatformTime::Seconds();
	RetryAt = 0.0;
	ConnectAt = TunedAt + Settle;
	if (Hiss) Hiss->Play();
}

void ADIShedRadio::Connect()
{
	ConnectAt = 0.0;
	StopStream();
	const DIShedRadio::FStation& S = DIShedRadio::Stations()[Station];
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] radio: tuning to %s (%s)"), *S.Name, *S.Url);
	TunedAt = FPlatformTime::Seconds();
	TSharedPtr<FDIRadioPipe, ESPMode::ThreadSafe> Box = MakeShared<FDIRadioPipe, ESPMode::ThreadSafe>();
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(S.Url);
	Req->SetVerb(TEXT("GET"));
	Req->SetHeader(TEXT("User-Agent"), Agent);
	Req->SetHeader(TEXT("Icy-MetaData"), TEXT("1"));
	Req->SetDelegateThreadPolicy(EHttpRequestDelegateThreadPolicy::CompleteOnHttpThread);
	Req->OnHeaderReceived().BindLambda([Box](FHttpRequestPtr, const FString& Name, const FString& Value) {
		if (!Name.Equals(TEXT("icy-metaint"), ESearchCase::IgnoreCase)) return;
		FScopeLock Hold(&Box->Lock);
		Box->MetaInt = FCString::Atoi(*Value);
	});
	Req->SetResponseBodyReceiveStreamDelegateV2(FHttpRequestStreamDelegateV2::CreateLambda([Box](void* Ptr, int64& Length) {
		FScopeLock Hold(&Box->Lock);
		if (!Ptr || Length <= 0) return;
		Box->Total += Length;
		if (Box->Bytes.Num() + Length > PipeMax)
		{
			Box->bOverflow = true;
			return;
		}
		Box->Bytes.Append((const uint8*)Ptr, (int32)Length);
	}));
	Req->OnProcessRequestComplete().BindLambda([Box](FHttpRequestPtr, FHttpResponsePtr, bool) {
		FScopeLock Hold(&Box->Lock);
		Box->bEnded = true;
	});
	Pipe = Box;
	StreamRequest = Req;
	Decoder = MakeShared<DeadIronRadio::FIcyMp3Decoder>();
	if (!Req->ProcessRequest()) Fail(TEXT("the download wouldn't start"));
}

void ADIShedRadio::Pump()
{
	if (!Pipe.IsValid() || !Decoder.IsValid()) return;
	TArray<uint8> Got;
	int32 MetaInt = -1;
	bool bEnded = false, bOverflow = false;
	int64 Total = 0;
	{
		FScopeLock Hold(&Pipe->Lock);
		MetaInt = Pipe->MetaInt;
		Total = Pipe->Total;
		bEnded = Pipe->bEnded;
		bOverflow = Pipe->bOverflow;
		if (MetaInt >= 0 || Total >= 65536 || bEnded) Got = MoveTemp(Pipe->Bytes);
	}
	if (bOverflow)
	{
		Fail(TEXT("the stream came faster than it played"));
		return;
	}
	if (Got.Num() > 0)
	{
		if (!Decoder->Started()) Decoder->SetMetaInt(FMath::Max(0, MetaInt));
		Decoder->Push(Got.GetData(), (size_t)Got.Num());
	}
	std::string Said;
	if (Decoder->TakeTitle(Said))
	{
		Title = UTF8_TO_TCHAR(Said.c_str());
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] radio: now playing %s"), *Title);
	}
	const int32 Rate = MusicWave ? Decoder->SampleRate() : 0;
	const int32 Queued = (MusicWave && Rate > 0) ? MusicWave->GetAvailableAudioByteCount() / (int32)(sizeof(int16) * Decoder->Channels()) : 0;
	const int32 Room = Rate > 0 ? (int32)(Lead * Rate) - Queued : 4608;
	if (Room > 0)
	{
		std::vector<int16_t> Pcm;
		const int32 Made = Decoder->Decode(Pcm, Room);
		if (Made > 0)
		{
			if (!MusicWave)
			{
				MusicWave = NewObject<USoundWaveProcedural>(this);
				MusicWave->SetSampleRate(Decoder->SampleRate());
				MusicWave->NumChannels = Decoder->Channels();
				MusicWave->Duration = INDEFINITELY_LOOPING_DURATION;
				MusicWave->SoundGroup = SOUNDGROUP_Music;
				MusicWave->bLooping = false;
				MusicWave->SoundClassObject = FDISettings::OwnVolumeClass();
			}
			MusicWave->QueueAudio((const uint8*)Pcm.data(), (int32)(Pcm.size() * sizeof(int16)));
		}
	}
	const double Now = FPlatformTime::Seconds();
	const int32 Ahead = (MusicWave && Decoder->SampleRate() > 0) ? MusicWave->GetAvailableAudioByteCount() / (int32)(sizeof(int16) * Decoder->Channels()) : 0;
	if (!bLive && MusicWave && Ahead >= (int32)(StartWith * Decoder->SampleRate()))
	{
		bLive = true;
		Status = TEXT("On air");
		StarvedAt = 0.0;
		if (Hiss) Hiss->Stop();
		if (Speaker)
		{
			Speaker->SetSound(MusicWave);
			Speaker->Play();
		}
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] radio: on air: %s (%.1f s after tuning)"), *DIShedRadio::Stations()[Station].Name, Now - TunedAt);
	}
	if (bLive)
	{
		if (Ahead > 0) StarvedAt = 0.0;
		else if (StarvedAt == 0.0) StarvedAt = Now;
		else if (bEnded && Now - TunedAt > 30.0)
		{
			// A long stream ended (the server drops listeners now and then): tune in again.
			StopStream();
			bLive = false;
			Status = TEXT("Tuning in...");
			StarvedAt = 0.0;
			ConnectAt = Now;
			if (Hiss) Hiss->Play();
		}
		else if (Now - StarvedAt > Starved || bEnded) Fail(bEnded ? TEXT("the stream ended") : TEXT("the stream stopped"));
	}
	else if (bEnded && Decoder->Pending() < 1441) Fail(TEXT("the station hung up"));
	else if (Now - TunedAt > Timeout) Fail(Total > 0 ? TEXT("it couldn't make sense of the stream") : TEXT("nothing came"));
}

void ADIShedRadio::StopStream()
{
	if (StreamRequest.IsValid()) StreamRequest->CancelRequest();
	StreamRequest.Reset();
	Pipe.Reset();
	Decoder.Reset();
	if (Speaker) Speaker->Stop();
	MusicWave = nullptr;
}

void ADIShedRadio::StopAll()
{
	StopStream();
	if (Hiss) Hiss->Stop();
	bLive = false;
	Title.Reset();
	Status.Reset();
	RetryAt = 0.0;
	ConnectAt = 0.0;
	StarvedAt = 0.0;
}

void ADIShedRadio::Fail(const TCHAR* Why)
{
	StopStream();
	bLive = false;
	Status = TEXT("No signal");
	RetryAt = FPlatformTime::Seconds() + Retry;
	ConnectAt = 0.0;
	if (Hiss && !Hiss->IsPlaying()) Hiss->Play();
	UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] radio: no signal from %s: %s"), *DIShedRadio::Stations()[Station].Name, Why);
}

void ADIShedRadio::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!On.IsValid())
	{
		Destroy();
		return;
	}
	Sync();
	const float Vol = FMath::Clamp(FDISettings::Get().Radio, 0.0f, 1.0f);   // (Master is the whole device's)
	if (Speaker && !FMath::IsNearlyEqual(SpeakerVolume, MusicGain * Vol))
	{
		SpeakerVolume = MusicGain * Vol;
		Speaker->SetVolumeMultiplier(SpeakerVolume);
		if (Hiss) Hiss->SetVolumeMultiplier(HissGain * Vol);
	}
	if (!bOn)
	{
		UpdateLooks();
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (RetryAt > 0.0)
	{
		if (Now >= RetryAt) Tune();
	}
	else if (ConnectAt > 0.0)
	{
		if (Now >= ConnectAt) Connect();
	}
	else Pump();
	FeedHiss(DeltaSeconds);
	UpdateLooks();
}

// (10 Dec 2026, the person: every sound from ElevenLabs) The static between stations: Data/Sounds/Radio/radio_hiss.wav
// (a seamless loop, read loose once, put to the hiss's rate); the computed hiss only if it can't be read.
static const std::vector<float>* RecordedHiss()
{
	static const TUniquePtr<std::vector<float>> Loaded = []() {
		TUniquePtr<std::vector<float>> S = MakeUnique<std::vector<float>>();
		const FString F = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Sounds/Radio/radio_hiss.wav"));
		std::vector<float> Raw;
		double R = 0;
		if (!DeadIronSim::ReadWav16(TCHAR_TO_UTF8(*F), Raw, R) || Raw.size() < 2 || R <= 0)
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] shed radio: the recorded hiss (%s) wasn't read; the computed hiss plays"), *F);
			S.Reset();
			return S;
		}
		S->resize(size_t(double(Raw.size()) * HissRate / R));
		for (size_t i = 0; i < S->size(); i++)
		{
			const double P = double(i) * R / HissRate;
			const size_t I = FMath::Min(size_t(P), Raw.size() - 2);
			(*S)[i] = float(Raw[I] + (Raw[I + 1] - Raw[I]) * (P - double(I)));
		}
		return S;
	}();
	return Loaded.Get();
}

void ADIShedRadio::FeedHiss(float Dt)
{
	if (!HissWave || !Hiss || !Hiss->IsPlaying() || bLive) return;
	const int32 Have = HissWave->GetAvailableAudioByteCount() / (int32)sizeof(int16);
	const int32 Want = FMath::Clamp((int32)(HissRate * FMath::Min(Dt, 0.1f)) + HissRate / 10 - Have, 0, HissRate / 2);
	if (Want <= 0) return;
	TArray<int16> Samples;
	Samples.SetNumUninitialized(Want);
	if (const std::vector<float>* Rec = RecordedHiss())
	{
		// (Levelled to -20 dBFS rms; 0.73 of it is as loud as the computed hiss was.)
		for (int32 I = 0; I < Want; ++I)
		{
			Samples[I] = (int16)FMath::Clamp((*Rec)[size_t(HissAt % uint64(Rec->size()))] * 0.73f * 32767.0f, -32767.0f, 32767.0f);
			++HissAt;
		}
		HissWave->QueueAudio((const uint8*)Samples.GetData(), Samples.Num() * (int32)sizeof(int16));
		return;
	}
	for (int32 I = 0; I < Want; ++I)
	{
		HissSeed = HissSeed * 1664525u + 1013904223u;
		const float White = ((HissSeed >> 9) & 0xFFFF) / 32768.0f - 1.0f;
		HissLow += (White - HissLow) * 0.35f;   // softened: a radio's hiss, not a jet
		Samples[I] = (int16)FMath::Clamp(HissLow * 9000.0f, -32767.0f, 32767.0f);
	}
	HissWave->QueueAudio((const uint8*)Samples.GetData(), Samples.Num() * (int32)sizeof(int16));
}

void ADIShedRadio::UpdateLooks()
{
	if (!Display) return;
	FString Text;
	if (bOn && DIShedRadio::Stations().IsValidIndex(Station))
	{
		Text = DIShedRadio::Stations()[Station].Name;
		if (bLive && !Title.IsEmpty()) Text += TEXT("\n") + Title.Left(48);
		else if (!bLive && !Status.IsEmpty()) Text += TEXT("\n") + Status;
	}
	if (!Shown.Equals(Text, ESearchCase::CaseSensitive))
	{
		Shown = Text;
		Display->SetText(FText::FromString(Text));
	}
}
