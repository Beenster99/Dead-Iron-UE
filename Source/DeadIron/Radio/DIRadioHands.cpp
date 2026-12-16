#include "Radio/DIRadioHands.h"

#include "Chart/SDIChart.h"
#include "Director/DIDirectorSubsystem.h"
#include "Engine/World.h"
#include "Game/DIAim.h"
#include "Game/DIKeys.h"
#include "Game/DIPlayerController.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Radio/DIRadioState.h"
#include "Vehicle/DITruck.h"
#include "UI/DIPrompts.h"
#include "Prompts/PromptPick.h"
#include "Kismet/GameplayStatics.h"
#include "Radio/CBVoice.h"
#include "Sound/SoundWaveProcedural.h"

// What the set's click claims the look with (Kit/UDIKitComponent::ClaimAim).
static const FName SetClaim(TEXT("cbset"));

UDIRadioHands::UDIRadioHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

UDIRadioHands* UDIRadioHands::Of(const APlayerController* PC) { return PC ? PC->FindComponentByClass<UDIRadioHands>() : nullptr; }

APlayerController* UDIRadioHands::LocalPC() const
{
	APlayerController* PC = Cast<APlayerController>(GetOwner());
	return PC && PC->IsLocalController() ? PC : nullptr;
}

APawn* UDIRadioHands::Pawn() const
{
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	return PC ? PC->GetPawn() : nullptr;
}

bool UDIRadioHands::AtSet() const
{
	const UDIDirectorSubsystem* D = UDIDirectorSubsystem::Get(this);
	return D && D->AtSet(Pawn());
}

bool UDIRadioHands::InCabAway() const
{
	const UDIDirectorSubsystem* D = UDIDirectorSubsystem::Get(this);
	return D && D->InCabAway(Pawn());
}

void UDIRadioHands::BeginPlay() { Super::BeginPlay(); }

void UDIRadioHands::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Bound.IsValid()) Bound->OnHeard.Remove(HeardHandle);
	Super::EndPlay(Reason);
}

void UDIRadioHands::Heard(const FDIRadioCall& C)
{
	if (!AtSet()) return;
	const FString Key = FDIPrompts::Key(EDIKey::Map);
	if (C.Clue == 0) Toast = FString::Printf(TEXT("CB: %s. \"%s\"  %s: the map and the CB"), *C.Caller, *C.Title, *Key);
	else if (C.Clue > 0) Toast = FString::Printf(TEXT("CB: %s calls back. %s: the map"), *C.Caller, *Key);
	else Toast = FString::Printf(TEXT("CB: a bearing on %s: %s"), *C.Caller, *C.Title);
	// Despatch passing a job on to the cab (the person, 2026-12-15: "a CB radio into the cab with the
	// dispatcher giving instructions"). Her voice comes from the host's line (Radio/DIDespatcher).
	if (C.bDespatch && C.Clue == 0) Toast = FString::Printf(TEXT("CB: Despatch calling. %s: \"%s\"  %s: the map and the CB"), *C.Caller, *C.Title, *Key);
	ToastLeft = 7.f;
}

void UDIRadioHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// The host: voices on their way down to this player's set.
	if (GetOwner() && GetOwner()->HasAuthority()) PumpDown(DeltaTime);
	APlayerController* PC = LocalPC();
	if (!PC) return;
	PumpUp(DeltaTime);
	if (!Bound.IsValid())
		if (ADIRadioState* S = ADIRadioState::Find(this))
		{
			Bound = S;
			HeardHandle = S->OnHeard.AddUObject(this, &UDIRadioHands::Heard);
		}
	if (ToastLeft > 0.f)
	{
		ToastLeft -= DeltaTime;
		FDIPrompts::Add(Toast, FColor(255, 214, 140), DeadIronPrompts::EKind::Said);
	}
	ADIPlayerController* DPC = Cast<ADIPlayerController>(PC);
	const UDIDirectorSubsystem* D = UDIDirectorSubsystem::Get(this);
	// The despatcher: hold to talk at a set (not with a menu up).
	if (D && D->IsReady())
	{
		const bool bTalk = DPC && !DPC->IsMenuUp() && FDIKeys::Down(PC, EDIKey::Talk);
		TickTalk(DeltaTime, bTalk, AtSet());
	}
	// (The panel itself takes the key while it's up: SDIChart closes on it.)
	if (!DPC || DPC->IsMenuUp()) return;
	if (!D || !D->IsReady()) return;
	// The shed's set on the office desk, clicked (the person, 2026-12-09: "Each should have clear click points
	// so that they are all easy to interact with"): the line from the eye on its own shape (Game/DIAim, as the
	// radio, clock and switches are), nearest of what the hands could work, and the left mouse or Interact
	// opens the map and the CB. The map's key still works anywhere.
	const APawn* P = Pawn();
	const AActor* SetA = D->SetActor();
	UDIKitComponent* K = P ? UDIKitComponent::Of(P) : nullptr;
	if (SetA && P && !Cast<ADITruck>(P) && (!K || (K->HandsBusyWith().IsNone() && !K->Carrying() && !K->PanelOpen())))
	{
		FVector Eye;
		FRotator Rot;
		PC->GetPlayerViewPoint(Eye, Rot);
		float Cm = UDIDirectorSubsystem::SetReach;
		if (DIAim::Hit(SetA, Eye, Rot.Vector(), UDIDirectorSubsystem::SetReach, 2.f, Cm))
		{
			if (K) K->ClaimAim(Cm, SetClaim);
			if (!K || K->ClaimedBy() == SetClaim)
			{
				const FString Talk = FDIPrompts::Key(EDIKey::Talk);
				const FString Line = FString::Printf(TEXT("%s: the CB set and the map    %s (hold): talk to Despatch"), *FDIPrompts::Key(EDIKey::Interact), *Talk);
				if (K) K->SetPrompt(Line);
				else FDIPrompts::Place(Line);
				if (FDIKeys::Just(PC, EDIKey::Interact) || FDIKeys::PadJust(PC, EDIKey::Interact))
				{
					if (K) K->TakeWorkPress(SetClaim);
					OpenChart();
					return;
				}
			}
		}
	}
	// The pad's map button is each place's own: D-pad down on foot, none in the seat unless one is set in
	// Key bindings (there D-pad down moves the camera from behind her further off: the person, 30 Nov 2026).
	const bool bDriving = Cast<ADITruck>(PC->GetPawn()) != nullptr;
	if (FDIKeys::Just(PC, EDIKey::Map) || FDIKeys::PadJust(PC, EDIKey::Map, bDriving)) OpenChart();
}

void UDIRadioHands::OpenChart()
{
	ADIPlayerController* PC = Cast<ADIPlayerController>(LocalPC());
	const UDIDirectorSubsystem* D = UDIDirectorSubsystem::Get(this);
	if (!PC || !D || !D->IsReady() || PC->IsMenuUp()) return;
	TSharedRef<SDIChart> P = SNew(SDIChart).Hands(this);
	Panel = P;
	PC->OpenPanel(P, P);
}

void UDIRadioHands::CloseChart()
{
	if (ADIPlayerController* PC = Cast<ADIPlayerController>(LocalPC()))
		if (IsChartUp()) PC->ClosePanel();
	Panel.Reset();
}

bool UDIRadioHands::IsChartUp() const
{
	const ADIPlayerController* PC = Cast<ADIPlayerController>(GetOwner());
	return Panel.IsValid() && PC && PC->IsPanelUp() && PC->GetMenu().IsValid();
}

void UDIRadioHands::ServerCallBack_Implementation(int32 Deal)
{
	FString S;
	if (UDIDirectorSubsystem* D = UDIDirectorSubsystem::Get(this)) D->HostCallBack(Pawn(), Deal, S);
	ClientSay(S);
}

void UDIRadioHands::ServerBearing_Implementation(int32 Deal)
{
	FString S;
	if (UDIDirectorSubsystem* D = UDIDirectorSubsystem::Get(this)) D->HostBearing(Pawn(), Deal, S);
	ClientSay(S);
}

void UDIRadioHands::ServerTake_Implementation(int32 Deal)
{
	FString S;
	if (UDIDirectorSubsystem* D = UDIDirectorSubsystem::Get(this)) D->HostTake(Pawn(), Deal, S);
	ClientSay(S);
}

void UDIRadioHands::ServerPencil_Implementation(float X, float Z)
{
	if (!FMath::IsFinite(X) || !FMath::IsFinite(Z) || FMath::Abs(X) > 6000.f || FMath::Abs(Z) > 6000.f) return;
	if (UDIDirectorSubsystem* D = UDIDirectorSubsystem::Get(this)) D->HostPencil(Pawn(), X, Z);
}

