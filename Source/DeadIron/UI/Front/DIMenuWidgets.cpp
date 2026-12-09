// The menus' widgets (DIMenuWidgets.h, Docs/Menus.md "The look").
#include "UI/Front/DIMenuWidgets.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/ScaleBox.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Containers/Ticker.h"
#include "Game/DIKeys.h"
#include "Net/DINetVersion.h"
#include "Net/DISession.h"
#include "UI/DIInputDevice.h"
#include "UI/DIMenus.h"
#include "UI/Front/DIStyle.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/SNullWidget.h"

using EKind = SDIFrontMenu::FRow::EKind;
using EPage = SDIFrontMenu::EPage;

namespace DIMenuLook
{
// Sizes at 1080p (Unreal's DPI scale takes them to the screen).
constexpr int32 TitleSize = 76;
constexpr int32 LabelSize = 24;
constexpr int32 ValueSize = 24;
constexpr int32 HeadingSize = 19;
constexpr int32 HintSize = 17;
constexpr int32 KeysSize = 17;
constexpr float RowHeight = 46.f;
constexpr float TapeHeight = 38.f;
constexpr float HintHeight = 92.f;   // fixed: the menu never moves on hover

FSlateBrush Rounded(const FLinearColor& C, float Radius, const FLinearColor& Outline = FLinearColor::Transparent, float OutlineWidth = 0.f)
{
	return FSlateRoundedBoxBrush(C, Radius, Outline, OutlineWidth);
}

FSlateBrush NoDraw()
{
	FSlateBrush B;
	B.DrawAs = ESlateBrushDrawType::NoDrawType;
	return B;
}

void Words(UTextBlock* T, EDIFace Face, int32 Size, const FLinearColor& C, float Spacing = 0.f)
{
	T->SetFont(FDIStyle::Info(Face, Size, Spacing));
	T->SetColorAndOpacity(FSlateColor(C));
}

// The embossed tape's raised letters: a light edge above, a shadow below.
void Embossed(UTextBlock* T)
{
	T->SetShadowOffset(FVector2D(0.f, 1.5f));
	T->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f));
}

// Painted letters on the plate: a faint dark halo so they read over the rust runs.
void Painted(UTextBlock* T)
{
	T->SetShadowOffset(FVector2D(1.f, 1.f));
	T->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.6f));
}

// A click's work, done on the next tick rather than inside the button's own click (0.13.0 playtest crash:
// "crash when I changed weather"). A step can change the page's shape (the Season row to winter), and the
// menu then makes its rows again: done inside the click, that freed the very button and row whose click
// was still running in Slate, and the game crashed. On the next tick nothing of the old row is in use.
void Later(TWeakPtr<SDIFrontMenu> M, TFunction<void(SDIFrontMenu&)> Work)
{
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([M, Work = MoveTemp(Work)](float) {
		if (TSharedPtr<SDIFrontMenu> P = M.Pin()) Work(*P);
		return false;
	}));
}

FButtonStyle PlainButton(const FLinearColor& Hover)
{
	FButtonStyle S;
	S.SetNormal(NoDraw());
	S.SetHovered(Rounded(Hover, 3.f));
	S.SetPressed(Rounded(Hover * 1.3f, 3.f));
	S.SetDisabled(NoDraw());
	S.SetNormalPadding(FMargin(0.f));
	S.SetPressedPadding(FMargin(0.f));
	return S;
}
} // namespace DIMenuLook

using namespace DIMenuLook;

// ---- UDISlateHost ----

TSharedRef<SWidget> UDISlateHost::RebuildWidget()
{
	return Content.IsValid() ? Content.ToSharedRef() : SNullWidget::NullWidget;
}

void UDISlateHost::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
}

// ---- UDIRowButtonStyle ----

UDIRowButtonStyle::UDIRowButtonStyle()
{
	// The tape inside is the row's look; the button itself draws nothing and adds no padding.
	bSingleMaterial = false;
	for (FSlateBrush* B : {&NormalBase, &NormalHovered, &NormalPressed, &SelectedBase, &SelectedHovered, &SelectedPressed, &Disabled})
		*B = NoDraw();
	ButtonPadding = FMargin(0.f);
	CustomPadding = FMargin(0.f);
	MinWidth = 0;
	MinHeight = 0;
}

// ---- UDIMenuRow ----

UDIMenuRow::UDIMenuRow()
{
	Style = UDIRowButtonStyle::StaticClass();
	// The menu keeps the keyboard and pad focus (its own Up / Down / Enter); the rows only take the mouse.
	SetIsFocusable(false);
}

