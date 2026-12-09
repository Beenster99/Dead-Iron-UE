#include "Fix/DIMachineHands.h"
#include "UI/Front/DIStyle.h"
#include "Game/DIKeys.h"
// [front end] Keys from Settings > Controller > Key bindings (Game/DIKeys.h), either slot, or the action's
// controller button (Game/DIKeys, Docs/Controller.md), as the fix hands read them.
#define DI_PRESSED(A) (FDIKeys::Any(EDIKey::A, [this](const FKey& InKey) { return Pressed(InKey); }) || FDIKeys::PadJust(LocalPC(), EDIKey::A))
#define DI_DOWN(A) (FDIKeys::Any(EDIKey::A, [this](const FKey& InKey) { return Down(InKey); }) || FDIKeys::PadDown(LocalPC(), EDIKey::A))

#include "CanvasItem.h"
#include "DeadIron.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Diagnosis/DIDiagnosisSubsystem.h"
#include "Fix/DIMachineLook.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Sim/Fix/MachineRules.h"
#include "Vehicle/DITruck.h"

namespace DIMachineHandsDetail
{
namespace M = DeadIronFix::Machine;
const FName MachineClaim(TEXT("machine"));
// How near the look must pass a place to be at it (cm), and how much more for each metre away.
float RadiusOf(const FString& P)
{
	if (P.StartsWith(TEXT("track")) || P.StartsWith(TEXT("wheels"))) return 45.f;
	if (P.StartsWith(TEXT("upg_"))) return 30.f;
	if (P == TEXT("trailerPlug")) return 10.f;
	return 22.f;
}
bool IsTensioner(const FString& P) { return P.StartsWith(TEXT("tensioner")); }
bool IsWheels(const FString& P) { return P.StartsWith(TEXT("wheels")); }
int32 SideOf(const FString& P) { return P.EndsWith(TEXT("R")) ? 1 : 0; }
// The place on her a spare goes, for a place looked at: a track link at the track, a sprocket ring at the
// sprocket; the rest at the place they are named for.
bool SpareGoes(const M::SpareFor& S, const FString& P)
{
	for (const std::string& Slot : M::SpareSlots(S))
		if (P == UTF8_TO_TCHAR(Slot.c_str())) return true;
	return false;
}
} // namespace DIMachineHandsDetail
using namespace DIMachineHandsDetail;

UDIMachineHands::UDIMachineHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	SetIsReplicatedByDefault(true);
}

APawn* UDIMachineHands::Pawn() const { return Cast<APawn>(GetOwner()); }

APlayerController* UDIMachineHands::LocalPC() const
{
	const APawn* P = Pawn();
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

UDIKitComponent* UDIMachineHands::Kit() const { return UDIKitComponent::Of(GetOwner()); }

void UDIMachineHands::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() != NM_DedicatedServer) HudHandle = AHUD::OnHUDPostRender.AddUObject(this, &UDIMachineHands::DrawHud);
	// (Ticks before the kit, as the fix hands do, so its claim on the look is in before the kit looks.)
	if (UDIKitComponent* K = Kit()) K->PrimaryComponentTick.AddPrerequisite(this, PrimaryComponentTick);
}

void UDIMachineHands::EndPlay(const EEndPlayReason::Type Reason)
{
	AHUD::OnHUDPostRender.Remove(HudHandle);
	Super::EndPlay(Reason);
}

bool UDIMachineHands::Pressed(const FKey& K) const
{
	const APlayerController* PC = LocalPC();
	return PC && PC->WasInputKeyJustPressed(K);
}

bool UDIMachineHands::Down(const FKey& K) const
{
	const APlayerController* PC = LocalPC();
	return PC && PC->IsInputKeyDown(K);
}

void UDIMachineHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (LocalPC()) Local(DeltaTime);
}

bool UDIMachineHands::Wants(FName Place) const
{
	const UDIKitComponent* K = Kit();
	if (!K) return false;
	const FString P = Place.ToString();
	if (const ADIKitItem* C = K->Carrying())
	{
		const M::SpareFor* S = M::SpareOf(TCHAR_TO_UTF8(*C->Kind().ToString()));
		return S && SpareGoes(*S, P);
	}
	const FName Tool = K->InHand();
	if (Tool == TEXT("spanner")) return IsTensioner(P);
	if (Tool == TEXT("oilcan")) return IsWheels(P);
	return K->HandsEmpty();
}

