#include "Shop/DIShopHands.h"
#include "UI/DIPrompts.h"

#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/DIKeys.h"
#include "Game/DIPlayerController.h"
#include "GameFramework/Pawn.h"
#include "Kit/DIKitComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/ScopeExit.h"
#include "Sim/Shop/Aim.h"
#include "Sound/SoundBase.h"
#include "Shed/DIShedSubsystem.h"
#include "Shop/SDIShopBook.h"

namespace
{
const FName BookClaim(TEXT("partsbook"));
}

UDIShopHands::UDIShopHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (After the kit's own tick, which clears the line other areas add to its prompt.)
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

UDIShopHands* UDIShopHands::Of(const AActor* Owner) { return Owner ? Owner->FindComponentByClass<UDIShopHands>() : nullptr; }

APlayerController* UDIShopHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

AActor* UDIShopHands::BookLookedAt(const UObject* Context, const FVector& Eye, const FVector& Dir, float& Dist, bool& bSquare)
{
	bSquare = false;
	UDIShopSubsystem* Shop = UDIShopSubsystem::Get(Context);
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(Context);
	if (!Shop) return nullptr;
	const auto BoxOf = [](const AActor* A)
	{
		FVector Mid, Half;
		A->GetActorBounds(true, Mid, Half);
		return DeadIronShop::AimBox{{Mid.X - Half.X, Mid.Y - Half.Y, Mid.Z - Half.Z}, {Mid.X + Half.X, Mid.Y + Half.Y, Mid.Z + Half.Z}};
	};
	TArray<DeadIronShop::AimBox> Boards;
	if (Shed)
		for (const TWeakObjectPtr<AActor>& A : Shed->Boards())
			if (A.IsValid()) Boards.Add(BoxOf(A.Get()));
	const DeadIronShop::AimV E{Eye.X, Eye.Y, Eye.Z}, D{Dir.X, Dir.Y, Dir.Z};
	AActor* Out = nullptr;
	double Best = Reach;
	for (const TWeakObjectPtr<AActor>& A : Shop->Books())
	{
		if (!A.IsValid()) continue;
		double At = 0.0;
		bool bOn = false;
		if (!DeadIronShop::OnBook(E, D, Reach, BoxOf(A.Get()), Boards.GetData(), Boards.Num(), At, bOn) || At >= Best) continue;
		Best = At;
		bSquare = bOn;
		Out = A.Get();
	}
	Dist = float(Best);
	return Out;
}

void UDIShopHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Book = nullptr;
	AActor* Lit = nullptr;
	ON_SCOPE_EXIT { LightBook(Lit); };
	APlayerController* PC = LocalPC();
	UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	if (!PC || !Shop || PC->bShowMouseCursor || (K && K->PanelOpen())) return;
	if (K && (!K->HandsBusyWith().IsNone() || K->Carrying())) return;   // (hands full: put it down first)
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	// (The whole book and a hand's width round it, before the noticeboard beside it: Sim/Shop/Aim.h.)
	float Best = Reach;
	bool bSquare = false;
	Book = BookLookedAt(this, Eye, Look.Vector(), Best, bSquare);
	if (!Book.IsValid()) return;
	if (K)
	{
		K->ClaimAim(Best, BookClaim);
		if (K->ClaimedBy() != BookClaim) return;
		const FString Keys = FDIPrompts::Key(EDIKey::Work);   // (its key or pad button, as used: UI/DIPrompts)
		K->SetPrompt(FString::Printf(TEXT("%s: the parts book: order parts, kit and supplies"), *Keys));
	}
	Lit = Book.Get();
	if (FDIKeys::Just(PC, EDIKey::Interact) || FDIKeys::PadJust(PC, EDIKey::Interact)) OpenBook();
}

bool UDIShopHands::BookLit() const { return Glow && Glow->IsVisible(); }

