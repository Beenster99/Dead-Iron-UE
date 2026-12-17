#include "Diagnosis/DIDiagnosisHands.h"
#include "Vehicle/DIPartIds.h"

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
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopHands.h"
#include "Wreck/DISurveyHands.h"
#include "Diagnosis/Recorder.h"
#include "TruckSound/DITruckSound.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace DIDiagnosisHandsDetail
{
const FName DiagBoardClaim(TEXT("diagnosisboard"));
const FName DiagFieldClaim(TEXT("diagnosisfield"));

// The test a place on her makes with what's in your hands, as the recorder names it (Sim/Diagnosis/Recorder.h
// ReadAt), or empty: none.
// The engine's (D3): the test a tool (none: empty hands) on a part of her makes, as the recorder names it, or empty.
FString DiagPartTest(FName Tool, bool bHandsEmpty, FName Part, const UDITeardownComponent* On)
{
	if (Part.IsNone()) return FString();
	const std::string T = bHandsEmpty ? std::string() : std::string(TCHAR_TO_UTF8(*Tool.ToString()));
	const char* P = DeadIronDiagnosis::PartTest(T, DIPartIds::Std(Part));
	if (!P) return FString();
	const FString Place(UTF8_TO_TCHAR(P));
	// (A wheel turned or rocked by hand: only once it's jacked clear of the ground.)
	if (Place.Contains(TEXT("wheels-spin")))
	{
		const FString W = Part.ToString();
		const int32 N = FCString::Atoi(*W.Mid(5));
		if (!On || !W.StartsWith(TEXT("wheel")) || !On->WheelClear(N)) return FString();
	}
	return Place;
}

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

// What a player's hands test where they look: the tool in their right hand (or their empty hands), and failing
// that the torch in their left (Kit/DIKitComponent TorchInLeft: the torch is held left, the right hand free).
FString DiagPartTestKit(const UDIKitComponent* K, FName Part, const UDITeardownComponent* On)
{
	FString Out = DiagPartTest(K->InHand(), K->HandsEmpty(), Part, On);
	if (Out.IsEmpty() && K->TorchInLeft()) Out = DiagPartTest(UDIKitComponent::TorchKind, false, Part, On);
	return Out;
}

FString DiagPlaceTestKit(const UDIKitComponent* K, EDIServicePoint P, const FDIFixView& V)
{
	FString Out = DiagPlaceTest(P, K->InHand(), K->HandsEmpty(), V);
	if (Out.IsEmpty() && K->TorchInLeft()) Out = DiagPlaceTest(P, UDIKitComponent::TorchKind, false, V);
	return Out;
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
	TickSpark(DeltaTime);
	Board = nullptr;
	Field = nullptr;
	APlayerController* PC = LocalPC();
	UDIDiagnosisSubsystem* D = UDIDiagnosisSubsystem::Get(this);
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	const APawn* Me = Cast<APawn>(GetOwner());
	if (!PC || !D || !Me || PC->bShowMouseCursor || (K && K->PanelOpen())) return;
	WatchTests(DeltaTime);
	WatchPartTests(DeltaTime);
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
	// With the clipboard, one of a wreck's parts looked at up close is surveyed (Docs/Wreck.md "Surveying"):
	// looked at anywhere else by her, the clipboard opens her card as below.
	if (!Board.IsValid() && bClip)
	{
		ADITruck* SurveyTruck = nullptr;
		FName SurveyPart;
		float SurveyDist = 0.f;
		UDISurveyHands* SH = UDISurveyHands::Of(GetOwner());
		if (SH && UDISurveyHands::Aimed(Me, PC, SurveyTruck, SurveyPart, SurveyDist))
		{
			if (K)
			{
				K->ClaimAim(SurveyDist, UDISurveyHands::Claim);
				if (K->ClaimedBy() != UDISurveyHands::Claim) return;
				K->SetPrompt(FString::Printf(TEXT("%s: survey %s"), *FDIPrompts::Key(EDIKey::Work), *UDISurveyHands::PartName(SurveyTruck, SurveyPart)));
			}
			if (FDIKeys::Just(PC, EDIKey::Interact) || FDIKeys::PadJust(PC, EDIKey::Interact))
			{
				if (K) K->TakeWorkPress(UDISurveyHands::Claim);
				SH->Survey(SurveyTruck, SurveyPart);
			}
			return;
		}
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
	const bool bTest = F && K && !K->Carrying() && F->Reachable(P).IsEmpty() && !DiagPlaceTestKit(K, P, F->View()).IsEmpty();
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

void UDIDiagnosisHands::WatchPartTests(float Dt)
{
	const UDIWorkshopHands* WH = GetOwner() ? GetOwner()->FindComponentByClass<UDIWorkshopHands>() : nullptr;
	const UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	UDITeardownComponent* T = WH ? WH->AimedTruck() : nullptr;
	const FName Part = WH ? WH->AimedPart() : NAME_None;
	const bool bTest = T && K && !K->Carrying() && !DiagPartTestKit(K, Part, T).IsEmpty();
	// The listening rod held there: this machine hears that spot up close, a knock or a whine to learn by ear (the person,
	// 16 Dec 2026). Every frame it stays; the truck's sound lets it go a moment after it comes off.
	if (bTest && K->InHand() == FName(TEXT("listeningRod")))
	{
		const DeadIronSim::EListen L = DeadIronSim::ListenAt(TCHAR_TO_UTF8(*DiagPartTestKit(K, Part, T)));
		const UDIFixComponent* F = T->Truck() ? T->Truck()->FindComponentByClass<UDIFixComponent>() : nullptr;
		if (L != DeadIronSim::EListen::None && F && F->TruckSound()) F->TruckSound()->NoteListening(L);
	}
	if (!bTest || PartOn.Get() != T || PartAt != Part)
	{
		PartOn = bTest ? T : nullptr;
		PartAt = bTest ? Part : NAME_None;
		PartHeld = 0.f;
		return;
	}
	const float Was = PartHeld;
	PartHeld += Dt;
	// (Held a moment, then told; again every few seconds it stays there: she may have warmed, or be cranking now.)
	if (FMath::FloorToInt(Was / (LookFor * 3.f) + 0.67f) != FMath::FloorToInt(PartHeld / (LookFor * 3.f) + 0.67f)) ServerLookedPart(T, Part);
}

void UDIDiagnosisHands::ServerLookedPart_Implementation(UDITeardownComponent* T, FName Part)
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIDiagnosisSubsystem* D = UDIDiagnosisSubsystem::Get(this);
	const UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	ADITruck* Truck = T ? T->Truck() : nullptr;
	if (!Who || !D || !K || !Truck || K->Carrying() || FVector::Dist(Who->GetActorLocation(), Truck->GetActorLocation()) > HostNear) return;
	const FString Place = DiagPartTestKit(K, Part, T);
	if (Place.IsEmpty()) return;
	D->HostLookedAt(Truck, Place, Who->GetPlayerState() ? Who->GetPlayerState()->GetPlayerName() : FString(TEXT("someone")));
	// The spark tester: its spark is seen in its gap, at the part it is held on.
	if (Place == TEXT("spark"))
	{
		const int32 Seen = D->HostSparkSeen(Truck);
		const UStaticMeshComponent* PM = T->MeshOf(Part);
		if (Seen >= 0) ClientSpark(PM ? PM->Bounds.Origin : Truck->GetActorLocation(), uint8(Seen));
	}
}

void UDIDiagnosisHands::ClientSpark_Implementation(FVector_NetQuantize At, uint8 Strength)
{
	SparkAt = At;
	SparkStrength = Strength;
	SparkLeft = SparkSeconds;
	SparkClock = 0.f;
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner()))
		K->Say(Strength >= 2 ? TEXT("The tester's gap cracks with a fat blue spark") : Strength == 1 ? TEXT("A thin yellow thread of a spark in the tester's gap")
			: TEXT("Nothing in the tester's gap: no spark"), 4.f);
}

