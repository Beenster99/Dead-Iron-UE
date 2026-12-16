#include "Help/SDIHelpScreen.h"
#include "UI/Front/DIStyle.h"

#include "Game/DIKeys.h"

#include "Help/DIHelpLibrary.h"
#include "Game/DIPlayerController.h"
#include "Net/DINetVersion.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/SRichTextBlock.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "DeadIronHelp"

namespace
{
using namespace DeadIronHelp;

FSlateFontInfo Font(int32 Size, bool bBold = false)
{
	return FDIStyle::Info(bBold ? EDIFace::Heading : EDIFace::Value, Size + 2);
}

const FLinearColor Shade(0.f, 0.f, 0.f, 0.55f);
const FLinearColor Panel(0.02f, 0.02f, 0.018f, 0.94f);
const FLinearColor Side(0.05f, 0.05f, 0.045f, 1.f);
const FLinearColor TipBack(0.10f, 0.09f, 0.06f, 1.f);
const FLinearColor Ink(0.92f, 0.90f, 0.84f);
const FLinearColor Dim(0.62f, 0.60f, 0.55f);
const FLinearColor Amber(1.0f, 0.70f, 0.30f);
const FLinearColor Link(0.55f, 0.78f, 1.0f);

// The rich text's styles: Normal, b (bold), key (a key's name), Heading, Title, and links.
const ISlateStyle& Styles()
{
	static TSharedPtr<FSlateStyleSet> S;
	if (!S.IsValid())
	{
		S = MakeShared<FSlateStyleSet>(TEXT("DeadIronHelp"));
		const FTextBlockStyle Normal = FTextBlockStyle(FCoreStyle::Get().GetWidgetStyle<FTextBlockStyle>("NormalText"))
			.SetFont(Font(15)).SetColorAndOpacity(Ink);
		S->Set("Normal", Normal);
		S->Set("b", FTextBlockStyle(Normal).SetFont(Font(15, true)));
		S->Set("key", FTextBlockStyle(Normal).SetFont(Font(15, true)).SetColorAndOpacity(Amber));
		S->Set("Head", FTextBlockStyle(Normal).SetFont(Font(19, true)));
		S->Set("Cell", FTextBlockStyle(Normal).SetFont(Font(14)));
		S->Set("CellHead", FTextBlockStyle(Normal).SetFont(Font(14, true)).SetColorAndOpacity(Dim));
		S->Set("Caption", FTextBlockStyle(Normal).SetFont(Font(13)).SetColorAndOpacity(Dim));
		FHyperlinkStyle L = FCoreStyle::Get().GetWidgetStyle<FHyperlinkStyle>("Hyperlink");
		L.SetTextStyle(FTextBlockStyle(Normal).SetColorAndOpacity(Link));
		S->Set("Hyperlink", L);
	}
	return *S;
}

const FTextBlockStyle& Style(FName Name) { return Styles().GetWidgetStyle<FTextBlockStyle>(Name); }

FString& LastRead()
{
	static FString S;
	return S;
}

// The contents' sections that are opened out (the rest show only their heading and how many topics they
// hold), kept for the session so help opens as it was left. The first time, only the section of the topic
// it opens at is open: the contents start as an overview.
TSet<FString>& OpenSections()
{
	static TSet<FString> S;
	return S;
}

TSharedRef<SWidget> PlainButton(const TSharedRef<SWidget>& Content, TFunction<void()> OnClick)
{
	return SNew(SButton)
		.ButtonStyle(FCoreStyle::Get(), "NoBorder")
		.ContentPadding(FMargin(6.f, 3.f))
		.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
		[Content];
}

TSharedRef<SWidget> BarButton(const FText& Label, TFunction<void()> OnClick)
{
	return SNew(SButton)
		.ContentPadding(FMargin(12.f, 5.f))
		.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
		[SNew(STextBlock).Text(Label).Font(Font(14))];
}
} // namespace

