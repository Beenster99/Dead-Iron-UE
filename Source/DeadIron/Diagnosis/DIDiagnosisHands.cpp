#include "Diagnosis/DIDiagnosisHands.h"

#include "DeadIron.h"
#include "Diagnosis/DIDiagnosisSubsystem.h"
#include "Diagnosis/SDIDiagnosisPanel.h"
#include "Engine/World.h"
#include "Fix/DIFixComponent.h"
#include "Fix/DIFixHands.h"
#include "Game/DIKeys.h"
#include "Game/DIPlayerController.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "UI/DIPrompts.h"
#include "Vehicle/DITruck.h"

namespace DIDiagnosisHandsDetail
{
const FName DiagBoardClaim(TEXT("diagnosisboard"));
const FName DiagFieldClaim(TEXT("diagnosisfield"));

// The test a place on her makes with what's in your hands, as the recorder names it (Sim/Diagnosis/Recorder.h
// ReadAt), or empty: none.
FString DiagPlaceTest(EDIServicePoint P, FName Tool, bool bHandsEmpty, const FDIFixView& V)
{
	const int32 Wheel = UDIFixComponent::WheelOf(P);
	if (Wheel >= 0) return Tool == TEXT("pump") ? FString::Printf(TEXT("tyre%d"), Wheel) : FString();
	switch (P)
	{
	case EDIServicePoint::Terminals: return Tool == TEXT("multimeter") ? FString(TEXT("terminals")) : FString();
	case EDIServicePoint::DrainTap: return bHandsEmpty ? FString(TEXT("bowl")) : FString();
	case EDIServicePoint::Starter: return bHandsEmpty || Tool == TEXT("dispersant") ? FString(TEXT("starter")) : FString();
	case EDIServicePoint::FuelCap: return V.bFuelCap && bHandsEmpty ? FString(TEXT("tank")) : FString();
	default: return FString();
	}
}
} // namespace DIDiagnosisHandsDetail
using namespace DIDiagnosisHandsDetail;

UDIDiagnosisHands::UDIDiagnosisHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (After the kit's own tick, which clears the line other areas add to its prompt.)
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

APlayerController* UDIDiagnosisHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

bool UDIDiagnosisHands::HoldsClipboard() const
{
	const UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	const ADIKitItem* C = K ? K->Carrying() : nullptr;
	return C && C->Kind() == UDIDiagnosisSubsystem::ClipboardKind;
}

void UDIDiagnosisHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Board = nullptr;
	Field = nullptr;
	APlayerController* PC = LocalPC();
	UDIDiagnosisSubsystem* D = UDIDiagnosisSubsystem::Get(this);
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	const APawn* Me = Cast<APawn>(GetOwner());
	if (!PC || !D || !Me || PC->bShowMouseCursor || (K && K->PanelOpen())) return;
	WatchTests(DeltaTime);
	const bool bClip = HoldsClipboard();
	// (Hands full of anything but the clipboard: put it down first.)
	if (K && (!K->HandsBusyWith().IsNone() || (K->Carrying() && !bClip))) return;
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const FVector Dir = Look.Vector();
	// The board, looked at within reach.
	float BoardD = Reach;
	for (const TWeakObjectPtr<AActor>& A : D->Boards())
	{
		if (!A.IsValid()) continue;
		FVector Mid, Half;
		A->GetActorBounds(true, Mid, Half);
		const FVector To = Mid - Eye;
		const float Dist = float(To.Size());
		if (Dist >= BoardD || Dist < 1.f || FVector::DotProduct(To / Dist, Dir) < 0.82f) continue;
		BoardD = Dist;
		Board = A.Get();
	}
	// Or, with the clipboard, the truck you stand by.
	if (!Board.IsValid() && bClip) Field = D->TruckNear(Me->GetActorLocation(), FieldNear);
	if (!Board.IsValid() && !Field.IsValid()) return;
	const FName Claim = Board.IsValid() ? DiagBoardClaim : DiagFieldClaim;
	if (K)
	{
		K->ClaimAim(Board.IsValid() ? BoardD : FieldNear, Claim);
		if (K->ClaimedBy() != Claim) return;
		const FString Keys = FDIPrompts::Key(EDIKey::Work);
		if (Board.IsValid()) K->SetPrompt(FString::Printf(TEXT("%s: the fault-finding board"), *Keys));
		else K->SetPrompt(FString::Printf(TEXT("%s: the job card for %s"), *Keys, *UDIDiagnosisSubsystem::TitleOf(Field.Get())));
	}
	if (FDIKeys::Just(PC, EDIKey::Interact) || FDIKeys::PadJust(PC, EDIKey::Interact))
	{
		// (The press opens the card: it doesn't also put the clipboard down.)
		if (K && bClip) K->TakeWorkPress(Claim);
		Open(Board.IsValid() ? nullptr : Field.Get());
	}
}

