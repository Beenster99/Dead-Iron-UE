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
	ToastLeft = 7.f;
	// A call-in or a call back's answer, spoken in the caller's own voice (Docs/Despatcher.md).
	if (C.Clue >= 0 && Despatch) Despatch->SpeakCall(C.Caller, C.Text, InCabAway() ? 0.5f : 0.f);
}

void UDIRadioHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	APlayerController* PC = LocalPC();
	if (!PC) return;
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
		if (!Despatch) Despatch = MakeUnique<FDIDespatcher>(this);
		const bool bTalk = DPC && !DPC->IsMenuUp() && FDIKeys::Down(PC, EDIKey::Talk);
		Despatch->Tick(DeltaTime, bTalk, AtSet());
		if (!Despatch->Status().IsEmpty()) FDIPrompts::Add(Despatch->Status(), FColor(255, 214, 140), DeadIronPrompts::EKind::Said);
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

void UDIRadioHands::KeepVoice(USoundWaveProcedural* Voice)
{
	Voices.Add(Voice);
	while (Voices.Num() > 3) Voices.RemoveAt(0);
}

void UDIRadioHands::ServerAsk_Implementation(const FString& Question, bool bCaller)
{
	FString System, Turn, SheetText, Scripted, Caller;
	float Weak = 0.f;
	if (UDIDirectorSubsystem* D = UDIDirectorSubsystem::Get(this)) D->HostDespatch(Pawn(), Question.Left(400), bCaller, System, Turn, SheetText, Scripted, Caller, Weak);
	ClientDespatch(Question.Left(400), bCaller, System, Turn, SheetText, Scripted, Caller, Weak);
}

void UDIRadioHands::ClientDespatch_Implementation(const FString& Question, bool bCaller, const FString& System, const FString& Turn, const FString& SheetText, const FString& Scripted, const FString& Caller, float Weak)
{
	if (Despatch) Despatch->Answer(Question, bCaller, System, Turn, SheetText, Scripted, Caller, Weak);
}
