#include "Upgrades/DIUpgradeHands.h"
#include "Game/DIAim.h"
#include "UI/DIPrompts.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "Game/DIKeys.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Shed/DIShedSubsystem.h"
#include "Shop/DIShopSubsystem.h"
#include "EngineUtils.h"
#include "Upgrades/DIRollerDoor.h"
#include "Upgrades/DIShedRadio.h"
#include "Upgrades/DIUpgradeState.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Vehicle/DITruck.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"
#include "Weather/DIWeather.h"

namespace
{
const FName UseClaim(TEXT("upgrade"));
}

UDIUpgradeHands::UDIUpgradeHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;   // (after the kit clears its prompt)
	SetIsReplicatedByDefault(true);
}

UDIUpgradeHands* UDIUpgradeHands::Of(const AActor* Owner) { return Owner ? Owner->FindComponentByClass<UDIUpgradeHands>() : nullptr; }

APlayerController* UDIUpgradeHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

void UDIUpgradeHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Looking.Reset();
	APlayerController* PC = LocalPC();
	UDIUpgradeSubsystem* Sub = UDIUpgradeSubsystem::Get(this);
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	if (!PC || !Sub || PC->bShowMouseCursor || (K && K->PanelOpen())) return;
	if (K && (!K->HandsBusyWith().IsNone() || K->Carrying())) return;
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const FVector Dir = Look.Vector();
	float Best = Reach;
	FString BestId, BestUse;
	for (const DeadIronUpgrades::FUpgrade& U : UDIUpgradeSubsystem::Catalogue().All())
	{
		const FString Id = UTF8_TO_TCHAR(U.Id.c_str());
		if (U.Use.empty() || !Sub->Owns(Id)) continue;
		for (AActor* A : Sub->PropsOf(Id))
		{
			// (Where the eyes are really on it: its own shape, with 2 cm to spare. 0.13.0: a 37 degree cone round
			// its middle worked the radio and the clock from well off them.)
			float D = Best;
			if (!DIAim::Hit(A, Eye, Dir, Best, 2.f, D) || D >= Best) continue;
			Best = D;
			BestId = Id;
			BestUse = UTF8_TO_TCHAR(U.Use.c_str());
		}
	}
	// (Vehicle upgrades V5) What an upgrade on a truck does when Interact is pressed at it: the tea stove.
	TWeakObjectPtr<ADITruck> OnTruck;
	FName OnPart;
	if (const UDIVehicleUpgradeSubsystem* VU = UDIVehicleUpgradeSubsystem::Get(this))
		for (const UDIVehicleUpgradeSubsystem::FUsable& U : VU->Usables())
		{
			const FVector To = U.Mid - Eye;
			const float D = float(To.Size());
			if (D >= Best || D < 1.f || FVector::DotProduct(To / D, Dir) < 0.8f) continue;
			Best = D;
			BestId = TEXT("truck:") + U.Part.ToString();
			BestUse = U.Use;
			OnTruck = U.Truck;
			OnPart = U.Part;
		}
	// (The fourth wall's roller doors: their switches inside and out, or the curtain where it hangs low.)
	ADIRollerDoor* AtDoor = nullptr;
	uint8 AtButton = ADIRollerDoor::BtnToggle;
	for (ADIRollerDoor* D : ADIRollerDoor::All(this))
	{
		float Cm = Best;
		uint8 Button = ADIRollerDoor::BtnToggle;
		if (D->LookedAt(Eye, Dir, Best, Cm, &Button) && Cm < Best)
		{
			Best = Cm;
			AtDoor = D;
			AtButton = Button;
		}
	}
	if (AtDoor)
	{
		if (K)
		{
			K->ClaimAim(Best, UseClaim);
			if (K->ClaimedBy() != UseClaim) return;
			K->SetPrompt(FString::Printf(TEXT("%s: the roller door: %s"), *FDIPrompts::Key(EDIKey::Work), *AtDoor->PressWords(AtButton)));
		}
		Looking = TEXT("roller_door");
		if (FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work) || FDIKeys::Just(PC, EDIKey::Interact) || FDIKeys::PadJust(PC, EDIKey::Interact))
		{
			if (K) K->TakeWorkPress(UseClaim);
			ServerDoor(AtDoor, AtButton);
		}
		return;
	}
	// (The yard floodlights' own switch, beside the shed's light switch: looked at closely, as it is small.)
	if (AActor* Sw = Sub->YardSwitch())
	{
		float D = Best;
		if (DIAim::Hit(Sw, Eye, Dir, Best, 1.5f, D) && D < Best)
		{
			if (K)
			{
				K->ClaimAim(D, UseClaim);
				if (K->ClaimedBy() != UseClaim) return;
				K->SetPrompt(FString::Printf(TEXT("%s: the yard floodlights: switch them %s"), *FDIPrompts::Key(EDIKey::Work), Sub->YardLightsOn() ? TEXT("off") : TEXT("on")));
			}
			Looking = TEXT("yard_switch");
			if (FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work) || FDIKeys::Just(PC, EDIKey::Interact) || FDIKeys::PadJust(PC, EDIKey::Interact))
			{
				if (K) K->TakeWorkPress(UseClaim);
				ServerYardLights();
			}
			return;
		}
	}
	if (BestId.IsEmpty()) return;
	if (K)
	{
		K->ClaimAim(Best, UseClaim);
		if (K->ClaimedBy() != UseClaim) return;
		const FString Keys = FDIPrompts::Key(EDIKey::Work);   // (its key or pad button, as used: UI/DIPrompts)
		if (BestUse == TEXT("clock"))
			K->SetPrompt(FString::Printf(TEXT("%s. %s: on an hour. %s: on a day"), *Sub->ClockText(), *Keys, *FDIPrompts::Key(EDIKey::Interact)));
		else if (BestUse == TEXT("radio"))
		{
			const ADIUpgradeState* St = ADIUpgradeState::Find(this);
			const bool bOn = St && St->RadioOn();
			FString Now = TEXT("Off");
			for (TActorIterator<ADIShedRadio> It(GetWorld()); It; ++It) Now = It->NowPlaying();
			K->SetPrompt(bOn ? FString::Printf(TEXT("The radio: %s. %s: switch it off. %s: the next station"), *Now, *Keys, *FDIPrompts::Key(EDIKey::Interact))
			                 : FString::Printf(TEXT("%s: the radio: switch it on (the forecast first)"), *Keys));
		}
		else
		{
			const ADIWeather* Wx = ADIWeather::Get(this);
			const double H = Wx ? Wx->ClockHour() : 12.0;
			K->SetPrompt(H >= 6.0 && H < 17.0 ? FString(TEXT("The stove: warm"))
			                                   : FString::Printf(TEXT("%s: the stove: wait here for morning (everyone at the stove)"), *Keys));
		}
	}
	Looking = BestId;
	if (BestUse == TEXT("radio") && !OnTruck.IsValid())
	{
		// The radio: left click switches it on or off, Interact (E) tunes to the next station.
		if (FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work))
		{
			if (K) K->TakeWorkPress(UseClaim);
			Use(BestId);
		}
		else if (FDIKeys::Just(PC, EDIKey::Interact) || FDIKeys::PadJust(PC, EDIKey::Interact)) Use(BestId + TEXT(":next"));
		return;
	}
	if (BestUse == TEXT("clock") && !OnTruck.IsValid())
	{
		// The wall clock: left click puts it on an hour, Interact on a day.
		if (FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work))
		{
			if (K) K->TakeWorkPress(UseClaim);
			Use(BestId);
		}
		else if (FDIKeys::Just(PC, EDIKey::Interact) || FDIKeys::PadJust(PC, EDIKey::Interact)) Use(BestId + TEXT(":day"));
		return;
	}
	if (FDIKeys::Just(PC, EDIKey::Interact) || FDIKeys::PadJust(PC, EDIKey::Interact))
	{
		if (OnTruck.IsValid()) ServerUseOnTruck(OnTruck.Get(), OnPart);
		else Use(BestId);
	}
}