FString SDIHelpScreen::FirstTopic()
{
	if (!LastRead().IsEmpty()) return LastRead();
	TSharedRef<FDIHelpLibrary> L = FDIHelpLibrary::Get();
	if (L->Lib().Find("welcome")) return TEXT("welcome");
	const auto& C = L->Lib().Contents();
	return C.empty() || C[0].Topics.empty() ? FString() : FDIHelpLibrary::ToF(C[0].Topics[0]->Id);
}

TSharedPtr<SWidget> SDIHelpScreen::SearchBox() const { return Search; }

TSharedRef<SWidget> SDIHelpScreen::Rich(const FString& Markup, FName StyleName)
{
	return SNew(SRichTextBlock)
		.Text(FText::FromString(Markup))
		.TextStyle(&Style(StyleName))
		.DecoratorStyleSet(&Styles())
		.AutoWrapText(true)
		+ SRichTextBlock::HyperlinkDecorator(TEXT("topic"), FSlateHyperlinkRun::FOnClick::CreateSP(this, &SDIHelpScreen::OnLink));
}

void SDIHelpScreen::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	Library = FDIHelpLibrary::With(InArgs._ExtraTopic);

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(Shade)
		.Padding(FMargin(60.f, 36.f))
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(Panel)
			.Padding(FMargin(22.f, 18.f))
			[
				SNew(SVerticalBox)
				// The bar: name, search, contents, back, close.
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 18.f, 0.f)
					[SNew(STextBlock).Text(LOCTEXT("Help", "DEAD IRON HELP")).Font(Font(22, true)).ColorAndOpacity(Ink)]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
					[
						SAssignNew(Search, SEditableTextBox)
						.Font(Font(16))
						.HintText(LOCTEXT("Find", "Search the help: winch, bleed screw, paint, host..."))
						.OnTextChanged_Lambda([this](const FText& T) { SetQuery(T.ToString()); })
						.OnTextCommitted_Lambda([this](const FText& T, ETextCommit::Type How) {
							if (How != ETextCommit::OnEnter) return;
							const std::vector<Hit> Hits = Library->Lib().Search(FDIHelpLibrary::ToS(T.ToString()), 1);
							if (!Hits.empty()) ShowTopic(FDIHelpLibrary::ToF(Hits[0].T->Id));
						})
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)
					[BarButton(LOCTEXT("Contents", "Contents"), [this]() { if (Search.IsValid()) Search->SetText(FText::GetEmpty()); SetQuery(FString()); })]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)
					[BarButton(LOCTEXT("Back", "Back"), [this]() { Back(); })]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)
					[BarButton(LOCTEXT("Close", "Close  (F1)"), [this]() { Close(); })]
				]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SHorizontalBox)
					// Down the left: the contents (sections fold open and shut on their headings), or what the search found.
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SBox).WidthOverride(380.f)
						[
							SNew(SBorder)
							.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
							.BorderBackgroundColor(Side)
							.Padding(FMargin(10.f, 8.f))
							[
								SNew(SScrollBox)
								+ SScrollBox::Slot()[SAssignNew(Left, SVerticalBox)]
							]
						]
					]
					// The topic.
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(24.f, 0.f, 0.f, 0.f)
					[
						SAssignNew(BodyScroll, SScrollBox)
						+ SScrollBox::Slot()
						[
							SNew(SBox).MaxDesiredWidth(980.f)
							[SAssignNew(Body, SVerticalBox)]
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
				[
					SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Dim)
					.Text(FText::Format(LOCTEXT("Foot", "{0}. Opening help only stops your own controls: in co-op the game carries on around you. F1 or Esc to go back to it."),
						FText::FromString(DINetVersion::BuildName())))
				]
			]
		]
	];

	FString Start = InArgs._StartTopic;
	if (Start.IsEmpty() || !Library->Lib().Find(FDIHelpLibrary::ToS(Start))) Start = FirstTopic();
	ShowTopic(Start, false);
}

UTexture2D* SDIHelpScreen::PictureFor(const FString& ShotId)
{
	if (const int32* I = TextureOf.Find(ShotId)) return Textures[*I];
	UTexture2D* Tex = FDIHelpLibrary::Picture(ShotId);
	TextureOf.Add(ShotId, Textures.Add(Tex));
	return Tex;
}