UDIMenuHook* UDIMenuRow::Hook()
{
	UDIMenuHook* H = NewObject<UDIMenuHook>(this);
	Hooks.Add(H);
	return H;
}

bool UDIMenuRow::Initialize()
{
	// (Made in code: the row's own tree before CommonUI wraps it in its button.)
	if (!WidgetTree) WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	if (!WidgetTree->RootWidget)
	{
		USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		Box->SetHeightOverride(RowHeight);
		UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		Box->SetContent(Line);

		TapeBox = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		TapeBox->SetBrush(Rounded(FDIStyle::Tape, 3.f, FLinearColor(1.f, 1.f, 1.f, 0.06f), 1.f));
		TapeBox->SetPadding(FMargin(14.f, 1.f, 16.f, 0.f));
		TapeBox->SetVerticalAlignment(VAlign_Center);
		Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Words(Label, EDIFace::Label, LabelSize, FDIStyle::Emboss, 60.f);
		Embossed(Label);
		TapeBox->SetContent(Label);
		USizeBox* TapeSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		TapeSize->SetHeightOverride(TapeHeight);
		TapeSize->SetContent(TapeBox);
		if (UHorizontalBoxSlot* S = Line->AddChildToHorizontalBox(TapeSize)) S->SetVerticalAlignment(VAlign_Center);

		if (UHorizontalBoxSlot* S = Line->AddChildToHorizontalBox(WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass())))
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

		Right = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		if (UHorizontalBoxSlot* S = Line->AddChildToHorizontalBox(Right))
		{
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(16.f, 0.f, 6.f, 0.f));
		}
		WidgetTree->RootWidget = Box;
	}
	return Super::Initialize();
}

UWidget* UDIMenuRow::SmallButton(const FString& Text, TFunction<void()> Click, UBorder** OutBox, UTextBlock** OutText)
{
	UButton* B = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
	B->SetStyle(PlainButton(FLinearColor(1.f, 1.f, 1.f, 0.10f)));
	UBorder* Box = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	Box->SetBrush(NoDraw());
	Box->SetPadding(FMargin(8.f, 2.f));
	Box->SetHorizontalAlignment(HAlign_Center);
	Box->SetVerticalAlignment(VAlign_Center);
	UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Words(T, EDIFace::Heading, ValueSize, FDIStyle::Paint);
	Painted(T);
	T->SetText(FText::FromString(Text));
	Box->SetContent(T);
	B->SetContent(Box);
	UDIMenuHook* H = Hook();
	TWeakPtr<SDIFrontMenu> M = Menu;
	H->Click = [M, Click = MoveTemp(Click)]() {
		Later(M, [Click](SDIFrontMenu& P) {
			if (Click) Click();
			// (The menu keeps the keys: a clicked button never holds the focus.)
			P.TakeFocusBack();
		});
	};
	B->OnClicked.AddDynamic(H, &UDIMenuHook::OnClick);
	if (OutBox) *OutBox = Box;
	if (OutText) *OutText = T;
	return B;
}

UWidget* UDIMenuRow::Arrow(const TCHAR* Glyph, int32 Dir, int32 Cell)
{
	TWeakPtr<SDIFrontMenu> M = Menu;
	const int32 I = Index;
	return SmallButton(Glyph, [M, I, Dir, Cell]() {
		TSharedPtr<SDIFrontMenu> P = M.Pin();
		if (!P || !P->Rows.IsValidIndex(I) || P->Rows[I].bDisabled) return;
		P->Selected = I;
		if (Cell >= 0 && P->Rows[I].Cells.IsValidIndex(Cell) && P->Rows[I].Cells[Cell].Step)
		{
			// (A copy: the step remakes the rows, and with them the cell's own function.)
			const TFunction<void(int32)> Step = P->Rows[I].Cells[Cell].Step;
			Step(Dir);
			P->Refresh();
			P->Sound(EDIMenuSound::Step);
		}
		else P->StepRow(I, Dir);
	});
}