void UDIRadioHands::ClientSay_Implementation(const FString& S)
{
	Said = S;
	if (!S.IsEmpty())
	{
		Toast = S;
		ToastLeft = 5.f;
	}
}

void UDIRadioHands::Show(const FString& Line, float Seconds)
{
	Toast = Line;
	ToastLeft = Seconds;
}

// ---- talking to Despatch (Radio/DIDespatcher): the owner's machine ----

void UDIRadioHands::TickTalk(float Dt, bool bTalkHeld, bool bAtSet)
{
	if (!Mic) Mic = MakeUnique<FDIDespatchMic>();
	FString Status;
	if (Mic->IsOn())
	{
		TalkTime += Dt;
		Status = PutThroughTo.IsEmpty() ? FString(TEXT("CB: talking... let go to finish"))
			: FString::Printf(TEXT("CB: talking to %s... let go to finish (\"back to Despatch\" to return)"), *PutThroughTo);
		if (!bTalkHeld || !bAtSet || TalkTime > Mic->MostSeconds())
		{
			TArray<uint8> Words;
			float Seconds = 0.f;
			Mic->Stop(Words, Seconds);
			if (bAtSet && Words.Num() > 0)
			{
				// Up to the host a little at a time (PumpUp), then the end.
				UpOut = MoveTemp(Words);
				UpSent = 0;
				UpSeconds = Seconds;
				++UpId;
				bUpEnd = true;
				bWaiting = true;
				WaitTime = 0.f;
			}
		}
	}
	else if (bWaiting)
	{
		WaitTime += Dt;
		Status = PutThroughTo.IsEmpty() ? FString(TEXT("CB: waiting for Despatch...")) : FString::Printf(TEXT("CB: waiting for %s..."), *PutThroughTo);
		// (A lost answer never holds the key.)
		if (WaitTime > 60.f) bWaiting = false;
	}
	else if (bTalkHeld && bAtSet)
	{
		// The team's line is the host's (its keys, its credits): what it says before the mic opens.
		const ADIRadioState* S = Bound.Get();
		const FString Why = !S ? FString(TEXT("CB: no signal yet."))
			: S->LineState() == 0 ? FString(TEXT("The despatcher's line isn't set up on the host's PC: see Help > The CB despatcher."))
			: S->LineState() == 2 ? FString(TEXT("Despatch is off the air for now (this session's voice credits are spent)."))
			: S->LineBusy() ? FString(TEXT("CB: someone's on the channel. Wait for them to finish."))
			: FString();
		FString MicWhy;
		if (!Why.IsEmpty())
		{
			if (!bWarned) Show(Why, 5.f);
			bWarned = true;
		}
		else if (Mic->Start(MicWhy)) TalkTime = 0.f;
		else
		{
			if (!bWarned) Show(MicWhy, 5.f);
			bWarned = true;
		}
	}
	if (!bTalkHeld) bWarned = false;
	if (!Status.IsEmpty()) FDIPrompts::Add(Status, FColor(255, 214, 140), DeadIronPrompts::EKind::Said);
}

void UDIRadioHands::PumpUp(float Dt)
{
	if (!bUpEnd) return;
	UpBudget = FMath::Min(UpBudget + Dt * VoiceBytesPerSecond, float(VoiceChunk * 4));
	while (UpSent < UpOut.Num() && UpBudget >= VoiceChunk)
	{
		const int32 N = FMath::Min(VoiceChunk, UpOut.Num() - UpSent);
		ServerTalkChunk(UpId, TArray<uint8>(UpOut.GetData() + UpSent, N));
		UpSent += N;
		UpBudget -= N;
	}
	if (UpSent >= UpOut.Num())
	{
		ServerTalkEnd(UpId, UpSeconds);
		bUpEnd = false;
		UpOut.Reset();
	}
}

void UDIRadioHands::ClientLine_Implementation(const FString& Line, float Seconds) { Show(Line, Seconds); }

void UDIRadioHands::ClientAnswered_Implementation() { bWaiting = false; }

void UDIRadioHands::ClientCallerMode_Implementation(const FString& Name) { PutThroughTo = Name; }

