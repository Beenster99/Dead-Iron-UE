#include "Manuals/SDIManualReader.h"

#include "Brushes/SlateColorBrush.h"
#include "DeadIron.h"
#include "Framework/Application/SlateApplication.h"
#include "Engine/Texture2D.h"
#include "Game/DIPlayerController.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "DeadIronManuals"

using namespace DeadIronManuals;

namespace
{
// A page as laid out (its picture is 930 x 1320, the same shape); the spread is two of them.
constexpr float PageW = 620.f, PageH = 880.f;
// Pictures kept loaded either side of the spread showing.
constexpr int32 KeepNear = 6;

FSlateFontInfo Font(int32 Size, bool bBold = false) { return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size); }
FString ToF(const std::string& S) { return UTF8_TO_TCHAR(S.c_str()); }
std::string ToS(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }

const FLinearColor Shade(0.f, 0.f, 0.f, 0.6f);
const FLinearColor Desk(0.06f, 0.05f, 0.04f, 0.97f);
const FLinearColor Side(0.09f, 0.08f, 0.065f, 1.f);
const FLinearColor Ink(0.92f, 0.90f, 0.84f);
const FLinearColor Dim(0.62f, 0.60f, 0.55f);
const FLinearColor Amber(1.0f, 0.70f, 0.30f);

// A link on a page: nothing to see until the pointer is over it, then a faint gold wash.
const FButtonStyle& LinkStyle()
{
	static FButtonStyle S = []() {
		FButtonStyle B = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder");
		FSlateColorBrush Wash(FLinearColor(1.f, 0.78f, 0.25f, 0.22f));
		B.SetHovered(Wash).SetPressed(FSlateColorBrush(FLinearColor(1.f, 0.78f, 0.25f, 0.38f)));
		return B;
	}();
	return S;
}

TSharedRef<SWidget> BarButton(const FText& Label, TFunction<void()> OnClick)
{
	return SNew(SButton)
		.ContentPadding(FMargin(12.f, 5.f))
		.IsFocusable(false)
		.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
		[SNew(STextBlock).Text(Label).Font(Font(14))];
}
} // namespace

void SDIManualReader::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	Book = InArgs._Book;
	Dir = InArgs._Dir;
	check(Book.IsValid());
	const FString Title = FString::Printf(TEXT("%s WORKSHOP MANUAL"), *ToF(SpineWords(Book->Name)));

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(Shade)
		.Padding(FMargin(40.f, 24.f))
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(Desk)
			.Padding(FMargin(18.f, 14.f))
			[
				SNew(SVerticalBox)
				// The bar: the book's name, the search (always there), contents, index, back, close.
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 18.f, 0.f)
					[SNew(STextBlock).Text(FText::FromString(Title)).Font(Font(18, true)).ColorAndOpacity(Ink)]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
					[
						SAssignNew(Search, SEditableTextBox)
						.Font(Font(16))
						.HintText(LOCTEXT("Find", "Search this book: clutch, points gap, bleed, torque..."))
						.OnTextChanged_Lambda([this](const FText& T) { SetQuery(T.ToString()); })
						.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type How) {
							if (How == ETextCommit::OnEnter && !Hits.Hits.empty()) Show(Hits.Hits[0].Page);
						})
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)
					[BarButton(LOCTEXT("Contents", "Contents"), [this]() { Show(Book->PageOf("contents", 1)); })]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)
					[BarButton(LOCTEXT("Index", "Index"), [this]() { Show(Book->PageOf("index", Book->Count() - 1)); })]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)
					[BarButton(LOCTEXT("Back", "Back"), [this]() { Back(); })]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)
					[BarButton(LOCTEXT("Close", "Put it back  (Esc)"), [this]() { Close(); })]
				]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SHorizontalBox)
					// What the search found, down the left (only while there is something typed).
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 14.f, 0.f)
					[
						SAssignNew(ResultsSide, SBox).WidthOverride(360.f).Visibility(EVisibility::Collapsed)
						[
							SNew(SBorder)
							.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
							.BorderBackgroundColor(Side)
							.Padding(FMargin(10.f, 8.f))
							[
								SNew(SScrollBox)
								+ SScrollBox::Slot()[SAssignNew(ResultsList, SVerticalBox)]
							]
						]
					]
					// Back a spread.
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[BarButton(FText::FromString(TEXT("‹")), [this]() { TurnBy(-1); })]
					// The open book.
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(8.f, 0.f)
					[
						SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
						[
							SNew(SBox).WidthOverride(PageW * 2.f).HeightOverride(PageH)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth()[SAssignNew(LeftSlot, SBox).WidthOverride(PageW).HeightOverride(PageH)]
								+ SHorizontalBox::Slot().AutoWidth()[SAssignNew(RightSlot, SBox).WidthOverride(PageW).HeightOverride(PageH)]
							]
						]
					]
					// On a spread.
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[BarButton(FText::FromString(TEXT("›")), [this]() { TurnBy(1); })]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()
					[SNew(STextBlock).Font(Font(14, true)).ColorAndOpacity(Ink).Text_Lambda([this]() { return Counter(); })]
					+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right)
					[
						SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Dim)
						.Text(LOCTEXT("Foot", "Turn: the arrows, Left/Right, Page Up/Down or the wheel.  Home: contents.  End: index.  Click a line in the contents or a page number in the index to go there. Only you see this book: the game carries on round you."))
					]
				]
			]
		]
	];
	Show(InArgs._StartPage, false);
	// (Opened somewhere in the book: Back goes to its contents.)
	if (At > 0) History.Push(Book->PageOf("contents", 1));
}