void UDIMenuRow::Setup(TWeakPtr<SDIFrontMenu> InMenu, int32 InIndex)
{
	Menu = InMenu;
	Index = InIndex;
	TSharedPtr<SDIFrontMenu> M = Menu.Pin();
	if (!M || !M->Rows.IsValidIndex(Index)) return;
	const SDIFrontMenu::FRow& R = M->Rows[Index];
	Label->SetText(FText::FromString(R.Label.ToUpper()));
	Right->ClearChildren();
	auto Add = [this](UWidget* W, float PadRight = 0.f) {
		if (UHorizontalBoxSlot* S = Right->AddChildToHorizontalBox(W))
		{
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(0.f, 0.f, PadRight, 0.f));
		}
	};
	auto NewText = [this](EDIFace Face, int32 Size, const FLinearColor& C) {
		UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Words(T, Face, Size, C);
		Painted(T);
		return T;
	};
	// A fixed width; words too long for it are scaled down to fit (never up), so a long value such as
	// "24 hours (real time)" stays inside its box instead of running out of it (0.13.0 playtest: "font size
	// is too large for some menu settings, like day length"). The width never changes on hover.
	auto Fixed = [this](UWidget* In, float W, bool bFit = true) {
		USizeBox* B = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		B->SetWidthOverride(W);
		if (bFit && Cast<UTextBlock>(In))
		{
			UScaleBox* Fit = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass());
			Fit->SetStretch(EStretch::ScaleToFit);
			Fit->SetStretchDirection(EStretchDirection::DownOnly);
			Fit->SetContent(In);
			B->SetContent(Fit);
		}
		else B->SetContent(In);
		return B;
	};
	TWeakPtr<SDIFrontMenu> WM = Menu;
	const int32 I = Index;

	switch (R.Kind)
	{
	case EKind::Action:
		SideText = NewText(EDIFace::Value, ValueSize - 4, FDIStyle::PaintDim);
		Add(SideText);
		break;
	case EKind::Choice:
		Add(Arrow(TEXT("<"), -1, -1), 4.f);
		ValueText = NewText(EDIFace::Value, ValueSize, FDIStyle::Paint);
		ValueText->SetJustification(ETextJustify::Center);
		Add(Fixed(ValueText, 250.f), 4.f);
		Add(Arrow(TEXT(">"), 1, -1));
		break;
	case EKind::Toggle:
	{
		// A panel lamp: lit amber when it's on.
		Lamp = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		USizeBox* LampSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		LampSize->SetWidthOverride(18.f);
		LampSize->SetHeightOverride(18.f);
		LampSize->SetContent(Lamp);
		Add(LampSize, 12.f);
		ValueText = NewText(EDIFace::Value, ValueSize, FDIStyle::Paint);
		Add(Fixed(ValueText, 80.f));
		break;
	}
	case EKind::Slider:
	{
		Slider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass());
		FSliderStyle SS;
		SS.SetNormalBarImage(Rounded(FLinearColor(0.f, 0.f, 0.f, 0.55f), 2.f));
		SS.SetHoveredBarImage(Rounded(FLinearColor(0.f, 0.f, 0.f, 0.65f), 2.f));
		SS.SetDisabledBarImage(Rounded(FLinearColor(0.f, 0.f, 0.f, 0.3f), 2.f));
		// (Every thumb brush needs its size: a rounded box brush made without one is 0 x 0, so the knob
		// vanished as soon as the mouse was on it or dragging it, 0.13.0 playtest.)
		auto ThumbOf = [](const FLinearColor& C) {
			FSlateBrush B = Rounded(C, 2.f, FLinearColor(0.f, 0.f, 0.f, 0.6f), 1.f);
			B.ImageSize = FVector2D(12.f, 26.f);
			return B;
		};
		SS.SetNormalThumbImage(ThumbOf(FDIStyle::Paint));
		SS.SetHoveredThumbImage(ThumbOf(FLinearColor(1.f, 0.85f, 0.55f)));
		SS.SetDisabledThumbImage(ThumbOf(FDIStyle::PaintDim));
		SS.BarThickness = 5.f;
		Slider->SetWidgetStyle(SS);
		Slider->SetSliderBarColor(FDIStyle::Yellow);
		Slider->SetSliderHandleColor(FLinearColor::White);
		UDIMenuHook* H = Hook();
		H->Value = [WM, I](float F) {
			TSharedPtr<SDIFrontMenu> P = WM.Pin();
			if (!P || !P->Rows.IsValidIndex(I) || !P->Rows[I].SetFrac || P->Rows[I].bDisabled) return;
			P->Selected = I;
			P->Rows[I].SetFrac(F);
			P->Rows = P->BuildRows();   // the words follow the drag; saved when it's let go
		};
		H->CaptureEnd = [WM]() {
			Later(WM, [](SDIFrontMenu& P) {
				P.Changed();
				P.Sound(EDIMenuSound::Step);
				P.TakeFocusBack();
			});
		};
		Slider->OnValueChanged.AddDynamic(H, &UDIMenuHook::OnValue);
		Slider->OnMouseCaptureEnd.AddDynamic(H, &UDIMenuHook::OnCaptureEnd);
		Add(Fixed(Slider, 240.f), 14.f);
		ValueText = NewText(EDIFace::Value, ValueSize - 2, FDIStyle::Paint);
		ValueText->SetJustification(ETextJustify::Right);
		Add(Fixed(ValueText, 190.f));
		break;
	}
	case EKind::Keys:
		for (int32 CapAt = 0; CapAt < R.Caps.Num(); ++CapAt)
		{
			UBorder* Box = nullptr;
			UTextBlock* T = nullptr;
			UWidget* B = SmallButton(FString(), [WM, I, CapAt]() {
				TSharedPtr<SDIFrontMenu> P = WM.Pin();
				if (!P) return;
				P->Selected = I;
				P->KeySlot = CapAt;
				P->ChooseRow(I);
			}, &Box, &T);
			// A key cap: pale grey plastic with dark letters.
			Box->SetBrush(Rounded(FLinearColor(0.55f, 0.53f, 0.48f), 4.f, FLinearColor(0.f, 0.f, 0.f, 0.7f), 1.f));
			Box->SetPadding(FMargin(8.f, 1.f));
			Words(T, EDIFace::Label, ValueSize - 6, FDIStyle::Ink);
			T->SetShadowOffset(FVector2D::ZeroVector);
			Caps.Add(Box);
			CapTexts.Add(T);
			Add(Fixed(B, 118.f), 6.f);
		}
		WarnText = NewText(EDIFace::Value, ValueSize - 8, FDIStyle::Warn);
		WarnText->SetAutoWrapText(true);
		Add(Fixed(WarnText, 150.f, false));   // (it wraps)
		break;
	case EKind::Text:
	{
		// Typed on a strip of the manila card (Slate's own text box inside: it takes the typing, then the
		// menu has the keys back).
		UBorder* Strip = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Strip->SetBrush(FDIStyle::Brush(EDISurface::Paper, FLinearColor(1.f, 0.97f, 0.9f)));
		Strip->SetPadding(FMargin(10.f, 4.f));
		UDISlateHost* Host = WidgetTree->ConstructWidget<UDISlateHost>(UDISlateHost::StaticClass());
		FString* Ptr = R.Text;
		const int32 Max = R.MaxLen;
		Host->Content = SNew(SEditableText)
			.Font(FDIStyle::Info(EDIFace::TypeBold, ValueSize - 4))
			.ColorAndOpacity(FSlateColor(FDIStyle::Ink))
			.Text_Lambda([Ptr]() { return FText::FromString(Ptr ? *Ptr : FString()); })
			.OnTextChanged_Lambda([WM, Ptr, Max](const FText& T) {
				TSharedPtr<SDIFrontMenu> P = WM.Pin();
				if (!P || !Ptr) return;
				*Ptr = T.ToString().Left(Max);
				P->Rows = P->BuildRows();   // (the Join row's words follow; no new widgets while typing)
			})
			.OnTextCommitted_Lambda([WM, I](const FText&, ETextCommit::Type How) {
				TSharedPtr<SDIFrontMenu> P = WM.Pin();
				if (P && P->Rows.IsValidIndex(I) && P->Rows[I].Commit && How != ETextCommit::OnCleared) P->Rows[I].Commit();
			});
		Strip->SetContent(Host);
		Add(Fixed(Strip, 440.f));
		break;
	}
	case EKind::Date:
		for (int32 Cell = 0; Cell < R.Cells.Num(); ++Cell)
		{
			Add(Arrow(TEXT("<"), -1, Cell));
			UTextBlock* T = NewText(EDIFace::Value, ValueSize, FDIStyle::Paint);
			T->SetJustification(ETextJustify::Center);
			CellTexts.Add(T);
			Add(Fixed(T, Cell == 1 ? 110.f : 56.f));
			Add(Arrow(TEXT(">"), 1, Cell), 8.f);
		}
		Add(SmallButton(TEXT("RESET"), [WM, I]() {
			TSharedPtr<SDIFrontMenu> P = WM.Pin();
			if (!P) return;
			P->Selected = I;
			P->ChooseRow(I);
		}));
		break;
	default: break;
	}
}

