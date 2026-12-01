#include "Manuals/DIManualsSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "Help/DIHelpLibrary.h"
#include "Manuals/DIManualHands.h"
#include "Manuals/DIManualTest.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Paths.h"

const FName UDIManualsSubsystem::BookTag(TEXT("DIManual"));
const FName UDIManualsSubsystem::ShelfTag(TEXT("DIManualShelf"));

namespace
{
std::string ToS(const FString& S) { return FDIHelpLibrary::ToS(S); }
FString ToF(const std::string& S) { return FDIHelpLibrary::ToF(S); }
}

UDIManualsSubsystem* UDIManualsSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIManualsSubsystem>() : nullptr;
}

bool UDIManualsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDIManualsSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIManualsSubsystem, STATGROUP_Tickables); }

FString UDIManualsSubsystem::Dir() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Manuals")); }

void UDIManualsSubsystem::Tick(float)
{
	if (!bSetUp) SetUp();
	GiveHands();
	if (!bTestLooked)
	{
		bTestLooked = true;
		ADIManualTest::StartIfAsked(GetWorld());   // (-DIManualTest: Tools/manual/manual_test.ps1)
	}
}

void UDIManualsSubsystem::GiveHands()
{
	UWorld* W = GetWorld();
	if (!W) return;
	for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		ADICharacter* P = PC && PC->IsLocalController() ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
		if (!P || P->FindComponentByClass<UDIManualHands>()) continue;
		// (Only this player's own hands, on their own machine: reading goes nowhere else.)
		UDIManualHands* H = NewObject<UDIManualHands>(P, TEXT("ManualHands"));
		P->AddInstanceComponent(H);
		H->RegisterComponent();
	}
}

void UDIManualsSubsystem::SetUp()
{
	UWorld* W = GetWorld();
	// (Looked for again every 2 s until the shelf is there: a client's level may still be arriving.)
	if (!W || (LookedAt >= 0.0 && W->GetTimeSeconds() - LookedAt < 2.0)) return;
	LookedAt = W->GetTimeSeconds();
	TArray<AActor*> Props;
	AActor* ShelfProp = nullptr;
	for (TActorIterator<AActor> It(W); It; ++It)
	{
		if (It->ActorHasTag(BookTag)) Props.Add(*It);
		if (It->ActorHasTag(ShelfTag)) ShelfProp = *It;
	}
	if (Props.Num() == 0) return;
	bSetUp = true;

	std::vector<DeadIronManuals::ShelfBook> List;
	std::string Err;
	if (!DeadIronManuals::ReadShelf(ToS(Dir() / TEXT("shelf.json")), List, &Err))
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] manuals: %s"), *ToF(Err));
	}

	// The way out of the shelf: the props' fronts face the room (their +Y: the models' +z, Tools/shed).
	const AActor* Ref = ShelfProp ? ShelfProp : Props[0];
	Out = Ref->GetActorRightVector().GetSafeNormal2D();
	if (Out.IsNearlyZero()) Out = FVector::XAxisVector;
	// Left to right as you face the shelf (looking back along Out).
	const FVector Right(Out.Y, -Out.X, 0.f);
	Props.Sort([&Right](const AActor& A, const AActor& B) { return FVector::DotProduct(A.GetActorLocation(), Right) < FVector::DotProduct(B.GetActorLocation(), Right); });

	Shelf.Reset();
	for (int32 I = 0; I < Props.Num(); ++I)
	{
		AActor* A = Props[I];
		if (I >= (int32)List.size())
		{
			// More books stood than there are vehicles with a book: the spare isn't there.
			A->SetActorHiddenInGame(true);
			A->SetActorEnableCollision(false);
			continue;
		}
		Shelf.Add({A, List[size_t(I)]});
		Dress(A, List[size_t(I)]);
	}
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] manuals: %d book(s) on the shelf (%d listed in shelf.json, %d stood)."), Shelf.Num(), (int32)List.size(), Props.Num());
}

void UDIManualsSubsystem::Dress(AActor* A, const DeadIronManuals::ShelfBook& B)
{
	UStaticMeshComponent* M = A->FindComponentByClass<UStaticMeshComponent>();
	if (!M) return;
	// The cloth in the book's own colour (MI_Prop_cloth_green's Tint).
	const FLinearColor Cloth(B.Cloth[0], B.Cloth[1], B.Cloth[2]);
	for (int32 S = 0; S < M->GetNumMaterials(); ++S)
	{
		const UMaterialInterface* Mat = M->GetMaterial(S);
		const FString Slot = M->GetMaterialSlotNames().IsValidIndex(S) ? M->GetMaterialSlotNames()[S].ToString() : FString();
		if (!Slot.Contains(TEXT("cloth")) && !(Mat && Mat->GetName().Contains(TEXT("cloth")))) continue;
		if (UMaterialInstanceDynamic* D = M->CreateAndSetMaterialInstanceDynamic(S)) D->SetVectorParameterValue(TEXT("Tint"), Cloth);
	}
	// The vehicle's name down the spine, read top to bottom, in gilt.
	FVector Mid, Half;
	A->GetActorBounds(true, Mid, Half);
	const float Depth = FMath::Abs(Half.X * Out.X) + FMath::Abs(Half.Y * Out.Y);
	UTextRenderComponent* T = NewObject<UTextRenderComponent>(A, TEXT("SpineWords"));
	T->SetMobility(EComponentMobility::Movable);
	T->SetupAttachment(A->GetRootComponent());
	T->RegisterComponent();
	T->SetHorizontalAlignment(EHTA_Center);
	T->SetVerticalAlignment(EVRTA_TextCenter);
	T->SetWorldSize(1.6f);
	T->SetTextRenderColor(FColor(214, 182, 104));
	T->SetCastShadow(false);
	T->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	T->SetText(FText::FromString(ToF(DeadIronManuals::SpineWords(B.Name))));
	// (Its words face its +X and run along its -Y: -Y down the spine.)
	T->SetWorldLocationAndRotation(Mid + Out * (Depth + 0.15f) + FVector(0.f, 0.f, 1.f), FRotationMatrix::MakeFromXY(Out, FVector::UpVector).Rotator());
}

const UDIManualsSubsystem::FOnShelf* UDIManualsSubsystem::Find(const AActor* A) const
{
	for (const FOnShelf& S : Shelf)
		if (S.Actor.Get() == A) return &S;
	return nullptr;
}

int32 UDIManualsSubsystem::FaultPage(FName Kind, const FString& FaultId)
{
	TSharedPtr<const DeadIronManuals::Book> B = Open(Kind.ToString());
	return B.IsValid() ? B->FaultPage(ToS(FaultId)) : -1;
}

int32 UDIManualsSubsystem::JobPage(FName Kind, const FString& PartOrJob)
{
	TSharedPtr<const DeadIronManuals::Book> B = Open(Kind.ToString());
	return B.IsValid() ? B->JobPage(ToS(PartOrJob)) : -1;
}

TSharedPtr<const DeadIronManuals::Book> UDIManualsSubsystem::Open(const FString& Kind)
{
	if (const TSharedPtr<const DeadIronManuals::Book>* Have = Read.Find(Kind)) return *Have;
	TSharedPtr<DeadIronManuals::Book> B = MakeShared<DeadIronManuals::Book>();
	std::string Err;
	if (!B->Load(ToS(Dir() / Kind / TEXT("pages.json")), ToS(Kind), &Err))
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] manuals: %s"), *ToF(Err));
		B.Reset();
	}
	Read.Add(Kind, B);
	return B;
}
