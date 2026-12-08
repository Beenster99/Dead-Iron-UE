#include "Charger/DIBatteryCharger.h"

#include "CableComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/Charger.h"
#include "Game/DIKeys.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Look/DIFittings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UI/DIPrompts.h"
#include "Upgrades/DIUpgradeSubsystem.h"

namespace DIChargerDetail
{
const TCHAR* UpgradeId = TEXT("battery_charger");
// The model's own points (Tools/upgrades/blender_kit_models.py battery_charger; cm: x across, y out of its
// front, z up from its base). Its panel and hooks are the same either side of its middle, so a mirrored import
// changes nothing.
const FVector SwitchOn(0.0, 14.0, 7.5);
const FVector DisplayOn(0.0, 13.45, 16.5);
const FVector LeadOn[2] = {FVector(13.0, 14.5, 3.5), FVector(-13.0, 14.5, 3.5)};
const FVector ParkOn[2] = {FVector(19.5, 0.0, 10.5), FVector(-19.5, 0.0, 10.5)};
const FVector MiddleOn(0.0, 0.0, 12.0);
} // namespace DIChargerDetail
using namespace DIChargerDetail;

const FName ADIBatteryCharger::ClampBusyName(TEXT("charger clamps"));
const FName UDIChargerHands::Claim(TEXT("charger"));

ADIBatteryCharger::ADIBatteryCharger()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Root->SetMobility(EComponentMobility::Movable);
	const auto Clamp = [this](const TCHAR* Name) {
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Root);
		C->SetUsingAbsoluteLocation(true);
		C->SetUsingAbsoluteRotation(true);
		C->SetUsingAbsoluteScale(true);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		return C;
	};
	ClampRed = Clamp(TEXT("ClampRed"));
	ClampBlack = Clamp(TEXT("ClampBlack"));
	const auto Cable = [this](const TCHAR* Name, UStaticMeshComponent* To) {
		UCableComponent* C = CreateDefaultSubobject<UCableComponent>(Name);
		C->SetupAttachment(Root);
		C->SetUsingAbsoluteLocation(true);
		C->NumSegments = 14;
		C->CableWidth = 0.9f;
		C->NumSides = 5;
		C->bEnableCollision = true;
		C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		C->SetCollisionObjectType(ECC_WorldDynamic);
		C->SetCollisionResponseToAllChannels(ECR_Ignore);
		C->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		C->SetGenerateOverlapEvents(false);
		C->SetCastShadow(false);
		C->bAttachEnd = true;
		// (To the clamp's lead socket, where the lead goes into the back of its handle.)
		C->SetAttachEndToComponent(To, TEXT("Lead"));
		C->EndLocation = FVector::ZeroVector;
		return C;
	};
	LeadRed = Cable(TEXT("LeadRed"), ClampRed);
	LeadBlack = Cable(TEXT("LeadBlack"), ClampBlack);
	Screen = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Screen"));
	Screen->SetupAttachment(Root);
	Screen->SetUsingAbsoluteLocation(true);
	Screen->SetUsingAbsoluteRotation(true);
	Screen->SetHorizontalAlignment(EHTA_Center);
	Screen->SetVerticalAlignment(EVRTA_TextCenter);
	Screen->SetWorldSize(3.2f);
	Screen->SetTextRenderColor(FColor(120, 255, 130));
	Screen->SetCastShadow(false);
	Screen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Screen->SetMobility(EComponentMobility::Movable);
}

void ADIBatteryCharger::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIBatteryCharger, ClampState);
	DOREPLIFETIME(ADIBatteryCharger, Holder);
	DOREPLIFETIME(ADIBatteryCharger, Pair);
	DOREPLIFETIME(ADIBatteryCharger, bOn);
}

ADIBatteryCharger* ADIBatteryCharger::Find(const UObject* WorldContext)
{
	UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!W) return nullptr;
	for (TActorIterator<ADIBatteryCharger> It(W); It; ++It) return *It;
	return nullptr;
}

ADIBatteryCharger* ADIBatteryCharger::HostEnsure(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client) return nullptr;
	if (ADIBatteryCharger* Have = Find(World)) return Have;
	UDIUpgradeSubsystem* Up = UDIUpgradeSubsystem::Get(World);
	if (!Up || Up->PropsOf(UpgradeId).Num() == 0) return nullptr;
	ADIBatteryCharger* C = World->SpawnActor<ADIBatteryCharger>(ADIBatteryCharger::StaticClass(), FTransform::Identity);
	if (C) { UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] charger: the battery charger's leads and display are on its prop")); }
	return C;
}