void UDIMenuRow::Show(float Fade)
{
	TSharedPtr<SDIFrontMenu> M = Menu.Pin();
	if (!M || !M->Rows.IsValidIndex(Index)) return;
	const SDIFrontMenu::FRow& R = M->Rows[Index];
	const bool bPicked = M->Selected == Index && R.Works();
	const bool bOff = R.bDisabled || (R.Kind == EKind::Action && !R.Works());
	TapeBox->SetBrushColor(bOff ? FDIStyle::TapeOff : bPicked ? FDIStyle::TapeOn : FDIStyle::Tape);
	Label->SetColorAndOpacity(FSlateColor(bOff ? FDIStyle::PaintDim * 0.8f : FDIStyle::Emboss));
	if (bShownEnabled != !R.bDisabled)
	{
		bShownEnabled = !R.bDisabled;
		SetIsInteractionEnabled(bShownEnabled);
	}
	SetRenderOpacity(Fade);
	const FLinearColor ValueColour = bOff ? FDIStyle::PaintDim : FDIStyle::Paint;
	if (ValueText)
	{
		ValueText->SetText(FText::FromString(R.Value));
		ValueText->SetColorAndOpacity(FSlateColor(ValueColour));
	}
	if (SideText) SideText->SetText(FText::FromString(R.Side));
	if (WarnText) WarnText->SetText(FText::FromString(R.Warning));
	if (Lamp)
		Lamp->SetBrush(R.bOn ? Rounded(FLinearColor(1.0f, 0.55f, 0.08f), 9.f, FLinearColor(1.f, 0.85f, 0.5f, 0.9f), 2.f)
							 : Rounded(FLinearColor(0.06f, 0.04f, 0.02f), 9.f, FLinearColor(0.f, 0.f, 0.f, 0.8f), 2.f));
	if (Slider && !FSlateApplication::Get().HasAnyMouseCaptor()) Slider->SetValue(R.Frac);
	if (Slider) Slider->SetIsEnabled(!R.bDisabled);
	for (int32 C = 0; C < CellTexts.Num(); ++C)
		if (R.Cells.IsValidIndex(C))
		{
			CellTexts[C]->SetText(FText::FromString(R.Cells[C].Text));
			CellTexts[C]->SetColorAndOpacity(FSlateColor(ValueColour));
		}
	for (int32 C = 0; C < Caps.Num(); ++C)
	{
		CapTexts[C]->SetText(FText::FromString(R.Caps.IsValidIndex(C) ? R.Caps[C] : FString()));
		const bool bOn = bPicked && M->KeySlot == C;
		const bool bWaiting = M->ListenAction == Index && M->ListenSlot == C;
		Caps[C]->SetBrushColor(bWaiting ? FLinearColor(1.f, 0.55f, 0.1f) : bOn ? FLinearColor(0.95f, 0.88f, 0.70f) : FLinearColor::White);
	}
}