void UDIRadioHands::ClientVoice_Implementation(int32 Id, const TArray<uint8>& Bytes, bool bLast, float Weak)
{
	TArray<uint8>& In = VoiceIn.FindOrAdd(Id);
	// (At most a minute of voice: a lost end can't fill memory.)
	if (In.Num() + Bytes.Num() <= 16000 * 60) In.Append(Bytes);
	if (!bLast) return;
	TArray<uint8> All = MoveTemp(In);
	VoiceIn.Remove(Id);
	// (Older voices that never ended are dropped.)
	for (auto It = VoiceIn.CreateIterator(); It; ++It)
		if (It.Key() < Id - 8) It.RemoveCurrent();
	Play(All, Weak);
}

void UDIRadioHands::Play(const TArray<uint8>& MuLaw, float Weak)
{
	if (MuLaw.Num() == 0) return;
	std::vector<int16_t> V = DeadIronRadio::UnMuLaw(MuLaw.GetData(), size_t(MuLaw.Num()));
	DeadIronRadio::CBFilter(V, 16000, Weak, uint32(FMath::Rand()));
	USoundWaveProcedural* W = NewObject<USoundWaveProcedural>(this);
	W->SetSampleRate(16000);
	W->NumChannels = 1;
	W->Duration = float(V.size()) / 16000.f;
	W->SoundGroup = SOUNDGROUP_Voice;
	W->bLooping = false;
	W->QueueAudio(reinterpret_cast<const uint8*>(V.data()), int32(V.size() * 2));
	KeepVoice(W);
	UGameplayStatics::PlaySound2D(this, W, 0.9f);   // sound-reach: 2D, the CB set's speaker beside you
}

// ---- the host ----

void UDIRadioHands::HostVoice(int32 Id, const TArray<uint8>& MuLaw, float Weak)
{
	if (MuLaw.Num() == 0) return;
	// The host's own player hears it at once; a guest's comes down a little at a time (PumpDown).
	if (LocalPC())
	{
		Play(MuLaw, Weak);
		return;
	}
	if (DownOut.Num() >= 4) DownOut.RemoveAt(0);   // (a stuck connection never piles them up)
	FDIVoiceOut& O = DownOut.AddDefaulted_GetRef();
	O.Id = Id;
	O.Bytes = MuLaw;
	O.Weak = Weak;
}

void UDIRadioHands::PumpDown(float Dt)
{
	if (DownOut.IsEmpty())
	{
		DownBudget = 0.f;
		return;
	}
	DownBudget = FMath::Min(DownBudget + Dt * VoiceBytesPerSecond, float(VoiceChunk * 4));
	while (!DownOut.IsEmpty() && DownBudget >= VoiceChunk)
	{
		FDIVoiceOut& O = DownOut[0];
		const int32 N = FMath::Min(VoiceChunk, O.Bytes.Num() - O.Sent);
		const bool bLast = O.Sent + N >= O.Bytes.Num();
		ClientVoice(O.Id, TArray<uint8>(O.Bytes.GetData() + O.Sent, N), bLast, O.Weak);
		O.Sent += N;
		DownBudget -= FMath::Max(N, 1);
		if (bLast) DownOut.RemoveAt(0);
	}
}

void UDIRadioHands::ServerTalkChunk_Implementation(int32 Id, const TArray<uint8>& Bytes)
{
	if (Id != UpInId)
	{
		UpInId = Id;
		UpIn.Reset();
	}
	// (At most the talk limit and a little: 30 s of 16 kHz mu-law.)
	if (UpIn.Num() + Bytes.Num() <= 16000 * 30) UpIn.Append(Bytes);
}

void UDIRadioHands::ServerTalkEnd_Implementation(int32 Id, float Seconds)
{
	TArray<uint8> Words = Id == UpInId ? MoveTemp(UpIn) : TArray<uint8>();
	UpIn.Reset();
	UpInId = 0;
	UDIDirectorSubsystem* D = UDIDirectorSubsystem::Get(this);
	FDIDespatcher* Line = D ? D->HostLine() : nullptr;
	if (!Line || Words.Num() == 0 || !FMath::IsFinite(Seconds))
	{
		ClientAnswered();
		return;
	}
	Line->Heard(this, Words, FMath::Clamp(Seconds, 0.f, 30.f));
}

void UDIRadioHands::KeepVoice(USoundWaveProcedural* Voice)
{
	Voices.Add(Voice);
	while (Voices.Num() > 3) Voices.RemoveAt(0);
}