bool ADIBatteryCharger::IsPair(const ADIKitItem* It) { return It && It->Kind() == FName(TEXT("batteries")); }

float ADIBatteryCharger::ChargeOf(const ADIKitItem* P) { return IsPair(P) ? float(DeadIronFix::PairCharge(P->Amount())) : 0.f; }

void ADIBatteryCharger::HostSetCharge(ADIKitItem* P, float Pct)
{
	if (IsPair(P) && P->HasAuthority()) P->HostSetAmount(float(DeadIronFix::PairAmount(Pct)));
}

AActor* ADIBatteryCharger::Prop() const
{
	UDIUpgradeSubsystem* Up = UDIUpgradeSubsystem::Get(this);
	if (!Up || !Up->Owns(UpgradeId)) return nullptr;
	if (!PropFound.IsValid())
	{
		const TArray<AActor*> Props = Up->PropsOf(UpgradeId);
		PropFound = Props.Num() > 0 ? Props[0] : nullptr;
	}
	return PropFound.Get();
}

FVector ADIBatteryCharger::OnProp(const FVector& Local) const
{
	const AActor* P = Prop();
	return P ? P->GetActorTransform().TransformPosition(Local) : GetActorLocation();
}

FVector ADIBatteryCharger::SwitchAt() const { return OnProp(SwitchOn); }
FVector ADIBatteryCharger::DisplayAt() const { return OnProp(DisplayOn); }
FVector ADIBatteryCharger::Middle() const { return OnProp(MiddleOn); }

FVector ADIBatteryCharger::ClampAt(int32 Which) const
{
	const int32 i = Which == 0 ? 0 : 1;
	if (ClampState == EDIChargerClamps::Hand && IsValid(Holder))
	{
		// Low in front of them, one in each hand.
		const FRotator View = Holder->IsLocallyControlled() && Holder->GetController() ? Holder->GetController()->GetControlRotation() : Holder->GetBaseAimRotation();
		const FVector Right = FRotationMatrix(FRotator(0.f, View.Yaw, 0.f)).GetUnitAxis(EAxis::Y);
		return Holder->GetPawnViewLocation() + View.Vector() * 42.0 + Right * (i == 0 ? 13.0 : -13.0) - FVector(0, 0, 24);
	}
	if (ClampState == EDIChargerClamps::Battery && IsValid(Pair))
	{
		// On the pair's two end posts, on its top.
		FVector Mid = Pair->GetActorLocation(), Half(20.0, 20.0, 12.0);
		if (const UStaticMeshComponent* M = Pair->MeshComponent())
		{
			Mid = M->Bounds.Origin;
			Half = M->Bounds.BoxExtent;
		}
		return Mid + FVector(0, 0, Half.Z + 1.5) + Pair->GetActorRightVector() * (i == 0 ? 12.0 : -12.0);
	}
	return OnProp(ParkOn[i]);
}

FString ADIBatteryCharger::Reading() const
{
	const bool bClamped = ClampState == EDIChargerClamps::Battery && IsValid(Pair);
	return UTF8_TO_TCHAR(DeadIronFix::ChargerLcd(bOn, bClamped, bClamped ? ChargeOf(Pair) : 0.0).c_str());
}