void UDIMenuRow::NativeOnClicked()
{
	Super::NativeOnClicked();
	// (On the next tick: see Later.)
	const int32 I = Index;
	Later(Menu, [I](SDIFrontMenu& M) {
		if (!M.Rows.IsValidIndex(I) || M.ListenAction >= 0) return;
		const EKind K = M.Rows[I].Kind;
		M.Selected = I;
		// The tape itself: an action is done, a toggle thrown, a choice stepped on; the rest have their own controls.
		if (K == EKind::Action || K == EKind::Toggle) M.ChooseRow(I);
		else if (K == EKind::Choice) M.StepRow(I, 1);
		M.TakeFocusBack();
	});
}

void UDIMenuRow::NativeOnHovered()
{
	Super::NativeOnHovered();
	TSharedPtr<SDIFrontMenu> M = Menu.Pin();
	if (!M || !M->Rows.IsValidIndex(Index) || !M->Rows[Index].Works() || M->ListenAction >= 0 || M->Selected == Index) return;
	M->Selected = Index;
	M->Sound(EDIMenuSound::Move);
}

// ---- UDIMenuView ----

bool UDIMenuView::Initialize()
{
	if (!WidgetTree) WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	if (!WidgetTree->RootWidget)
	{
		auto Text = [this](EDIFace Face, int32 Size, const FLinearColor& C) {
			UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
			Words(T, Face, Size, C);
			return T;
		};
		UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());

		// The world behind darkened toward the left, where the plate hangs, so its paint reads.
		UImage* Shade = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		{
			UTexture2D* G = UTexture2D::CreateTransient(256, 1, PF_B8G8R8A8);
			if (G)
			{
				uint8* P = static_cast<uint8*>(G->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE));
				for (int32 X = 0; X < 256; ++X)
				{
					const float A = FMath::Clamp(0.72f - 0.72f * FMath::SmoothStep(0.15f, 0.85f, X / 255.f), 0.f, 1.f);
					P[X * 4 + 0] = 6; P[X * 4 + 1] = 8; P[X * 4 + 2] = 6; P[X * 4 + 3] = uint8(A * 255.f);
				}
				G->GetPlatformData()->Mips[0].BulkData.Unlock();
				G->SRGB = false;
				G->UpdateResource();
				Shade->SetBrushFromTexture(G);
			}
			else Shade->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.35f));
		}
		if (UOverlaySlot* S = Root->AddChildToOverlay(Shade))
		{
			S->SetHorizontalAlignment(HAlign_Fill);
			S->SetVerticalAlignment(VAlign_Fill);
		}

		UHorizontalBox* Main = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		if (UOverlaySlot* S = Root->AddChildToOverlay(Main))
		{
			S->SetHorizontalAlignment(HAlign_Fill);
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(90.f, 30.f));
		}

		// --- the plate ---
		UVerticalBox* Left = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		if (UHorizontalBoxSlot* S = Main->AddChildToHorizontalBox(Left)) S->SetVerticalAlignment(VAlign_Center);

		PanelSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		PanelSize->SetWidthOverride(SDIFrontMenu::PanelWidth + 2.f * 40.f);
		Left->AddChildToVerticalBox(PanelSize);
		UOverlay* PlateStack = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
		PanelSize->SetContent(PlateStack);
		UBorder* Plate = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Plate->SetBrush(FDIStyle::Brush(EDISurface::Plate, FLinearColor(0.55f, 0.58f, 0.52f)));
		Plate->SetPadding(FMargin(40.f, 30.f, 40.f, 34.f));
		if (UOverlaySlot* S = PlateStack->AddChildToOverlay(Plate))
		{
			S->SetHorizontalAlignment(HAlign_Fill);
			S->SetVerticalAlignment(VAlign_Fill);
		}
		// Its rolled edge and four screw heads.
		UBorder* Edge = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Edge->SetBrush(Rounded(FLinearColor::Transparent, 2.f, FLinearColor(0.f, 0.f, 0.f, 0.75f), 5.f));
		Edge->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UOverlaySlot* S = PlateStack->AddChildToOverlay(Edge))
		{
			S->SetHorizontalAlignment(HAlign_Fill);
			S->SetVerticalAlignment(VAlign_Fill);
		}
		for (int32 C = 0; C < 4; ++C)
		{
			UBorder* Screw = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
			Screw->SetBrush(Rounded(FLinearColor(0.34f, 0.33f, 0.29f), 8.f, FLinearColor(0.f, 0.f, 0.f, 0.8f), 2.f));
			Screw->SetVisibility(ESlateVisibility::HitTestInvisible);
			Screw->SetHorizontalAlignment(HAlign_Center);
			Screw->SetVerticalAlignment(VAlign_Center);
			// (the slot across its head)
			UBorder* Cut = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
			Cut->SetBrush(Rounded(FLinearColor(0.05f, 0.05f, 0.04f), 1.f));
			USizeBox* CutSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			CutSize->SetWidthOverride(11.f);
			CutSize->SetHeightOverride(3.f);
			CutSize->SetContent(Cut);
			CutSize->SetRenderTransformAngle(25.f + 50.f * C);
			Screw->SetContent(CutSize);
			USizeBox* ScrewSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			ScrewSize->SetWidthOverride(16.f);
			ScrewSize->SetHeightOverride(16.f);
			ScrewSize->SetContent(Screw);
			if (UOverlaySlot* S = PlateStack->AddChildToOverlay(ScrewSize))
			{
				S->SetHorizontalAlignment(C % 2 ? HAlign_Right : HAlign_Left);
				S->SetVerticalAlignment(C / 2 ? VAlign_Bottom : VAlign_Top);
				S->SetPadding(FMargin(12.f));
			}
		}

		UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Plate->SetContent(Col);
		Title = Text(EDIFace::Stencil, TitleSize, FDIStyle::Paint);
		Painted(Title);
		Col->AddChildToVerticalBox(Title);
		SubTitle = Text(EDIFace::Value, 18, FDIStyle::PaintDim);
		SubTitle->SetFont(FDIStyle::Info(EDIFace::Value, 18, 80.f));
		Painted(SubTitle);
		if (UVerticalBoxSlot* S = Col->AddChildToVerticalBox(SubTitle)) S->SetPadding(FMargin(3.f, 0.f, 0.f, 10.f));
		UImage* Rule = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		Rule->SetBrush(Rounded(FDIStyle::Yellow, 1.f));
		Rule->SetDesiredSizeOverride(FVector2D(SDIFrontMenu::PanelWidth, 3.f));
		if (UVerticalBoxSlot* S = Col->AddChildToVerticalBox(Rule)) S->SetPadding(FMargin(0.f, 0.f, 0.f, 14.f));

		USizeBox* ListSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		ListSize->SetMaxDesiredHeight(620.f);
		ListSize->SetWidthOverride(SDIFrontMenu::PanelWidth);
		Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
		Scroll->SetScrollBarVisibility(ESlateVisibility::Visible);
		List = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Scroll->AddChild(List);
		ListSize->SetContent(Scroll);
		Col->AddChildToVerticalBox(ListSize);
		Notes = Text(EDIFace::TypeBold, HintSize, FDIStyle::Warn);
		Notes->SetAutoWrapText(true);
		Painted(Notes);
		if (UVerticalBoxSlot* S = Col->AddChildToVerticalBox(Notes)) S->SetPadding(FMargin(2.f, 10.f, 0.f, 0.f));

		// --- the manila card with the hint, typed: a fixed size, so a long hint never moves the menu ---
		USizeBox* CardSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		CardSize->SetWidthOverride(SDIFrontMenu::PanelWidth + 2.f * 40.f - 40.f);
		CardSize->SetHeightOverride(HintHeight);
		CardSize->SetRenderTransformAngle(-0.6f);
		UBorder* Card = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Card->SetBrush(FDIStyle::Brush(EDISurface::Paper, FLinearColor(1.05f, 1.02f, 0.95f)));
		Card->SetPadding(FMargin(22.f, 14.f, 22.f, 10.f));
		Card->SetClipping(EWidgetClipping::ClipToBounds);
		Hint = Text(EDIFace::Type, HintSize, FDIStyle::Ink);
		Hint->SetAutoWrapText(true);
		Card->SetContent(Hint);
		CardSize->SetContent(Card);
		if (UVerticalBoxSlot* S = Left->AddChildToVerticalBox(CardSize)) S->SetPadding(FMargin(20.f, -8.f, 0.f, 0.f));

		Keys = Text(EDIFace::Label, KeysSize, FDIStyle::Paint);
		Keys->SetFont(FDIStyle::Info(EDIFace::Label, KeysSize, 40.f));
		Painted(Keys);
		if (UVerticalBoxSlot* S = Left->AddChildToVerticalBox(Keys)) S->SetPadding(FMargin(24.f, 12.f, 0.f, 0.f));

		// --- Make a Map's map, beside the plate ---
		PickerHost = WidgetTree->ConstructWidget<UDISlateHost>(UDISlateHost::StaticClass());
		USizeBox* PickerSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		PickerSize->SetHeightOverride(760.f);
		PickerSize->SetContent(PickerHost);
		if (UHorizontalBoxSlot* S = Main->AddChildToHorizontalBox(PickerSize))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(24.f, 0.f, 0.f, 0.f));
		}
		WidgetTree->RootWidget = Root;
	}
	return Super::Initialize();
}