void UDIShopHands::LightBook(AActor* Which)
{
	const UStaticMeshComponent* Of = Which ? Which->FindComponentByClass<UStaticMeshComponent>() : nullptr;
	UStaticMesh* M = Of ? Of->GetStaticMesh() : nullptr;
	if (!M || !GetOwner())
	{
		if (Glow) Glow->SetVisibility(false);
		return;
	}
	static TWeakObjectPtr<UMaterialInterface> Base;
	static bool bTried = false;
	if (!bTried)
	{
		bTried = true;
		// (The workshop's see-through glow: Tools/ue_build_workshop.py fit_glow_material.)
		Base = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, TEXT("/Game/Workshop/Materials/M_FitGlow.M_FitGlow"), nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
	if (!Base.IsValid()) return;
	if (!Glow)
	{
		Glow = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("PartsBookGlow"));
		Glow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Glow->SetCanEverAffectNavigation(false);
		Glow->SetCastShadow(false);
		Glow->SetupAttachment(GetOwner()->GetRootComponent());
		Glow->SetUsingAbsoluteLocation(true);
		Glow->SetUsingAbsoluteRotation(true);
		Glow->SetUsingAbsoluteScale(true);
		Glow->RegisterComponent();
		GlowMid = UMaterialInstanceDynamic::Create(Base.Get(), this);
		if (GlowMid)
		{
			GlowMid->SetVectorParameterValue(TEXT("Colour"), FLinearColor(0.95f, 0.83f, 0.42f));
			GlowMid->SetScalarParameterValue(TEXT("Opacity"), 0.3f);
			GlowMid->SetScalarParameterValue(TEXT("Pulse"), 0.f);
		}
	}
	if (Glow->GetStaticMesh() != M)
	{
		Glow->SetStaticMesh(M);
		for (int32 I = 0; I < FMath::Max(1, Glow->GetNumMaterials()); ++I) Glow->SetMaterial(I, GlowMid);
	}
	Glow->SetWorldTransform(Of->GetComponentTransform());
	Glow->SetVisibility(true);
}

void UDIShopHands::OpenBook()
{
	ADIPlayerController* PC = Cast<ADIPlayerController>(LocalPC());
	if (!PC) return;
	// (From the noticeboard's Parts tab the board is up: the book takes its place.)
	if (PC->IsPanelUp()) PC->ClosePanel();
	if (PC->IsMenuUp()) return;
	TSharedRef<SDIShopBook> Panel = SNew(SDIShopBook).Hands(this);
	PC->OpenPanel(Panel, Panel->FirstButton());
}

void UDIShopHands::Order(const TArray<FDIShopLine>& Lines)
{
	Ring();
	ServerOrder(Lines);
}

USoundBase* UDIShopHands::RingSound()
{
	static TWeakObjectPtr<USoundBase> Sound;
	static bool bLooked = false;
	if (!bLooked)
	{
		bLooked = true;
		USoundBase* Found = Cast<USoundBase>(StaticLoadObject(USoundBase::StaticClass(), nullptr, TEXT("/Game/Workshop/Sounds/telephone_ring_0.telephone_ring_0"), nullptr, LOAD_NoWarn | LOAD_Quiet));
		if (Found) Found->AddToRoot();
		Sound = Found;
	}
	return Sound.Get();
}

void UDIShopHands::Ring()
{
	++Rings;
	// (In your own ear only: it is the earpiece you hear.)
	if (USoundBase* Sound = RingSound()) UGameplayStatics::PlaySound2D(this, Sound);   // sound-reach: 2D, only the orderer's machine
}
void UDIShopHands::SendBack() { ServerSendBack(); }
void UDIShopHands::AskOffer() { ServerSell(false); }
void UDIShopHands::TakeOffer() { ServerSell(true); }

bool UDIShopHands::OfferStands() const
{
	const UWorld* W = GetWorld();
	return W && OfferCount > 0 && W->GetTimeSeconds() - OfferAt < OfferLasts;
}