void SDIHelpScreen::Close()
{
	if (ADIPlayerController* PC = Owner.Get()) PC->CloseHelp();
}

void SDIHelpScreen::Back()
{
	if (History.IsEmpty()) return;
	const FString Id = History.Pop();
	ShowTopic(Id, false);
}

void SDIHelpScreen::SetQuery(const FString& InQuery)
{
	Query = InQuery.TrimStartAndEnd();
	if (Search.IsValid() && Search->GetText().ToString() != InQuery) Search->SetText(FText::FromString(InQuery));
	RebuildLeft();
}

void SDIHelpScreen::ShowTopic(const FString& Id, bool bRemember)
{
	const Topic* T = Library->Lib().Find(FDIHelpLibrary::ToS(Id));
	if (!T) return;
	// Going to a topic in another section (a link, the search, Back) opens its section out, so the
	// contents show where you are; it can be shut again from its heading.
	const Topic* Was = Current.IsEmpty() ? nullptr : Library->Lib().Find(FDIHelpLibrary::ToS(Current));
	if (!Was || Was->Section != T->Section) OpenSections().Add(FDIHelpLibrary::ToF(T->Section));
	if (bRemember && !Current.IsEmpty() && Current != Id) History.Push(Current);
	Current = Id;
	LastRead() = Id;
	RebuildBody();
	if (Query.IsEmpty()) RebuildLeft();   // the contents mark the topic you're on
	if (BodyScroll.IsValid()) BodyScroll->ScrollToStart();
}

void SDIHelpScreen::OnLink(const FSlateHyperlinkRun::FMetadata& Meta)
{
	if (const FString* Href = Meta.Find(TEXT("href"))) ShowTopic(*Href);
}

void SDIHelpScreen::RebuildLeft()
{
	if (!Left.IsValid()) return;
	Left->ClearChildren();
	const DeadIronHelp::Library& L = Library->Lib();
	if (!Query.IsEmpty())
	{
		const std::vector<Hit> Hits = L.Search(FDIHelpLibrary::ToS(Query));
		Left->AddSlot().AutoHeight().Padding(4.f, 2.f, 4.f, 8.f)
			[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Dim)
			 .Text(Hits.empty() ? FText::Format(LOCTEXT("None", "Nothing found for \"{0}\". Try fewer or other words."), FText::FromString(Query))
							   : FText::Format(LOCTEXT("Found", "{0} found"), FText::AsNumber((int32)Hits.size())))];
		for (const Hit& H : Hits)
		{
			const FString Id = FDIHelpLibrary::ToF(H.T->Id);
			Left->AddSlot().AutoHeight().Padding(0.f, 2.f)
				[PlainButton(
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(FDIHelpLibrary::ToF(H.T->Title))).Font(Font(15, true)).ColorAndOpacity(Id == Current ? Amber : Ink)]
					+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(FDIHelpLibrary::ToF(H.Snippet))).Font(Font(12)).ColorAndOpacity(Dim).AutoWrapText(true)],
					[this, Id]() { ShowTopic(Id); })];
		}
		return;
	}
	// Open all / Shut all, then each section's heading: a click opens it out or folds it away.
	Left->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[PlainButton(SNew(STextBlock).Text(LOCTEXT("OpenAll", "Open all")).Font(Font(12)).ColorAndOpacity(Link),
				[this]() { for (const ContentsSection& S : Library->Lib().Contents()) OpenSections().Add(FDIHelpLibrary::ToF(S.Name)); RebuildLeft(); })]
			+ SHorizontalBox::Slot().AutoWidth()
			[PlainButton(SNew(STextBlock).Text(LOCTEXT("ShutAll", "Shut all")).Font(Font(12)).ColorAndOpacity(Link),
				[this]() { OpenSections().Reset(); RebuildLeft(); })]
		];
	for (const ContentsSection& S : L.Contents())
	{
		const FString Name = FDIHelpLibrary::ToF(S.Name);
		const bool bOpen = OpenSections().Contains(Name);
		bool bHere = false;
		for (const Topic* T : S.Topics) bHere = bHere || FDIHelpLibrary::ToF(T->Id) == Current;
		Left->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
			[PlainButton(
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[SNew(SBox).MinDesiredWidth(14.f)[SNew(STextBlock).Text(FText::FromString(bOpen ? TEXT("-") : TEXT("+"))).Font(Font(13, true)).ColorAndOpacity(Amber)]]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[SNew(STextBlock).Text(FText::FromString(Name.ToUpper())).Font(Font(13, true)).ColorAndOpacity(bHere ? Amber : Ink)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
				[SNew(STextBlock).Text(FText::AsNumber((int32)S.Topics.size())).Font(Font(12)).ColorAndOpacity(Dim)],
				[this, Name]() {
					if (!OpenSections().Remove(Name)) OpenSections().Add(Name);
					RebuildLeft();
				})];
		if (!bOpen) continue;
		for (const Topic* T : S.Topics)
		{
			const FString Id = FDIHelpLibrary::ToF(T->Id);
			Left->AddSlot().AutoHeight().Padding(22.f, 0.f, 0.f, 0.f)
				[PlainButton(SNew(STextBlock).Text(FText::FromString(FDIHelpLibrary::ToF(T->Title))).Font(Font(15)).ColorAndOpacity(Id == Current ? Amber : Ink),
					[this, Id]() { ShowTopic(Id); })];
		}
	}
	if (!L.Problems().empty())
		Left->AddSlot().AutoHeight().Padding(4.f, 14.f, 4.f, 0.f)
			[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Dim).AutoWrapText(true)
			 .Text(FText::Format(LOCTEXT("Problems", "{0} problem(s) in the help's files: see the log (Help:)."), FText::AsNumber((int32)L.Problems().size())))];
}