void UDIMenuView::Setup(TWeakPtr<SDIFrontMenu> InMenu, TSharedRef<SWidget> Picker)
{
	Menu = InMenu;
	PickerHost->Content = Picker;
}

TArray<TSharedPtr<SWidget>> UDIMenuView::Remake()
{
	TArray<TSharedPtr<SWidget>> Out;
	TSharedPtr<SDIFrontMenu> M = Menu.Pin();
	List->ClearChildren();
	RowWidgets.Reset();
	NoteTexts.Reset();
	NoteRows.Reset();
	SinceRemade = 0.f;
	if (!M) return Out;
	for (int32 I = 0; I < M->Rows.Num(); ++I)
	{
		const SDIFrontMenu::FRow& R = M->Rows[I];
		UWidget* W = nullptr;
		FMargin Pad(0.f, 1.f);
		switch (R.Kind)
		{
		case EKind::Heading:
		{
			UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
			Words(T, EDIFace::Heading, HeadingSize, FDIStyle::Yellow, 120.f);
			Painted(T);
			T->SetText(FText::FromString(R.Label.ToUpper()));
			W = T;
			Pad = FMargin(2.f, 14.f, 0.f, 4.f);
			break;
		}
		case EKind::Note:
		{
			UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
			Words(T, EDIFace::Type, HintSize, FDIStyle::Paint);
			Painted(T);
			T->SetAutoWrapText(true);
			T->SetText(FText::FromString(R.Label));
			NoteTexts.Add(T);
			NoteRows.Add(I);
			W = T;
			Pad = FMargin(2.f, 4.f);
			break;
		}
		case EKind::Bake:
		{
			UDISlateHost* H = WidgetTree->ConstructWidget<UDISlateHost>(UDISlateHost::StaticClass());
			H->Content = M->MakeBakeBars();
			W = H;
			break;
		}
		default:
		{
			UDIMenuRow* Row = CreateWidget<UDIMenuRow>(this, UDIMenuRow::StaticClass());
			Row->Setup(Menu, I);
			Row->Show(0.f);
			W = Row;
			break;
		}
		}
		if (UVerticalBoxSlot* S = List->AddChildToVerticalBox(W)) S->SetPadding(Pad);
		RowWidgets.Add(W);
		Out.Add(W->TakeWidget());
	}
	return Out;
}

