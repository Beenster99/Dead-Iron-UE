#include "Manuals/DIManualHands.h"

#include "Components/StaticMeshComponent.h"
#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/DIKeys.h"
#include "Game/DIPlayerController.h"
#include "GameFramework/Pawn.h"
#include "Kit/DIKitComponent.h"
#include "Manuals/DIManualsSubsystem.h"
#include "Manuals/SDIManualReader.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/DIPrompts.h"

namespace
{
const FName Claim(TEXT("manual"));
// How far off the line of sight a book's middle may be (cm) and still be the one looked at: the books stand
// 5 cm apart, so the nearest to the line wins.
constexpr float OffLine = 7.f;
}

UDIManualHands::UDIManualHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (After the kit's own tick, which clears the line other areas add to its prompt.)
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(false);
}

APlayerController* UDIManualHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

void UDIManualHands::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Glow) Glow->DestroyComponent();
	Glow = nullptr;
	Super::EndPlay(Reason);
}

void UDIManualHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Book = nullptr;
	APlayerController* PC = LocalPC();
	UDIManualsSubsystem* Shelf = UDIManualsSubsystem::Get(this);
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	// (The book shows only what you have discovered, new vehicles plan N0b: a truck's manual is on the shelf
	// only once the team has discovered that kind. Hidden on this machine until then.)
	if (PC && Shelf)
		for (const UDIManualsSubsystem::FOnShelf& S : Shelf->Books())
			if (AActor* A = S.Actor.Get())
			{
				const bool bOpen = Readable(UTF8_TO_TCHAR(S.Book.Kind.c_str()));
				if (A->IsHidden() == bOpen) A->SetActorHiddenInGame(!bOpen);
			}
	const bool bFree = PC && Shelf && Shelf->Books().Num() > 0 && !PC->bShowMouseCursor && !(K && K->PanelOpen())
		&& !(K && (!K->HandsBusyWith().IsNone() || K->Carrying()));
	if (!bFree)
	{
		ShowGlow(nullptr);
		return;
	}
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const FVector Dir = Look.Vector();
	// The book whose middle is nearest the line of sight, within reach.
	float BestOff = OffLine, BestD = Reach;
	for (const UDIManualsSubsystem::FOnShelf& S : Shelf->Books())
	{
		AActor* A = S.Actor.Get();
		if (!A || A->IsHidden()) continue;
		FVector Mid, Half;
		A->GetActorBounds(true, Mid, Half);
		const FVector To = Mid - Eye;
		const float Along = float(FVector::DotProduct(To, Dir));
		if (Along < 10.f || Along > Reach) continue;
		const float Off = float((To - Dir * Along).Size());
		if (Off >= BestOff) continue;
		BestOff = Off;
		BestD = Along;
		Book = A;
	}
	if (Book.IsValid() && K)
	{
		K->ClaimAim(BestD, Claim);
		if (K->ClaimedBy() != Claim) Book = nullptr;
	}
	ShowGlow(Book.Get());
	const UDIManualsSubsystem::FOnShelf* On = Book.IsValid() ? Shelf->Find(Book.Get()) : nullptr;
	if (!On) return;
	const FString Name = UTF8_TO_TCHAR(On->Book.Name.c_str());
	if (K) K->SetPrompt(FString::Printf(TEXT("%s: read the %s workshop manual"), *FDIPrompts::Key(EDIKey::Work), *Name));
	if (FDIKeys::Just(PC, EDIKey::Interact) || FDIKeys::PadJust(PC, EDIKey::Interact))
	{
		if (K) K->TakeWorkPress(Claim);
		OpenBook(UTF8_TO_TCHAR(On->Book.Kind.c_str()));
	}
}

bool UDIManualHands::OpenAt(APlayerController* PC, FName Kind, int32 Page)
{
	ADIPlayerController* DPC = Cast<ADIPlayerController>(PC);
	UDIManualHands* H = DPC && DPC->GetPawn() ? DPC->GetPawn()->FindComponentByClass<UDIManualHands>() : nullptr;
	if (!H) return false;
	if (DPC->IsPanelUp()) DPC->ClosePanel();
	return H->OpenBook(Kind.ToString(), Page);
}

bool UDIManualHands::OpenBook(const FString& Kind, int32 Page)
{
	ADIPlayerController* PC = Cast<ADIPlayerController>(LocalPC());
	UDIManualsSubsystem* Shelf = UDIManualsSubsystem::Get(this);
	if (!PC || !Shelf || PC->IsMenuUp()) return false;
	if (!Readable(Kind))
	{
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] manuals: the %s book isn't on the shelf yet: the team hasn't discovered one (Docs/Discovery.md)."), *Kind);
		return false;
	}
	TSharedPtr<const DeadIronManuals::Book> B = Shelf->Open(Kind);
	if (!B.IsValid()) return false;
	ShowGlow(nullptr);
	TSharedRef<SDIManualReader> Reader = SNew(SDIManualReader).Owner(PC).Book(B).Dir(UDIManualsSubsystem::Dir() / Kind).StartPage(FMath::Clamp(Page, 0, B->Count() - 1));
	PC->OpenPanel(Reader, Reader);
	LastReader = Reader;
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] manuals: %s opened the %s book (%d pages)."), *GetOwner()->GetName(), *Kind, B->Count());
	return true;
}

bool UDIManualHands::Readable(const FString& Kind) const
{
	const UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	return !Con || Con->Known(FName(*Kind));
}

bool UDIManualHands::GlowShown() const { return Glow && Glow->IsVisible(); }

void UDIManualHands::ShowGlow(AActor* On)
{
	const UStaticMeshComponent* M = On ? On->FindComponentByClass<UStaticMeshComponent>() : nullptr;
	if (!M || !M->GetStaticMesh())
	{
		if (Glow) Glow->SetVisibility(false);
		return;
	}
	if (!Glow)
	{
		// M_FitGlow (Tools/ue_build_workshop.py), as over a part in the workshop: a steady gold.
		UMaterialInterface* Base = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, TEXT("/Game/Workshop/Materials/M_FitGlow.M_FitGlow"), nullptr, LOAD_NoWarn | LOAD_Quiet));
		if (!Base || !GetOwner()) return;
		Glow = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("ManualGlow"));
		Glow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Glow->SetCanEverAffectNavigation(false);
		Glow->SetCastShadow(false);
		Glow->SetupAttachment(GetOwner()->GetRootComponent());
		Glow->SetUsingAbsoluteLocation(true);
		Glow->SetUsingAbsoluteRotation(true);
		Glow->SetUsingAbsoluteScale(true);
		Glow->RegisterComponent();
		GlowMid = UMaterialInstanceDynamic::Create(Base, this);
		GlowMid->SetVectorParameterValue(TEXT("Colour"), FLinearColor(0.95f, 0.83f, 0.42f));
		GlowMid->SetScalarParameterValue(TEXT("Opacity"), 0.35f);
		GlowMid->SetScalarParameterValue(TEXT("Pulse"), 0.f);
	}
	if (Glow->GetStaticMesh() != M->GetStaticMesh())
	{
		Glow->SetStaticMesh(M->GetStaticMesh());
		for (int32 I = 0; I < FMath::Max(1, Glow->GetNumMaterials()); ++I) Glow->SetMaterial(I, GlowMid);
	}
	// (A shade bigger than the book, so the gold sits over it rather than in it.)
	FTransform T = M->GetComponentTransform();
	T.SetScale3D(T.GetScale3D() * 1.04f);
	Glow->SetWorldTransform(T);
	Glow->SetVisibility(true);
}