void ADIBatteryCharger::Draw()
{
	AActor* P = Prop();
	const bool bShow = P != nullptr && !P->IsHidden();
	if (IsHidden() == bShow) SetActorHiddenInGame(!bShow);
	if (!bShow) return;
	SetActorTransform(P->GetActorTransform());
	if (!bLooksMade)
	{
		bLooksMade = true;
		// The clamps are the modelled crocodile clamps (Tools/fittings: plated jaws, red and black PVC sleeves, with
		// their own baked look); the leads keep a plain red and black. Without the import the clamps aren't drawn
		// (DIFittings::Mesh says so once) and the leads still run.
		ClampRed->SetStaticMesh(DIFittings::Mesh(TEXT("ChargerClampRed")));
		ClampBlack->SetStaticMesh(DIFittings::Mesh(TEXT("ChargerClampBlack")));
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (Base)
		{
			RedLook = UMaterialInstanceDynamic::Create(Base, this);
			RedLook->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.55f, 0.02f, 0.02f));
			BlackLook = UMaterialInstanceDynamic::Create(Base, this);
			BlackLook->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.02f, 0.02f, 0.02f));
		}
		LeadRed->SetMaterial(0, RedLook);
		LeadBlack->SetMaterial(0, BlackLook);
	}
	// The clamps where they are (hung nose down on the hooks, pointing ahead in the hands, nose down on a pair's
	// posts), each lead from its gland on the charger's front to its clamp.
	const FQuat Out = P->GetActorQuat();
	for (int32 i = 0; i < 2; i++)
	{
		UStaticMeshComponent* C = i == 0 ? ClampRed.Get() : ClampBlack.Get();
		UCableComponent* L = i == 0 ? LeadRed.Get() : LeadBlack.Get();
		const FVector At = ClampAt(i);
		// The model's frame is its bite (x along its nose); in the hands it's held by its grip, on the hook it hangs
		// by the eye at its back, and on a post its bite closes on the post's top.
		const UStaticMesh* M = C->GetStaticMesh();
		FRotator Rot = FRotator(-90.f, P->GetActorRotation().Yaw, 0.f);
		FVector Hold = DIFittings::At(M, TEXT("Hang"), FVector(-9.4, 0, 0));
		FVector Bite = At;
		if (ClampState == EDIChargerClamps::Hand && IsValid(Holder))
		{
			Rot = FRotator(-15.f, Holder->GetActorRotation().Yaw, 0.f);
			Hold = DIFittings::At(M, TEXT("Grip"), FVector(-6.6, 0, 0));
		}
		else if (ClampState == EDIChargerClamps::Battery && IsValid(Pair))
		{
			Hold = FVector::ZeroVector;
			Bite = At - FVector(0, 0, 1.5);
		}
		const FQuat Q = Rot.Quaternion();
		if (M) C->SetWorldTransform(DIFittings::Put(M, FTransform(Q, Bite - Q.RotateVector(Hold))));
		const FVector From = OnProp(LeadOn[i]);
		L->SetWorldLocation(From);
		L->CableLength = float(FVector::Dist(From, At)) * 1.08f + 12.f;
	}
	// The display: the reading on its glass, facing out of its front.
	const FString Now = Reading();
	if (Now != Shown)
	{
		Shown = Now;
		Screen->SetText(FText::FromString(Now));
	}
	Screen->SetWorldLocationAndRotation(DisplayAt(), Out.GetRightVector().Rotation());
}

void ADIBatteryCharger::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Draw();
	if (!HasAuthority() || !Prop()) return;
	const FVector Mid = Middle();
	if (ClampState == EDIChargerClamps::Hand)
	{
		// Walked off with them past the leads' reach, or gone: they go back on their hooks.
		if (!IsValid(Holder) || FVector::Dist(Holder->GetActorLocation(), Mid) > DeadIronFix::ChargerLeadCm + 120.0) HostPark();
		return;
	}
	if (ClampState != EDIChargerClamps::Battery) return;
	// The pair picked up, fitted, gone or carried off: the clamps come off.
	if (!IsValid(Pair) || Pair->Holder() || Pair->FittedTo() || FVector::Dist(Pair->GetActorLocation(), Mid) > DeadIronFix::ChargerLeadCm + 40.0)
	{
		HostPark();
		return;
	}
	const float Was = ChargeOf(Pair);
	const float Now = float(DeadIronFix::Charged(Was, bOn, true, DeltaSeconds));
	if (Now != Was)
	{
		HostSetCharge(Pair, Now);
		if (Was < 99.5f && Now >= 99.5f) { UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] charger: %s is fully charged"), *Pair->GetName()); }
	}
}

void ADIBatteryCharger::HostSwitch()
{
	if (!HasAuthority()) return;
	bOn = !bOn;
	ForceNetUpdate();
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] charger: switched %s"), bOn ? TEXT("on") : TEXT("off"));
}

bool ADIBatteryCharger::HostTakeClamps(APawn* Who)
{
	if (!HasAuthority() || !Who || ClampState == EDIChargerClamps::Hand) return false;
	ClampState = EDIChargerClamps::Hand;
	Holder = Who;
	Pair = nullptr;
	if (UDIKitComponent* Kit = UDIKitComponent::Of(Who)) Kit->SetHandsBusy(ClampBusyName);
	ForceNetUpdate();
	return true;
}

bool ADIBatteryCharger::HostClampOn(ADIKitItem* OnPair)
{
	if (!HasAuthority() || !IsPair(OnPair) || OnPair->Holder() || OnPair->FittedTo()) return false;
	if (FVector::Dist(OnPair->GetActorLocation(), Middle()) > DeadIronFix::ChargerLeadCm) return false;
	if (Holder)
		if (UDIKitComponent* Kit = UDIKitComponent::Of(Holder)) Kit->ClearHandsBusy(ClampBusyName);
	ClampState = EDIChargerClamps::Battery;
	Holder = nullptr;
	Pair = OnPair;
	ForceNetUpdate();
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] charger: clamps on %s (%.0f%% charged)"), *OnPair->GetName(), ChargeOf(OnPair));
	return true;
}

