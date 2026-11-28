#include "Shed/SDINoticeboard.h"

#include "Game/DIPlayerController.h"
#include "GameFramework/Pawn.h"
#include "InputCoreTypes.h"
#include "Shed/DINoticeboardHands.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
FSlateFontInfo Font(int32 Size, bool bBold = false) { return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size); }
const FLinearColor Ink(0.11f, 0.09f, 0.07f);
const FLinearColor Cork(0.55f, 0.40f, 0.25f, 0.97f);
const FLinearColor Paper(0.93f, 0.91f, 0.85f);
const FLinearColor Faint(0.30f, 0.27f, 0.23f);
} // namespace

void SDINoticeboard::Construct(const FArguments& InArgs)
{
	Hands = InArgs._Hands;
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	for (const DeadIronShed::Offer& O : InArgs._Offers)
	{
		const FName Kind(UTF8_TO_TCHAR(O.Kind.c_str()));
		const FString Title = UTF8_TO_TCHAR(O.Name.c_str());
		const FString About = UTF8_TO_TCHAR(O.About.c_str());
		const FString Tag = O.bCrane ? TEXT("for the shed") : O.bTrailer ? TEXT("trailer") : TEXT("to start in");
		TSharedRef<SButton> B = SNew(SButton)
			.ButtonColorAndOpacity(Paper)
			.ContentPadding(FMargin(14.f, 8.f))
			.OnClicked(this, &SDINoticeboard::Choose, Kind)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(STextBlock).Text(FText::FromString(Title)).Font(Font(16, true)).ColorAndOpacity(Ink)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(Tag)).Font(Font(11)).ColorAndOpacity(Faint)]
				]
				+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(About)).Font(Font(12)).ColorAndOpacity(Faint).AutoWrapText(true)]
			];
		if (!First.IsValid()) First = B;
		List->AddSlot().AutoHeight().Padding(0.f, 4.f)[B];
	}
	TSharedRef<SButton> CloseButton = SNew(SButton)
		.ButtonColorAndOpacity(Paper)
		.HAlign(HAlign_Center)
		.ContentPadding(FMargin(14.f, 6.f))
		.OnClicked(this, &SDINoticeboard::Close)
		[SNew(STextBlock).Text(FText::FromString(TEXT("Close"))).Font(Font(14, true)).ColorAndOpacity(Ink)];
	if (!First.IsValid()) First = CloseButton;
	ChildSlot
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Center)
	[
		SNew(SBox)
		.WidthOverride(620.f)
		.MaxDesiredHeight(760.f)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(Cork)
			.Padding(22.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("THE NOTICEBOARD"))).Font(Font(22, true)).ColorAndOpacity(Paper)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 12.f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("Pick what you want brought to the yard. Vehicles stand out by the truck bay, in the state the Gameplay settings find them.")))
					.Font(Font(12)).ColorAndOpacity(Paper).AutoWrapText(true)
				]
				+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[List]]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)[CloseButton]
			]
		]
	];
}

FReply SDINoticeboard::Choose(FName Kind)
{
	if (UDINoticeboardHands* H = Hands.Get()) H->Order(Kind);
	return FReply::Handled();
}

FReply SDINoticeboard::Close()
{
	if (UDINoticeboardHands* H = Hands.Get())
		if (APawn* P = Cast<APawn>(H->GetOwner()))
			if (ADIPlayerController* PC = Cast<ADIPlayerController>(P->GetController())) PC->ClosePanel();
	return FReply::Handled();
}

FReply SDINoticeboard::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	// (Esc is the controller's own: it closes whatever is up.)
	if (InKeyEvent.GetKey() == EKeys::Gamepad_FaceButton_Right) return Close();
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}