void SDIManualReader::AddReferencedObjects(FReferenceCollector& Collector)
{
	for (TPair<int32, TObjectPtr<UTexture2D>>& P : Pictures) Collector.AddReferencedObject(P.Value);
}

FText SDIManualReader::Counter() const { return FText::FromString(ToF(Where(At, Book->Count()))); }

UTexture2D* SDIManualReader::Picture(int32 Page)
{
	if (Page < 0 || Page >= Book->Count()) return nullptr;
	if (const TObjectPtr<UTexture2D>* Have = Pictures.Find(Page)) return Have->Get();
	const FString Path = Dir / ToF(DeadIronManuals::Book::PictureName(Page));
	UTexture2D* Tex = FPaths::FileExists(Path) ? FImageUtils::ImportFileAsTexture2D(Path) : nullptr;
	if (!Tex)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] manuals: page picture %s won't load"), *Path);
	}
	Pictures.Add(Page, Tex);
	// (Only a few either side are kept.)
	for (auto It = Pictures.CreateIterator(); It; ++It)
		if (FMath::Abs(It->Key - At) > KeepNear) It.RemoveCurrent();
	return Tex;
}

bool SDIManualReader::PicturesShown() const
{
	const Spread S = SpreadOf(At, Book->Count());
	for (int32 P : {S.Left, S.Right})
		if (P >= 0)
		{
			const TObjectPtr<UTexture2D>* T = Pictures.Find(P);
			if (!T || !T->Get()) return false;
		}
	return true;
}

void SDIManualReader::Show(int32 Page, bool bRemember)
{
	Page = FMath::Clamp(Page, 0, Book->Count() - 1);
	const Spread Was = SpreadOf(At, Book->Count()), Now = SpreadOf(Page, Book->Count());
	if (bRemember && (Was.Left != Now.Left || Was.Right != Now.Right)) History.Push(At);
	At = Page;
	Rebuild();
}

void SDIManualReader::TurnBy(int32 DirSign) { Show(Turn(At, Book->Count(), DirSign), false); }

void SDIManualReader::Back()
{
	if (History.IsEmpty()) return;
	Show(History.Pop(), false);
}

void SDIManualReader::Close()
{
	if (ADIPlayerController* PC = Owner.Get()) PC->ClosePanel();
}

void SDIManualReader::Rebuild()
{
	const Spread S = SpreadOf(At, Book->Count());
	Links = 0;
	LeftSlot->SetContent(MakePage(S.Left, 0));
	RightSlot->SetContent(MakePage(S.Right, 1));
	// (Read the next spread's pictures ahead, so the turn is quick.)
	const Spread N = SpreadOf(Turn(At, Book->Count(), 1), Book->Count());
	Picture(N.Left);
	Picture(N.Right);
}