void UDIMachineHands::LookAlong()
{
	AimLook = nullptr;
	AimPlace = NAME_None;
	AimDist = 1e9f;
	APlayerController* PC = LocalPC();
	UDIKitComponent* K = Kit();
	if (!PC || !K || !K->HandsBusyWith().IsNone()) return;
	FVector Eye;
	FRotator Rot;
	PC->GetPlayerViewPoint(Eye, Rot);
	const FVector Dir = Rot.Vector();
	for (TActorIterator<ADITruck> It(GetWorld()); It; ++It)
	{
		ADITruck* T = *It;
		UDIMachineLook* L = T ? UDIMachineLook::Of(T) : nullptr;
		if (!L || FVector::DistSquared(T->GetActorLocation(), Eye) > FMath::Square(1500.0)) continue;
		// Her places: the ones she shows a reading for, and (a spare carried) every slot it could go in.
		TArray<FName> Places;
		for (const FDIMachineReading& R : L->Readings()) Places.AddUnique(R.Place);
		for (const FName& P : Places)
		{
			if (!Wants(P)) continue;
			FVector At;
			if (!L->PlaceAt(P, At)) continue;
			const float D = float(FVector::DotProduct(At - Eye, Dir));
			if (D <= 0.f || D > Reach || D >= AimDist) continue;
			if (FVector::Dist(Eye + Dir * D, At) > RadiusOf(P.ToString()) + 0.03f * D) continue;
			AimLook = L;
			AimPlace = P;
			AimDist = D;
		}
	}
}

void UDIMachineHands::Local(float Dt)
{
	APlayerController* PC = LocalPC();
	UDIKitComponent* K = Kit();
	Inset.Reset();
	InsetTitle.Reset();
	if (!PC || !K || PC->bShowMouseCursor || K->PanelOpen())
	{
		Held = 0.f;
		return;
	}
	LookAlong();
	UDIMachineLook* L = AimLook.Get();
	if (!L || AimPlace.IsNone())
	{
		Held = 0.f;
		bHeldDone = false;
		return;
	}
	// Nearer than what the kit and the workshop look at: ours (as the fix hands claim theirs).
	K->ClaimAim(FMath::Max(1.f, AimDist - 30.f), MachineClaim);
	const FDIMachineReading* R = L->ReadingAt(AimPlace);
	const FString P = AimPlace.ToString();
	if (R)
	{
		InsetTitle = R->Title;
		Inset.Add(R->Seen);
	}
	if (const ADIKitItem* C = K->Carrying())
	{
		const M::SpareFor* S = M::SpareOf(TCHAR_TO_UTF8(*C->Kind().ToString()));
		const FString Name = S ? FString(UTF8_TO_TCHAR(S->Name)) : FString(TEXT("spare"));
		const FString Where = R ? R->Title.Left(1) + R->Title.Mid(1).ToLower() : P;
		K->SetPrompt(FString::Printf(TEXT("%s   Left mouse: fit the %s"), *Where, *Name));
		if (DI_PRESSED(Work))
		{
			K->TakeWorkPress(MachineClaim);
			ServerFit(L, AimPlace);
		}
		return;
	}
	const FName Tool = K->InHand();
	const bool bTensioner = Tool == TEXT("spanner") && IsTensioner(P);
	const bool bOil = Tool == TEXT("oilcan") && IsWheels(P);
	if (bTensioner || bOil)
	{
		const FDIMachineReading* Track = L->ReadingAt(FName(FString(TEXT("track")) + (SideOf(P) ? TEXT("R") : TEXT("L"))));
		const bool bSlack = Track && Track->Seen.Contains(TEXT("hand's breadth"));
		const bool bOff = Track && Track->Answer != FName(TEXT("on"));
		K->SetPrompt(bOil ? FString(TEXT("Her road wheels   Hold left mouse: penetrating oil into the hubs"))
						  : FString::Printf(TEXT("Her tensioner   Hold left mouse: %s"), bOff ? TEXT("slacken it, to walk the track on") : (bSlack ? TEXT("take it up") : TEXT("slacken it"))));
		if (DI_DOWN(Work))
		{
			Held += Dt;
			if (Held >= HoldFor && !bHeldDone)
			{
				bHeldDone = true;
				if (bOil) ServerOil(L, AimPlace);
				else ServerTension(L, AimPlace);
			}
		}
		else
		{
			Held = 0.f;
			bHeldDone = false;
		}
		return;
	}
	if (R) K->SetPrompt(R->Title.Left(1) + R->Title.Mid(1).ToLower() + TEXT(": ") + R->Seen);
	// Looked at for a moment with empty hands: the look writes its answer on her card (the board's D2).
	if (R && K->HandsEmpty())
	{
		if (LookedLook.Get() != L || LookedPlace != AimPlace)
		{
			LookedLook = L;
			LookedPlace = AimPlace;
			LookedFor = 0.f;
		}
		const float Was = LookedFor;
		LookedFor += Dt;
		if (Was < 0.6f && LookedFor >= 0.6f) ServerLooked(L, AimPlace);
	}
}