void UDIDiagnosisHands::Open(ADITruck* Truck)
{
	ADIPlayerController* PC = Cast<ADIPlayerController>(LocalPC());
	if (!PC || PC->IsMenuUp()) return;
	TSharedRef<SDIDiagnosisPanel> Panel = SNew(SDIDiagnosisPanel).Hands(this).Truck(Truck);
	PC->OpenPanel(Panel, Panel->FirstButton());
}

void UDIDiagnosisHands::Send(const FString& Line) { ServerCommand(Line); }

bool UDIDiagnosisHands::HostMay(const FString& TruckKey, bool bBoardOnly) const
{
	const APawn* Who = Cast<APawn>(GetOwner());
	UDIDiagnosisSubsystem* D = UDIDiagnosisSubsystem::Get(this);
	if (!Who || !D) return false;
	for (const TWeakObjectPtr<AActor>& A : D->Boards())
		if (A.IsValid() && FVector::Dist(A->GetActorLocation(), Who->GetActorLocation()) < HostNear) return true;
	if (bBoardOnly || !HoldsClipboard()) return false;
	const ADITruck* T = D->TruckOf(TruckKey);
	return T && D->TruckNear(Who->GetActorLocation(), FieldNear * 1.5f) == T;
}

void UDIDiagnosisHands::ServerCommand_Implementation(const FString& Line)
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIDiagnosisSubsystem* D = UDIDiagnosisSubsystem::Get(this);
	if (!Who || !D || Line.Len() > 2000) return;
	TArray<FString> W;
	Line.ParseIntoArray(W, TEXT("\t"), false);
	if (W.Num() == 0) return;
	// The drop-down and the board's view are the board's own; a card can be worked from the clipboard too.
	const FString Op = W[0].ToLower();
	const bool bBoardOnly = Op == TEXT("bay") || Op == TEXT("mode");
	if (!HostMay(W.Num() > 1 ? W[1] : FString(), bBoardOnly))
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] diagnosis: %s sent '%s' from away from the board"), *Who->GetName(), *Op);
		return;
	}
	const FString Name = Who->GetPlayerState() ? Who->GetPlayerState()->GetPlayerName() : FString(TEXT("someone"));
	FString Why;
	if (!D->HostApply(Line, Name, &Why) && !Why.IsEmpty()) ClientSay(Why);
}

void UDIDiagnosisHands::WatchTests(float Dt)
{
	const UDIFixHands* FH = GetOwner() ? GetOwner()->FindComponentByClass<UDIFixHands>() : nullptr;
	const UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	UDIFixComponent* F = FH ? FH->AimedTruck() : nullptr;
	const EDIServicePoint P = FH ? FH->Aimed() : EDIServicePoint::None;
	const bool bTest = F && K && !K->Carrying() && F->Reachable(P).IsEmpty() && !DiagPlaceTest(P, K->InHand(), K->HandsEmpty(), F->View()).IsEmpty();
	if (!bTest || LookOn.Get() != F || LookAt != P)
	{
		LookOn = bTest ? F : nullptr;
		LookAt = bTest ? P : EDIServicePoint::None;
		LookHeld = 0.f;
		return;
	}
	// Held a moment, then told; the meter again each second it stays on (her volts while she cranks).
	const float Was = LookHeld;
	LookHeld += Dt;
	if (Was < LookFor && LookHeld >= LookFor) ServerLooked(F, P);
	else if (P == EDIServicePoint::Terminals && FMath::FloorToInt(Was / LookFor) != FMath::FloorToInt(LookHeld / LookFor)) ServerLooked(F, P);
}

void UDIDiagnosisHands::ServerLooked_Implementation(UDIFixComponent* F, EDIServicePoint P)
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIDiagnosisSubsystem* D = UDIDiagnosisSubsystem::Get(this);
	const UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	ADITruck* T = F ? F->Truck() : nullptr;
	FVector At;
	if (!Who || !D || !K || !T || K->Carrying() || !F->PointAt(P, At) || FVector::Dist(Who->GetActorLocation(), At) > UDIFixHands::HostNear) return;
	const FString Place = DiagPlaceTest(P, K->InHand(), K->HandsEmpty(), F->View());
	if (Place.IsEmpty() || !F->Reachable(P).IsEmpty()) return;
	D->HostLookedAt(T, Place, Who->GetPlayerState() ? Who->GetPlayerState()->GetPlayerName() : FString(TEXT("someone")));
}

void UDIDiagnosisHands::ClientSay_Implementation(const FString& S)
{
	Said = S;
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S, 5.f);
}