void UDIDiagnosisHands::TickSpark(float Dt)
{
	if (SparkLeft <= 0.f)
	{
		if (SparkLight && SparkLight->IsVisible()) SparkLight->SetVisibility(false);
		if (SparkBead && SparkBead->IsVisible()) SparkBead->SetVisibility(false);
		return;
	}
	SparkLeft -= Dt;
	SparkClock += Dt;
	const APlayerController* PC = LocalPC();
	if (!PC || SparkStrength == 0) return;
	if (!SparkLight)
	{
		SparkLight = NewObject<UPointLightComponent>(GetOwner());
		SparkLight->SetupAttachment(GetOwner()->GetRootComponent());
		SparkLight->SetUsingAbsoluteLocation(true);
		SparkLight->SetMobility(EComponentMobility::Movable);
		SparkLight->SetCastShadows(false);
		SparkLight->SetAttenuationRadius(140.f);
		SparkLight->SetIntensityUnits(ELightUnits::Lumens);
		SparkLight->RegisterComponent();
		SparkBead = NewObject<UStaticMeshComponent>(GetOwner());
		SparkBead->SetupAttachment(GetOwner()->GetRootComponent());
		SparkBead->SetUsingAbsoluteLocation(true);
		SparkBead->SetUsingAbsoluteRotation(true);
		SparkBead->SetUsingAbsoluteScale(true);
		SparkBead->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SparkBead->SetCastShadow(false);
		SparkBead->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
		SparkBead->RegisterComponent();
		// (The work lights' lens: an emissive that shows whatever the exposure. Lights/DIWorkLight.h GlowOn.)
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lights/M_DIWorkLens.M_DIWorkLens"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			SparkLook = UMaterialInstanceDynamic::Create(M, this);
			SparkBead->SetMaterial(0, SparkLook);
		}
	}
	// In the tester's gap: a hand's breadth out from the part towards your eye. It jumps as she turns over: a crack
	// some eight times a second, each a frame or two long, the weak one thinner, yellower and missing beats.
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const FVector At = SparkAt + (Eye - SparkAt).GetSafeNormal() * 9.0;
	const bool bStrong = SparkStrength >= 2;
	const float Beat = FMath::Frac(SparkClock * 8.f);
	const int32 Nth = FMath::FloorToInt(SparkClock * 8.f);
	const bool bOn = Beat < 0.3f && (bStrong || (Nth * 7 + 3) % 5 < 3);
	const FLinearColor Colour = bStrong ? FLinearColor(0.55f, 0.75f, 1.f) : FLinearColor(1.f, 0.72f, 0.25f);
	SparkLight->SetWorldLocation(At);
	SparkLight->SetLightColor(Colour);
	SparkLight->SetIntensity(bStrong ? 260.f : 70.f);
	SparkLight->SetVisibility(bOn);
	const float Size = (bStrong ? 1.5f : 0.8f) * (0.8f + 0.4f * FMath::Frac(float(Nth) * 0.618f));
	SparkBead->SetWorldLocation(At + FVector(0.0, 0.0, 0.6 * FMath::Sin(float(Nth) * 2.4f)));
	SparkBead->SetWorldScale3D(FVector(Size * 0.4f, Size * 0.4f, Size) / 100.f);
	SparkBead->SetVisibility(bOn);
	if (SparkLook)
	{
		SparkLook->SetScalarParameterValue(TEXT("Glow"), bStrong ? 9.f : 4.f);
		SparkLook->SetVectorParameterValue(TEXT("Colour"), Colour);
	}
}

void UDIDiagnosisHands::ServerLooked_Implementation(UDIFixComponent* F, EDIServicePoint P)
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIDiagnosisSubsystem* D = UDIDiagnosisSubsystem::Get(this);
	const UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	ADITruck* T = F ? F->Truck() : nullptr;
	FVector At;
	if (!Who || !D || !K || !T || K->Carrying() || !F->PointAt(P, At) || FVector::Dist(Who->GetActorLocation(), At) > UDIFixHands::HostNear) return;
	const FString Place = DiagPlaceTestKit(K, P, F->View());
	if (Place.IsEmpty() || !F->Reachable(P).IsEmpty()) return;
	D->HostLookedAt(T, Place, Who->GetPlayerState() ? Who->GetPlayerState()->GetPlayerName() : FString(TEXT("someone")));
}

void UDIDiagnosisHands::ClientSay_Implementation(const FString& S)
{
	Said = S;
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S, 5.f);
}