void UDIMachineHands::DrawHud(AHUD* Hud, UCanvas* Canvas)
{
	const APawn* P = Pawn();
	if (!Hud || !Canvas || !P || Hud->GetOwningPawn() != P || !LocalPC() || Inset.Num() == 0) return;
	UFont* Font = FDIStyle::Font(EDIFace::Label);
	UFont* Small = FDIStyle::Font(EDIFace::Value);
	if (!Font || !Small) return;
	// A small panel to the right of the middle: what is seen there (the fix hands' look).
	float W = 0, H = 0, Wi = 0, Hi = 0;
	for (const FString& L : Inset)
	{
		Canvas->StrLen(Font, L, Wi, Hi);
		W = FMath::Max(W, Wi);
		H += Hi + 4.f;
	}
	const float X = Canvas->ClipX * 0.5f + 90.f, Y = Canvas->ClipY * 0.5f - 60.f;
	FCanvasTileItem Back(FVector2D(X - 10.f, Y - 24.f), FVector2D(W + 20.f, H + 34.f), FLinearColor(0.02f, 0.02f, 0.02f, 0.75f));
	Back.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Back);
	Canvas->SetDrawColor(FColor(200, 190, 150));
	Canvas->DrawText(Small, InsetTitle, X, Y - 20.f);
	float Ly = Y;
	Canvas->SetDrawColor(FColor(255, 245, 220));
	for (const FString& L : Inset)
	{
		Canvas->DrawText(Font, L, X, Ly);
		Canvas->StrLen(Font, L, Wi, Hi);
		Ly += Hi + 4.f;
	}
}

// ---- host ----

bool UDIMachineHands::HostNearTo(UDIMachineLook* L, FName Place) const
{
	FVector At;
	const AActor* O = GetOwner();
	if (L && O && L->PlaceAt(Place, At) && FVector::DistSquared(O->GetActorLocation(), At) <= FMath::Square(HostNear)) return true;
	UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] machine hands: %s too far from %s"), O ? *O->GetName() : TEXT("-"), *Place.ToString());
	return false;
}

FString UDIMachineHands::HostFit(UDIMachineLook* L, FName Place)
{
	UDIKitComponent* K = Kit();
	ADIKitItem* C = K ? K->Carrying() : nullptr;
	if (!C || !L || !HostNearTo(L, Place)) return FString();
	const FString Said = L->HostFit(C->Kind(), Place);
	// Fitted: the spare is hers now. Not needed (her part is sound) or the wrong place: kept in the hands.
	if (Said.StartsWith(TEXT("A new")))
	{
		K->HostReleaseCarried();
		C->Destroy();
	}
	return Said;
}

FString UDIMachineHands::HostTension(UDIMachineLook* L, FName Place)
{
	const UDIKitComponent* K = Kit();
	if (!K || K->InHand() != TEXT("spanner") || !L || !HostNearTo(L, Place)) return FString();
	// Slackened if it's tight, taken up if it's slack (the reading says which).
	const int32 S = SideOf(Place.ToString());
	const FDIMachineReading* Track = L->ReadingAt(FName(FString(TEXT("track")) + (S ? TEXT("R") : TEXT("L"))));
	// (A track off her: slacken, so it can be walked back on. On her: take up a slack one, slacken a tight one.)
	const bool bOff = Track && Track->Answer != FName(TEXT("on"));
	const bool bSlack = Track && Track->Seen.Contains(TEXT("hand's breadth"));
	return L->HostTension(S, !bOff && bSlack);
}

FString UDIMachineHands::HostOil(UDIMachineLook* L, FName Place)
{
	const UDIKitComponent* K = Kit();
	if (!K || K->InHand() != TEXT("oilcan") || !L || !HostNearTo(L, Place)) return FString();
	return L->HostOil(SideOf(Place.ToString()));
}

void UDIMachineHands::ServerFit_Implementation(UDIMachineLook* L, FName Place) { ClientSay(HostFit(L, Place)); }
void UDIMachineHands::ServerTension_Implementation(UDIMachineLook* L, FName Place) { ClientSay(HostTension(L, Place)); }
void UDIMachineHands::ServerOil_Implementation(UDIMachineLook* L, FName Place) { ClientSay(HostOil(L, Place)); }

void UDIMachineHands::ServerLooked_Implementation(UDIMachineLook* L, FName Place)
{
	const UDIKitComponent* K = Kit();
	UDIDiagnosisSubsystem* D = UDIDiagnosisSubsystem::Get(this);
	if (!K || !K->HandsEmpty() || !L || !D || !HostNearTo(L, Place)) return;
	const APawn* P = Pawn();
	const FString Who = P && P->GetPlayerState() ? P->GetPlayerState()->GetPlayerName() : FString(TEXT("someone"));
	for (const TPair<FString, FString>& A : L->HostAnswersAt(Place)) D->HostTestAnswer(L->Truck(), A.Key, A.Value, Who);
}

void UDIMachineHands::ClientSay_Implementation(const FString& S)
{
	if (S.IsEmpty()) return;
	if (UDIKitComponent* K = Kit()) K->Say(S);
}