void SDIHelpScreen::RebuildBody()
{
	if (!Body.IsValid()) return;
	Body->ClearChildren();
	Brushes.Reset();
	const Topic* T = Library->Lib().Find(FDIHelpLibrary::ToS(Current));
	if (!T) return;
	Body->AddSlot().AutoHeight()
		[SNew(STextBlock).Text(FText::FromString(FDIHelpLibrary::ToF(T->Section).ToUpper())).Font(Font(12, true)).ColorAndOpacity(Dim)];
	Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
		[SNew(STextBlock).Text(FText::FromString(FDIHelpLibrary::ToF(T->Title))).Font(Font(28, true)).ColorAndOpacity(Ink).AutoWrapText(true)];
	if (!T->Keys.empty())
	{
		TArray<FString> Keys;
		for (const std::string& K : T->Keys) Keys.Add(TEXT("<key>") + FDIHelpLibrary::ToF(K) + TEXT("</>"));
		Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[Rich(TEXT("Keys here: ") + FString::Join(Keys, TEXT("   ")), TEXT("Caption"))];
	}

	for (const Block& B : T->Blocks)
	{
		const FString R = FDIHelpLibrary::ToF(B.Rich);
		switch (B.Kind)
		{
		case EBlock::Heading:
			Body->AddSlot().AutoHeight().Padding(0.f, 14.f, 0.f, 4.f)[Rich(R, TEXT("Head"))];
			break;
		case EBlock::Paragraph:
			Body->AddSlot().AutoHeight().Padding(0.f, 4.f)[Rich(R)];
			break;
		case EBlock::Bullet:
			Body->AddSlot().AutoHeight().Padding(10.f, 2.f, 0.f, 2.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)[SNew(SBox).MinDesiredWidth(B.Number.empty() ? 0.f : 22.f)[SNew(STextBlock).Text(FText::FromString(B.Number.empty() ? FString(TEXT("\u2022")) : FDIHelpLibrary::ToF(B.Number))).Font(Font(15, !B.Number.empty())).ColorAndOpacity(Amber)]]
					+ SHorizontalBox::Slot().FillWidth(1.f)[Rich(R)]
				];
			break;
		case EBlock::Tip:
			Body->AddSlot().AutoHeight().Padding(0.f, 8.f)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(TipBack)
					.Padding(FMargin(14.f, 10.f))
					[Rich(R)]
				];
			break;
		case EBlock::Table:
		{
			TSharedRef<SGridPanel> Grid = SNew(SGridPanel).FillColumn(1, 1.f);
			for (int32 Row = 0; Row < (int32)B.Rows.size(); ++Row)
				for (int32 Col = 0; Col < (int32)B.Rows[Row].size(); ++Col)
					Grid->AddSlot(Col, Row).Padding(FMargin(0.f, 3.f, 18.f, 3.f))
						[Rich(FDIHelpLibrary::ToF(B.Rows[Row][Col]), Row == 0 ? TEXT("CellHead") : TEXT("Cell"))];
			Body->AddSlot().AutoHeight().Padding(0.f, 6.f)[Grid];
			break;
		}
		case EBlock::Picture:
		{
			const FString Shot = FDIHelpLibrary::ToF(B.Shot);
			UTexture2D* Tex = PictureFor(Shot);
			const float W = 760.f;
			TSharedRef<SWidget> Pic = SNullWidget::NullWidget;
			if (Tex && Tex->GetSizeX() > 0)
			{
				const float H = W * Tex->GetSizeY() / Tex->GetSizeX();
				TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
				Brush->SetResourceObject(Tex);
				Brush->ImageSize = FVector2D(W, H);
				Brushes.Add(Brush);
				Pic = SNew(SBox).WidthOverride(W).HeightOverride(H)[SNew(SImage).Image(Brush.Get())];
			}
			else
			{
				// No picture yet (taken on the PC by Tools/help/help_shots.ps1): the frame keeps its place.
				Pic = SNew(SBox).WidthOverride(W).HeightOverride(W * 9.f / 16.f)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(Side)
						.HAlign(HAlign_Center).VAlign(VAlign_Center)
						[SNew(STextBlock).Text(LOCTEXT("ToCome", "(picture to come)")).Font(Font(14)).ColorAndOpacity(Dim)]
					];
			}
			Body->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 10.f, 0.f, 2.f)[Pic];
			if (!R.IsEmpty()) Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[SNew(SBox).WidthOverride(W)[Rich(R, TEXT("Caption"))]];
			break;
		}
		}
	}

	// See also: the topics this one links to are in its text; add its neighbours in the contents.
	for (const ContentsSection& S : Library->Lib().Contents())
	{
		if (S.Name != T->Section || S.Topics.size() < 2) continue;
		TArray<FString> Others;
		for (const Topic* O : S.Topics)
			if (O != T) Others.Add(FString::Printf(TEXT("<a id=\"topic\" href=\"%s\">%s</>"), *FDIHelpLibrary::ToF(O->Id), *FDIHelpLibrary::ToF(O->Title)));
		Body->AddSlot().AutoHeight().Padding(0.f, 22.f, 0.f, 0.f)[Rich(TEXT("<b>Also in ") + FDIHelpLibrary::ToF(S.Name) + TEXT(":</>  ") + FString::Join(Others, TEXT("  \u00b7  ")))];
	}
}

FReply SDIHelpScreen::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey K = InKeyEvent.GetKey();
	if (K == FDIKeys::Get(EDIKey::Help, 0) || K == FDIKeys::Get(EDIKey::Help, 1) || K == EKeys::Escape || K == EKeys::Gamepad_Special_Right || K == EKeys::Gamepad_FaceButton_Right)
	{
		Close();
		return FReply::Handled();
	}
	// (The search box takes Backspace itself while it has the keyboard.)
	if (K == EKeys::BackSpace || (K == EKeys::Left && InKeyEvent.IsAltDown()))
	{
		Back();
		return FReply::Handled();
	}
	return FReply::Handled();   // nothing reaches the game while help is up
}

#undef LOCTEXT_NAMESPACE