void ADIBatteryCharger::HostPark()
{
	if (!HasAuthority()) return;
	if (Holder)
		if (UDIKitComponent* Kit = UDIKitComponent::Of(Holder)) Kit->ClearHandsBusy(ClampBusyName);
	ClampState = EDIChargerClamps::Parked;
	Holder = nullptr;
	Pair = nullptr;
	ForceNetUpdate();
}

// ---- the hands ----

UDIChargerHands::UDIChargerHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (After the kit's own tick, which clears the line other areas add to its prompt; as the work lights' hands.)
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

APlayerController* UDIChargerHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

void UDIChargerHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		// Host: the charger itself, once its prop is in the level; and key 1 with its clamps in hand hangs them back.
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now >= NextEnsure)
		{
			NextEnsure = Now + 2.0;
			ADIBatteryCharger::HostEnsure(GetWorld());
		}
		UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
		if (K && !bBound)
		{
			bBound = true;
			K->BusyLetGo.AddWeakLambda(this, [this](FName By) {
				if (By == ADIBatteryCharger::ClampBusyName) ServerPark_Implementation();
			});
		}
	}
	if (LocalPC()) Local();
}

void UDIChargerHands::Local()
{
	APlayerController* PC = LocalPC();
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	ADIBatteryCharger* Ch = ADIBatteryCharger::Find(this);
	if (!PC || !K || !Ch || !Ch->Prop() || PC->bShowMouseCursor || K->PanelOpen()) return;
	const bool bWorkJust = FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work);
	const bool bClick = bWorkJust && !K->WorkPressTaken();
	const FString WorkKey = FDIPrompts::Key(EDIKey::Work);
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const FVector Dir = Look.Vector();
	// How near the look's line passes to a point within reach (a big number: behind, or too far), and how far off it is.
	const auto Passes = [&](const FVector& P, float& Along) {
		Along = float(FVector::DotProduct(P - Eye, Dir));
		return Along > 0.f && Along <= Reach ? float(FVector::Dist(Eye + Dir * Along, P)) : 1.0e6f;
	};
	float Along = 0.f;
	// Its clamps in these hands: a click on a pair of batteries puts them on, anywhere else hangs them back.
	if (Ch->Clamps() == EDIChargerClamps::Hand && Ch->ClampHolder() == GetOwner())
	{
		ADIKitItem* On = nullptr;
		float Best = 32.f;
		for (TActorIterator<ADIKitItem> It(GetWorld()); It; ++It)
		{
			if (!ADIBatteryCharger::IsPair(*It) || It->Holder() || It->FittedTo()) continue;
			const float Off = Passes(It->MeshComponent() ? It->MeshComponent()->Bounds.Origin : It->GetActorLocation(), Along);
			if (Off >= Best) continue;
			Best = Off;
			On = *It;
		}
		const bool bReaches = On && FVector::Dist(On->GetActorLocation(), Ch->Middle()) <= DeadIronFix::ChargerLeadCm;
		K->ClaimAim(0.f, Claim);
		K->SetPrompt(On && bReaches ? FString::Printf(TEXT("%s: clamp the charger's leads on these batteries (%.0f%% charged)"), *WorkKey, ADIBatteryCharger::ChargeOf(On))
			: On ? FString(TEXT("The charger's leads don't reach these batteries: put them down nearer the charger"))
			: FString::Printf(TEXT("The charger's clamps in your hands: look at a pair of batteries by the charger   %s anywhere else: hang them back"), *WorkKey));
		if (bClick)
		{
			K->TakeWorkPress(Claim);
			if (On && bReaches) ServerClampOn(On);
			else if (!On) ServerPark();
		}
		return;
	}
	// What is looked at: the red switch, the clamps where they hang or on a pair, else the charger itself.
	enum class EOn { None, Switch, Clamps, Body } Over = EOn::None;
	float Dist = Reach;
	if (Passes(Ch->SwitchAt(), Along) <= 5.f) { Over = EOn::Switch; Dist = Along; }
	if (Over == EOn::None && Ch->Clamps() != EDIChargerClamps::Hand)
		for (int32 i = 0; i < 2; i++)
			if (Passes(Ch->ClampAt(i), Along) <= 9.f && Along < Dist) { Over = EOn::Clamps; Dist = Along; }
	if (Over == EOn::None && Passes(Ch->Middle(), Along) <= 20.f) { Over = EOn::Body; Dist = Along; }
	if (Over == EOn::None) return;
	K->ClaimAim(Dist, Claim);
	if (K->ClaimedBy() != Claim) return;
	const FString Reads = Ch->Reading();
	if (Over == EOn::Switch)
	{
		K->SetPrompt(FString::Printf(TEXT("%s on the red switch: switch the battery charger %s   (it reads %s)"), *WorkKey, Ch->IsOn() ? TEXT("off") : TEXT("on"), *Reads));
		if (bClick)
		{
			K->TakeWorkPress(Claim);
			ServerSwitch();
		}
	}
	else if (Over == EOn::Clamps)
	{
		const bool bOnPair = Ch->Clamps() == EDIChargerClamps::Battery;
		K->SetPrompt(bOnPair ? FString::Printf(TEXT("%s: take the charger's clamps off the batteries (%s) and hang them back"), *WorkKey, *Reads)
			: K->HandsEmpty() ? FString::Printf(TEXT("%s: take the charger's two clamps, to put them on a pair of batteries"), *WorkKey)
			: FString(TEXT("The charger's clamps (empty your hands with 1 to take them)")));
		if (bClick)
		{
			K->TakeWorkPress(Claim);
			if (bOnPair) ServerPark();
			else if (K->HandsEmpty()) ServerTakeClamps();
			else K->Say(TEXT("Empty your hands first (1) to take the clamps"));
		}
	}
	else
		K->SetPrompt(FString::Printf(TEXT("Battery charger, reading %s. Put a flat pair of batteries down by it, take the clamps off its sides and put them on the pair, then switch it on at its red switch"), *Reads));
}