void UDIUpgradeHands::Buy(const FString& Id) { ServerBuy(Id); }
void UDIUpgradeHands::Use(const FString& Id) { ServerUse(Id); }

bool UDIUpgradeHands::NearBoard() const
{
	const APawn* Who = Cast<APawn>(GetOwner());
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
	if (!Who || !Shed) return false;
	for (const TWeakObjectPtr<AActor>& A : Shed->Boards())
		if (A.IsValid() && FVector::Dist(A->GetActorLocation(), Who->GetActorLocation()) < HostNear) return true;
	// (The shed upgrades page opens from the parts book's contents since 15 Dec 2026.)
	if (UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this))
		for (const TWeakObjectPtr<AActor>& A : Shop->Books())
			if (A.IsValid() && FVector::Dist(A->GetActorLocation(), Who->GetActorLocation()) < HostNear) return true;
	return false;
}

void UDIUpgradeHands::ServerBuy_Implementation(const FString& Id)
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIUpgradeSubsystem* Sub = UDIUpgradeSubsystem::Get(this);
	if (!Who || !Sub) return;
	if (!NearBoard())
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] upgrades: %s asked to buy %s from away from the board"), *Who->GetName(), *Id);
		return;
	}
	FString Say;
	Sub->HostBuy(Id, Who, Say);
	if (!Say.IsEmpty()) ClientSay(Say);
}