TSharedRef<SWidget> SDIManualReader::MakePage(int32 Page, int32 SideIndex)
{
	UTexture2D* Tex = Picture(Page);
	if (!Tex) return SNullWidget::NullWidget;
	FSlateBrush& B = Brush[SideIndex];
	B = FSlateBrush();
	B.SetResourceObject(Tex);
	B.ImageSize = FVector2D(PageW, PageH);
	TSharedRef<SConstraintCanvas> Canvas = SNew(SConstraintCanvas);
	for (const Link& K : Book->Pages[size_t(Page)].Links)
	{
		const int32 To = K.To;
		Canvas->AddSlot()
			.Offset(FMargin(K.X * PageW, K.Y * PageH, K.W * PageW, K.H * PageH))
			[
				SNew(SButton)
				.ButtonStyle(&LinkStyle())
				.IsFocusable(false)
				.Cursor(EMouseCursor::Hand)
				.OnClicked_Lambda([this, To]() { Show(To); return FReply::Handled(); })
			];
		++Links;
	}
	return SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SImage).Image(&B)]
		+ SOverlay::Slot()[Canvas];
}

void SDIManualReader::SetQuery(const FString& InQuery)
{
	Query = InQuery.TrimStartAndEnd();
	if (Search.IsValid() && Search->GetText().ToString() != InQuery) Search->SetText(FText::FromString(InQuery));
	Hits = Query.IsEmpty() ? Found() : DeadIronManuals::Search(*Book, ToS(Query));
	RebuildResults();
}

void SDIManualReader::RebuildResults()
{
	ResultsSide->SetVisibility(Query.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible);
	ResultsList->ClearChildren();
	if (Query.IsEmpty()) return;
	const FText Head = Hits.Total == 0
		? FText::Format(LOCTEXT("None", "Nothing in this book for \"{0}\". Try fewer or other words."), FText::FromString(Query))
		: FText::Format(LOCTEXT("Found", "{0} found on {1} pages"), FText::AsNumber(Hits.Total), FText::AsNumber(Hits.Pages));
	ResultsList->AddSlot().AutoHeight().Padding(4.f, 2.f, 4.f, 8.f)[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Dim).AutoWrapText(true).Text(Head)];
	const FText Mark = FText::FromString(Query);
	for (const Hit& H : Hits.Hits)
	{
		const int32 To = H.Page;
		ResultsList->AddSlot().AutoHeight().Padding(0.f, 2.f)
			[
				SNew(SButton)
				.ButtonStyle(FCoreStyle::Get(), "NoBorder")
				.IsFocusable(false)
				.ContentPadding(FMargin(6.f, 4.f))
				.OnClicked_Lambda([this, To]() { Show(To); return FReply::Handled(); })
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f)
						[SNew(STextBlock).Text(FText::FromString(ToF(H.Head))).Font(Font(14, true)).ColorAndOpacity(H.bInHead ? Amber : Ink).AutoWrapText(true).HighlightText(Mark)]
						+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f, 0.f, 0.f)
						[SNew(STextBlock).Text(FText::Format(LOCTEXT("PageN", "p. {0}"), FText::AsNumber(H.Page))).Font(Font(12)).ColorAndOpacity(Dim)]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[SNew(STextBlock).Text(FText::FromString(ToF(H.Before + H.Match + H.After))).Font(Font(12)).ColorAndOpacity(Dim).AutoWrapText(true).HighlightText(Mark)]
				]
			];
	}
}

FReply SDIManualReader::OnMouseWheel(const FGeometry&, const FPointerEvent& MouseEvent)
{
	TurnBy(MouseEvent.GetWheelDelta() < 0.f ? 1 : -1);
	return FReply::Handled();
}

FReply SDIManualReader::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	// (Esc is the controller's own: it closes whatever panel is up. The search box keeps its own keys while
	// it has the keyboard.)
	const FKey K = InKeyEvent.GetKey();
	if (K == EKeys::Gamepad_FaceButton_Right) { Close(); return FReply::Handled(); }
	if (K == EKeys::Right || K == EKeys::PageDown || K == EKeys::Down || K == EKeys::Gamepad_RightShoulder || K == EKeys::Gamepad_DPad_Right) { TurnBy(1); return FReply::Handled(); }
	if (K == EKeys::Left || K == EKeys::PageUp || K == EKeys::Up || K == EKeys::Gamepad_LeftShoulder || K == EKeys::Gamepad_DPad_Left) { TurnBy(-1); return FReply::Handled(); }
	if (K == EKeys::Home) { Show(Book->PageOf("contents", 1)); return FReply::Handled(); }
	if (K == EKeys::End) { Show(Book->PageOf("index", Book->Count() - 1)); return FReply::Handled(); }
	if (K == EKeys::BackSpace) { Back(); return FReply::Handled(); }
	if (K == EKeys::Enter && Search.IsValid())
	{
		FSlateApplication::Get().SetAllUserFocus(Search, EFocusCause::SetDirectly);
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

#undef LOCTEXT_NAMESPACE