bool UDIShopHands::HostNearBook() const
{
	const APawn* Who = Cast<APawn>(GetOwner());
	UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
	if (!Who) return false;
	if (Shop)
		for (const TWeakObjectPtr<AActor>& A : Shop->Books())
			if (A.IsValid() && FVector::Dist(A->GetActorLocation(), Who->GetActorLocation()) < HostNear) return true;
	// (Or the noticeboard, whose Parts tab opens the book.)
	if (Shed)
		for (const TWeakObjectPtr<AActor>& A : Shed->Boards())
			if (A.IsValid() && FVector::Dist(A->GetActorLocation(), Who->GetActorLocation()) < HostNear) return true;
	return false;
}

void UDIShopHands::ServerOrder_Implementation(const TArray<FDIShopLine>& Lines)
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	if (!Who || !Shop) return;
	if (!HostNearBook())
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] shop: %s ordered from away from the parts book"), *Who->GetName());
		return;
	}
	FString Say;
	const bool bOk = Shop->HostOrder(Lines, Who, Say);
	ClientSay(Say, bOk);
}

void UDIShopHands::OrderVehicle(FName Kind, FName Condition)
{
	Ring();
	ServerOrderVehicle(Kind, Condition);
}

void UDIShopHands::ServerOrderVehicle_Implementation(FName Kind, FName Condition)
{
	// A vehicle from the book's order sheet: stood out by the truck bay by the shed's own order path
	// (the free first truck, the price, the condition she comes in: Shed/DIShedSubsystem).
	// (No condition is a new one: a player's order always names one.)
	APawn* Who = Cast<APawn>(GetOwner());
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
	if (!Who || !Shed) return;
	if (!HostNearBook())
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] shop: %s ordered a %s from away from the parts book"), *Who->GetName(), *Kind.ToString());
		return;
	}
	FString Say;
	Shed->HostOrderIn(Kind, Who, Say, Condition.IsNone() ? FName(TEXT("new")) : Condition);
	if (!Say.IsEmpty()) ClientSay(Say, false);
}

void UDIShopHands::ServerSendBack_Implementation()
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	if (!Who || !Shop || !HostNearBook()) return;
	FString Say;
	Shop->HostSendBack(Who, Say);
	ClientSay(Say, false);
}

void UDIShopHands::ServerSell_Implementation(bool bTake)
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	if (!Who || !Shop || !HostNearBook()) return;
	FString Say;
	if (bTake)
	{
		Shop->HostSell(Who, Say);
		ClientOffer(0, 0);
	}
	else
	{
		int32 Count = 0;
		const int32 Pounds = Shop->HostOffer(Who, Count, Say);
		ClientOffer(Pounds, Count);
	}
	ClientSay(Say, false);
}

void UDIShopHands::ClientOffer_Implementation(int32 Pounds, int32 Count)
{
	OfferPounds = Pounds;
	OfferCount = Count;
	++Offers;
	if (const UWorld* W = GetWorld()) OfferAt = W->GetTimeSeconds();
}

void UDIShopHands::ClientBought_Implementation(int32 OnDay, const TArray<FString>& Keys, const TArray<int32>& Counts)
{
	if (UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this)) Shop->GuestSetBought(OnDay, Keys, Counts);
}

void UDIShopHands::ClientShelf_Implementation(const TArray<FString>& Keys, const TArray<float>& Amounts)
{
	// (The host's own player has the shelf itself.)
	if (UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this)) Shop->GuestSetShelf(Keys, Amounts);
}

void UDIShopHands::ClientSay_Implementation(const FString& S, bool bTaken)
{
	LastSaid = S;
	if (const UWorld* W = GetWorld()) LastSaidAt = W->GetTimeSeconds();
	if (bTaken) ++Taken;
	// (An offer's words stay up as long as the offer stands.)
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S, S.StartsWith(TEXT("Mr Hughes offers")) ? 12.f : 6.f);
}