void UDIMenuView::ScrollTo(int32 Row)
{
	if (RowWidgets.IsValidIndex(Row) && RowWidgets[Row]) Scroll->ScrollWidgetIntoView(RowWidgets[Row], true, EDescendantScrollDestination::IntoView);
}

void UDIMenuView::ScrollToStart() { Scroll->ScrollToStart(); }

TSharedPtr<SWidget> UDIMenuView::PanelSlate() const { return PanelSize ? PanelSize->GetCachedWidget() : nullptr; }

void UDIMenuView::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	TSharedPtr<SDIFrontMenu> M = Menu.Pin();
	if (!M) return;
	SinceRemade += InDeltaTime;
	const bool bTop = M->Page == EPage::Main || M->Page == EPage::Pause;
	Title->SetText(FText::FromString(bTop ? FString(TEXT("DEAD IRON")) : M->PageTitle().ToUpper()));
	SubTitle->SetText(FText::FromString((bTop ? DINetVersion::BuildName() : FString(TEXT("DEAD IRON"))).ToUpper()));
	Hint->SetText(FText::FromString(M->HintNow()));
	Notes->SetText(FText::FromString(M->NotesNow()));
	PickerHost->SetVisibility(M->Page == EPage::PickPlace ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);

	// The keys along the bottom, in the controls touched last (a pad's buttons or the keyboard's keys).
	const FString Help = FDIKeys::Text(EDIKey::Help);
	const TCHAR* BackWord = bTop ? (M->bTitle ? nullptr : TEXT("RESUME")) : TEXT("BACK");
	FString K;
	if (FDIInputDevice::IsPad())
		K = FString::Printf(TEXT("D-PAD  PICK  ·  LEFT / RIGHT  CHANGE  ·  %s  CHOOSE%s"), (FDIInputDevice::Current() == DeadIronPrompts::EDevice::PlayStation) ? TEXT("CROSS") : TEXT("A"),
			BackWord ? *FString::Printf(TEXT("  ·  %s  %s"), (FDIInputDevice::Current() == DeadIronPrompts::EDevice::PlayStation) ? TEXT("CIRCLE") : TEXT("B"), BackWord) : TEXT(""));
	else
		K = FString::Printf(TEXT("UP / DOWN  PICK  ·  LEFT / RIGHT  CHANGE  ·  ENTER  CHOOSE%s  ·  %s  HELP"),
			BackWord ? *FString::Printf(TEXT("  ·  ESC  %s"), BackWord) : TEXT(""), *Help.ToUpper());
	Keys->SetText(FText::FromString(K));

	// Each row from the menu's row now; after a new page they fade in one after another (only fading: nothing moves).
	for (int32 I = 0; I < RowWidgets.Num(); ++I)
	{
		const float Fade = FMath::Clamp((SinceRemade - 0.018f * I) / 0.12f, 0.f, 1.f);
		if (UDIMenuRow* Row = Cast<UDIMenuRow>(RowWidgets[I])) Row->Show(Fade);
		else if (RowWidgets[I]) RowWidgets[I]->SetRenderOpacity(Fade);
	}
	for (int32 N = 0; N < NoteTexts.Num(); ++N)
		if (M->Rows.IsValidIndex(NoteRows[N])) NoteTexts[N]->SetText(FText::FromString(M->Rows[NoteRows[N]].Label));
}
