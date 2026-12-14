#include "Manuals/DIManualTest.h"

#include "Components/CapsuleComponent.h"
#include "Components/TextRenderComponent.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Game/DIPlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Manuals/DIManualHands.h"
#include "Manuals/DIManualsSubsystem.h"
#include "Manuals/SDIManualReader.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace DIManualTestDetail
{
const TCHAR* TestName = TEXT("manual");
constexpr double MostSeconds = 120.0;
}
using namespace DIManualTestDetail;

ADIManualTest::ADIManualTest()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
}

void ADIManualTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DIManualTest"))) return;
	for (TActorIterator<ADIManualTest> It(World); It; ++It) return;
	World->SpawnActor<ADIManualTest>();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] manual check started on %s"), *World->GetMapName());
}

ADICharacter* ADIManualTest::Player() const
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
}

UDIManualHands* ADIManualTest::Hands() const
{
	const ADICharacter* P = Player();
	return P ? P->FindComponentByClass<UDIManualHands>() : nullptr;
}

void ADIManualTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), TestName, *S); }

void ADIManualTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), TestName, *S, *Why);
	Quit();
}

void ADIManualTest::Quit()
{
	if (bDone) return;
	bDone = true;
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), TestName); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIManualTest::Next()
{
	Step++;
	StepAge = 0.0;
}

void ADIManualTest::LookAtBook(const AActor* Book)
{
	ADICharacter* P = Player();
	UDIManualsSubsystem* M = UDIManualsSubsystem::Get(this);
	if (!P || !Book || !M) return;
	FVector Mid, Half;
	Book->GetActorBounds(true, Mid, Half);
	// Stand 1.2 m out from the shelf (it hangs over the office desk, 66 cm deep, since 2026-12-09), feet on
	// whatever floor is under there.
	FVector Stand = Mid + M->Front() * 120.f;
	FHitResult Hit;
	FCollisionQueryParams Q(TEXT("ManualTest"), false, P);
	const float FloorZ = GetWorld()->LineTraceSingleByChannel(Hit, Stand + FVector(0, 0, 50), Stand - FVector(0, 0, 400), ECC_Visibility, Q) ? float(Hit.ImpactPoint.Z) : float(Mid.Z) - 120.f;
	const float HalfH = P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	P->SetActorLocation(FVector(Stand.X, Stand.Y, FloorZ + HalfH + 2.f), false, nullptr, ETeleportType::TeleportPhysics);
	if (APlayerController* PC = Cast<APlayerController>(P->GetController()))
	{
		FVector Eye;
		FRotator Look;
		PC->GetPlayerViewPoint(Eye, Look);
		PC->SetControlRotation((Mid - Eye).Rotation());
	}
}

void ADIManualTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	StepAge += DeltaSeconds;
	if (GetGameTimeSinceCreation() > MostSeconds) return Fail(TEXT("time"), TEXT("the check took too long"));
	UDIManualsSubsystem* M = UDIManualsSubsystem::Get(this);
	ADIPlayerController* PC = GetWorld() ? Cast<ADIPlayerController>(GetWorld()->GetFirstPlayerController()) : nullptr;
	UDIManualHands* H = Hands();
	if (!M || !PC || !Player()) return;
	const TArray<UDIManualsSubsystem::FOnShelf>& Books = M->Books();
	const int32 Mid = Books.Num() / 2;
	if (Step >= 2 && !H) return Fail(TEXT("hands"), TEXT("the player's hands at the shelf went"));

	switch (Step)
	{
	case 0:   // shelf
	{
		if (Books.Num() == 0)
		{
			if (StepAge > 15.0) Fail(TEXT("shelf"), TEXT("no books on the shelf (props tagged DIManual: Tools/shed/ue_shed.py, Data/Manuals/shelf.json)"));
			return;
		}
		for (const UDIManualsSubsystem::FOnShelf& B : Books)
		{
			const AActor* A = B.Actor.Get();
			const UTextRenderComponent* T = A ? A->FindComponentByClass<UTextRenderComponent>() : nullptr;
			if (!A || A->IsHidden()) return Fail(TEXT("shelf"), FString::Printf(TEXT("the %s book isn't standing"), UTF8_TO_TCHAR(B.Book.Kind.c_str())));
			if (!T || !T->IsVisible()) return Fail(TEXT("shelf"), FString::Printf(TEXT("the %s book has nothing down its spine"), UTF8_TO_TCHAR(B.Book.Kind.c_str())));
		}
		int32 Stood = 0;
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
			if (It->ActorHasTag(UDIManualsSubsystem::BookTag) && !It->IsHidden()) ++Stood;
		if (Stood != Books.Num()) return Fail(TEXT("shelf"), FString::Printf(TEXT("%d books stand for %d on the list"), Stood, Books.Num()));
		Pass(FString::Printf(TEXT("shelf (%d books)"), Books.Num()));
		LookAtBook(Books[Mid].Actor.Get());
		return Next();
	}
	case 1:   // look
	{
		LookAtBook(Books[Mid].Actor.Get());
		if (StepAge < 0.5) return;
		if (!H) return Fail(TEXT("look"), TEXT("the player has no hands at the shelf (UDIManualHands)"));
		if (H->At() != Books[Mid].Actor.Get())
		{
			if (StepAge > 4.0) Fail(TEXT("look"), FString::Printf(TEXT("looking at the %s book, the hands see %s"), UTF8_TO_TCHAR(Books[Mid].Book.Kind.c_str()), H->At() ? *H->At()->GetName() : TEXT("nothing")));
			return;
		}
		if (!H->GlowShown()) return Fail(TEXT("look"), TEXT("the book looked at doesn't glow (M_FitGlow imported? Tools/ue_build_workshop.py)"));
		if (Books.Num() > 1)
		{
			LookAtBook(Books[Mid - 1 >= 0 ? Mid - 1 : Mid + 1].Actor.Get());
			Index = Mid - 1 >= 0 ? Mid - 1 : Mid + 1;
		}
		else Index = Mid;
		Pass(TEXT("look"));
		return Next();
	}
	case 2:   // look at the neighbour, then open it
	{
		LookAtBook(Books[Index].Actor.Get());
		if (StepAge < 0.5) return;
		if (H->At() != Books[Index].Actor.Get())
		{
			if (StepAge > 4.0) Fail(TEXT("look"), TEXT("the glow didn't move to the next book along"));
			return;
		}
		if (!H->OpenBook(UTF8_TO_TCHAR(Books[Index].Book.Kind.c_str()))) return Fail(TEXT("open"), TEXT("the book won't open"));
		TSharedPtr<SDIManualReader> R = H->Reader();
		if (!R.IsValid() || !PC->IsPanelUp()) return Fail(TEXT("open"), TEXT("no book on the screen"));
		if (R->Current() != 0 || !R->PicturesShown()) return Fail(TEXT("open"), TEXT("it doesn't open at its cover, or the cover's picture won't load"));
		Pass(TEXT("open"));
		return Next();
	}
	case 3:   // turn
	{
		TSharedPtr<SDIManualReader> R = H->Reader();
		TSharedPtr<const DeadIronManuals::Book> B = M->Open(UTF8_TO_TCHAR(Books[Index].Book.Kind.c_str()));
		if (!R.IsValid() || !B.IsValid()) return Fail(TEXT("turn"), TEXT("the book shut"));
		R->Show(B->PageOf("contents", 1));
		if (!R->PicturesShown() || R->LinksShown() == 0) return Fail(TEXT("turn"), TEXT("the contents won't show, or have no links"));
		const DeadIronManuals::Spread S = DeadIronManuals::SpreadOf(R->Current(), B->Count());
		const int32 On = S.Left >= 0 && !B->Pages[S.Left].Links.empty() ? S.Left : S.Right;
		if (On < 0 || B->Pages[On].Links.empty()) return Fail(TEXT("turn"), TEXT("no link on the contents' spread"));
		const int32 To = B->Pages[On].Links[0].To;
		R->Show(To);
		if (R->Current() != To || !R->PicturesShown()) return Fail(TEXT("turn"), FString::Printf(TEXT("the contents' first line didn't turn to page %d"), To));
		const int32 Was = R->Current();
		R->TurnBy(1);
		R->TurnBy(-1);
		if (DeadIronManuals::SpreadOf(R->Current(), B->Count()).Left != DeadIronManuals::SpreadOf(Was, B->Count()).Left) return Fail(TEXT("turn"), TEXT("on a spread and back isn't where it was"));
		R->Show(B->PageOf("index", B->Count() - 1));
		if (!R->PicturesShown()) return Fail(TEXT("turn"), TEXT("the index's picture won't load"));
		Pass(TEXT("turn"));
		return Next();
	}
	case 4:   // search
	{
		TSharedPtr<SDIManualReader> R = H->Reader();
		if (!R.IsValid()) return Fail(TEXT("search"), TEXT("the book shut"));
		R->SetQuery(TEXT("brake"));
		const DeadIronManuals::Found& F = R->Results();
		if (F.Total == 0 || F.Hits.empty()) return Fail(TEXT("search"), TEXT("\"brake\" finds nothing"));
		R->Show(F.Hits[0].Page);
		if (R->Current() != F.Hits[0].Page || !R->PicturesShown()) return Fail(TEXT("search"), TEXT("the first hit didn't turn to its page"));
		Pass(FString::Printf(TEXT("search (%d found on %d pages)"), F.Total, F.Pages));
		R->Close();
		Index = 0;
		return Next();
	}
	case 5:   // all
	{
		if (PC->IsPanelUp()) return;
		if (Index >= Books.Num())
		{
			Pass(TEXT("all"));
			return Quit();
		}
		const FString Kind = UTF8_TO_TCHAR(Books[Index].Book.Kind.c_str());
		if (!H->OpenBook(Kind)) return Fail(TEXT("all"), FString::Printf(TEXT("the %s book won't open"), *Kind));
		TSharedPtr<SDIManualReader> R = H->Reader();
		TSharedPtr<const DeadIronManuals::Book> B = M->Open(Kind);
		if (!R.IsValid() || !R->PicturesShown()) return Fail(TEXT("all"), FString::Printf(TEXT("the %s book's cover won't load"), *Kind));
		R->Show(B->PageOf("contents", 1));
		if (!R->PicturesShown() || R->LinksShown() == 0) return Fail(TEXT("all"), FString::Printf(TEXT("the %s book's contents won't show"), *Kind));
		R->Close();
		Index++;
		return;
	}
	default:
		return;
	}
}
