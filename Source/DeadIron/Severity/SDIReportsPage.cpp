#include "Severity/SDIReportsPage.h"
#include "Shed/DIBoardPages.h"
#include "UI/Front/DIStyle.h"

#include "GameFramework/Pawn.h"
#include "Severity/DISeverityComponent.h"
#include "Severity/DISeverityHands.h"
#include "Severity/DISeveritySubsystem.h"
#include "Shed/DINoticeboardHands.h"
#include "Styling/CoreStyle.h"
#include "Vehicle/DITruck.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace DIReportsPageDetail
{
FSlateFontInfo Font(int32 Size, bool bBold = false) { return FDIStyle::Info(bBold ? EDIFace::Heading : EDIFace::Value, Size + 2); }
const FLinearColor Ink(0.11f, 0.09f, 0.07f);
const FLinearColor Paper(0.93f, 0.91f, 0.85f);
const FLinearColor Picked(0.98f, 0.86f, 0.45f);
} // namespace DIReportsPageDetail

TSharedRef<SWidget> SDIReportsPage::Make(UDINoticeboardHands* Hands)
{
	return SNew(SDIReportsPage).Player(Hands ? Cast<APawn>(Hands->GetOwner()) : nullptr);
}

void SDIReportsPage::Construct(const FArguments& InArgs)
{
	Player = InArgs._Player;
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("What each truck in trouble will take. Pick the class of job you judge her: the board tells the others what to bring. "
										 "A report stands once she has been moved from where she was found, and a right one pays.")))
			.Font(DIReportsPageDetail::Font(12)).ColorAndOpacity(DIReportsPageDetail::Paper).AutoWrapText(true)
		]
		+ SVerticalBox::Slot().AutoHeight()[SAssignNew(List, SVerticalBox)]
	];
	Rebuild();
}

void SDIReportsPage::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const UDISeveritySubsystem* S = Player.IsValid() ? UDISeveritySubsystem::Get(Player.Get()) : nullptr;
	if (S && S->Revision() != Drawn) Rebuild();
}

void SDIReportsPage::Rebuild()
{
	if (!List) return;
	List->ClearChildren();
	UDISeveritySubsystem* S = Player.IsValid() ? UDISeveritySubsystem::Get(Player.Get()) : nullptr;
	if (!S) return;
	Drawn = S->Revision();
	const TArray<ADITruck*> Jobs = S->Jobs();
	if (Jobs.Num() == 0)
	{
		List->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("No trucks in trouble found yet."))).Font(DIReportsPageDetail::Font(14)).ColorAndOpacity(DIReportsPageDetail::Paper)];
		return;
	}
	for (ADITruck* T : Jobs)
	{
		const UDISeverityComponent* C = UDISeverityComponent::Of(T);
		if (!C) continue;
		const DeadIronSeverity::ClassInfo* Rep = S->Class(C->Reported());
		FString Status = Rep ? FString::Printf(TEXT("Reported: %s (%s)"), *FString(UTF8_TO_TCHAR(Rep->Name.c_str())).ToLower(), *C->ReportedBy()) : FString(TEXT("Not reported yet"));
		if (!C->ReportOpen()) Status += TEXT(" (she has been moved: it stands)");
		if (C->ReportPaid()) Status += TEXT(". A good report: paid.");
		TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
		TWeakObjectPtr<ADITruck> WeakT = T;
		TWeakObjectPtr<APawn> WeakP = Player;
		for (int32 Cls = 1; Cls <= 5; Cls++)
		{
			const int32 Sent = Cls == 5 ? 0 : Cls;
			const DeadIronSeverity::ClassInfo* I = S->Class(Sent);
			const FString Label = I ? FString(UTF8_TO_TCHAR(I->Name.c_str())) : FString(TEXT("Not sure yet"));
			const FString Tip = I ? FString(UTF8_TO_TCHAR(I->Short.c_str())) : FString(TEXT("Take the report back"));
			Buttons->AddSlot().AutoWidth().Padding(0, 0, 6, 0)
			[
				SNew(SButton)
				.IsEnabled(C->ReportOpen())
				.ToolTipText(FText::FromString(Tip))
				.ButtonStyle(&DIBoardPages::ButtonStyle(false))
				.ButtonColorAndOpacity(C->Reported() == Sent && Sent > 0 ? DIReportsPageDetail::Picked : DIReportsPageDetail::Paper)
				.OnClicked_Lambda([WeakT, WeakP, Sent]() {
					if (UDISeverityHands* H = UDISeverityHands::Of(WeakP.Get()))
						if (WeakT.IsValid()) H->ServerReport(WeakT.Get(), uint8(Sent));
					return FReply::Handled();
				})
				[SNew(STextBlock).Text(FText::FromString(Label)).Font(DIReportsPageDetail::Font(12, true)).ColorAndOpacity(DIReportsPageDetail::Ink)]
			];
		}
		TSharedRef<SVerticalBox> Card = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(C->Name())).Font(DIReportsPageDetail::Font(16, true)).ColorAndOpacity(DIReportsPageDetail::Paper)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[SNew(STextBlock).Text(FText::FromString(Status)).Font(DIReportsPageDetail::Font(12)).ColorAndOpacity(DIReportsPageDetail::Paper).AutoWrapText(true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)[Buttons];
		if (Rep)
			Card->AddSlot().AutoHeight().Padding(0, 2)
			[
				SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("Bring: %s"), UTF8_TO_TCHAR(Rep->Bring.c_str())))).Font(DIReportsPageDetail::Font(12)).ColorAndOpacity(DIReportsPageDetail::Picked).AutoWrapText(true)
			];
		List->AddSlot().AutoHeight().Padding(0, 0, 0, 14)[Card];
	}
}