void UDIUpgradeHands::ServerUse_Implementation(const FString& Id)
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIUpgradeSubsystem* Sub = UDIUpgradeSubsystem::Get(this);
	if (!Who || !Sub) return;
	FString Say;
	Sub->HostUse(Id, Who, Say);
	if (!Say.IsEmpty()) ClientSay(Say);
}

void UDIUpgradeHands::ServerUseOnTruck_Implementation(ADITruck* Truck, FName Part)
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIVehicleUpgradeSubsystem* Sub = UDIVehicleUpgradeSubsystem::Get(this);
	if (!Who || !Sub || !IsValid(Truck)) return;
	FString Say;
	Sub->HostUse(Truck, Part, Who, Say);
	if (!Say.IsEmpty()) ClientSay(Say);
}

void UDIUpgradeHands::ServerYardLights_Implementation()
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIUpgradeSubsystem* Sub = UDIUpgradeSubsystem::Get(this);
	AActor* Sw = Sub ? Sub->YardSwitch() : nullptr;
	if (!Who || !Sw || FVector::Dist(Who->GetActorLocation(), Sw->GetActorLocation()) > HostNear) return;
	Sub->HostFlipYardLights();
}

void UDIUpgradeHands::ClientSay_Implementation(const FString& S)
{
	LastSaid = S;
	if (const UWorld* W = GetWorld()) LastSaidAt = W->GetTimeSeconds();
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S, 6.f);
}

void UDIUpgradeHands::ServerDoor_Implementation(ADIRollerDoor* Door, uint8 Button)
{
	APawn* Who = Cast<APawn>(GetOwner());
	if (!Who || !IsValid(Door)) return;
	// Within reach of one of its switches or its doorway (a little more than the hands' own, for lag).
	const FVector At = Who->GetActorLocation();
	const float Near = float(FMath::Min3(FVector::Dist(At, Door->SwitchAt(true)), FVector::Dist(At, Door->SwitchAt(false)), FVector::Dist(At, Door->DoorwayMid())));
	if (Near > HostNear)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] roller doors: %s asked for door %d from %.0f m away"), *Who->GetName(), Door->Index(), Near / 100.f);
		return;
	}
	FString Say;
	Door->HostPress(Who, Say, Button);
	if (!Say.IsEmpty()) ClientSay(Say);
}