void UDIChargerHands::ServerSwitch_Implementation()
{
	ADIBatteryCharger* Ch = ADIBatteryCharger::Find(this);
	if (!Ch || !Ch->Prop() || !GetOwner() || FVector::Dist(GetOwner()->GetActorLocation(), Ch->Middle()) > HostNear) return;
	Ch->HostSwitch();
	ClientSay(!Ch->IsOn() ? FString(TEXT("The battery charger is off"))
		: Ch->Clamps() == EDIChargerClamps::Battery ? FString::Printf(TEXT("The battery charger is on: charging, %s"), *Ch->Reading())
		: FString(TEXT("The battery charger is on: put its clamps on a pair of batteries to charge them")));
}

void UDIChargerHands::ServerTakeClamps_Implementation()
{
	ADIBatteryCharger* Ch = ADIBatteryCharger::Find(this);
	APawn* Who = Cast<APawn>(GetOwner());
	UDIKitComponent* K = UDIKitComponent::Of(Who);
	if (!Ch || !Ch->Prop() || !Who || FVector::Dist(Who->GetActorLocation(), Ch->Middle()) > HostNear) return;
	if (Ch->Clamps() == EDIChargerClamps::Hand)
	{
		ClientSay(TEXT("Someone else has the charger's clamps"));
		return;
	}
	if (K && !K->HandsEmpty())
	{
		ClientSay(TEXT("Empty your hands first (1) to take the clamps"));
		return;
	}
	Ch->HostTakeClamps(Who);
}

void UDIChargerHands::ServerClampOn_Implementation(ADIKitItem* OnPair)
{
	ADIBatteryCharger* Ch = ADIBatteryCharger::Find(this);
	if (!Ch || Ch->ClampHolder() != GetOwner() || Ch->Clamps() != EDIChargerClamps::Hand) return;
	if (!Ch->HostClampOn(OnPair))
	{
		ClientSay(TEXT("The charger's leads don't reach: put the batteries down nearer the charger"));
		return;
	}
	ClientSay(Ch->IsOn() ? FString::Printf(TEXT("The clamps are on: charging, %s"), *Ch->Reading())
						 : FString(TEXT("The clamps are on the batteries: switch the charger on at its red switch to charge them")));
}

void UDIChargerHands::ServerPark_Implementation()
{
	ADIBatteryCharger* Ch = ADIBatteryCharger::Find(this);
	if (!Ch || !GetOwner()) return;
	if (Ch->Clamps() == EDIChargerClamps::Hand && Ch->ClampHolder() != GetOwner()) return;
	if (FVector::Dist(GetOwner()->GetActorLocation(), Ch->Middle()) > HostNear + DeadIronFix::ChargerLeadCm) return;
	Ch->HostPark();
}

void UDIChargerHands::ClientSay_Implementation(const FString& S)
{
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S);
}
