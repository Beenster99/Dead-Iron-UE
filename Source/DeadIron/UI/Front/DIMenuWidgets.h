// The menus' widgets (Docs/Menus.md "The look"): CommonUI and UMG, made in code, in the workshop style
// of UI/Front/DIStyle. They draw SDIFrontMenu's pages: the menu keeps its rows, its keys and pad, its
// sounds' moments and its hands-off check; these show them.
//
//   UDIMenuView      the whole menu: the painted plate (title, rule, rows), the manila hint card, the notes,
//                    the keys along the bottom, and Make a Map's picker beside it.
//   UDIMenuRow       one row, a CommonUI button: its label on embossed label tape (red when picked), and on the
//                    right whatever the row is (a value with arrows, a lamp, a slider, key caps, a typed box,
//                    a date).
//   UDIRowButtonStyle  the CommonUI button style the rows share (draws nothing itself: the tape is the row).
//   UDISlateHost     a UMG slot for a Slate widget kept from before (Make a Map's bake bars and the map).
//
// Hovering only changes colours (the person's rule, 28 Nov 2026): nothing grows, shrinks or moves.
#pragma once

#include "CoreMinimal.h"
#include "CommonButtonBase.h"
#include "CommonUserWidget.h"
#include "Components/Widget.h"
#include "DIMenuWidgets.generated.h"

class SDIFrontMenu;
class UBorder;
class UHorizontalBox;
class UImage;
class UScrollBox;
class USizeBox;
class USlider;
class UTextBlock;
class UVerticalBox;
class UOverlay;

// A UMG home for a Slate widget.
UCLASS()
class UDISlateHost : public UWidget
{
	GENERATED_BODY()
public:
	TSharedPtr<SWidget> Content;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
};

// A dynamic event's end, as a plain function (UMG's buttons, sliders and text boxes call UFUNCTIONs).
UCLASS()
class UDIMenuHook : public UObject
{
	GENERATED_BODY()
public:
	TFunction<void()> Click, CaptureEnd;
	TFunction<void(float)> Value;

	UFUNCTION() void OnClick() { if (Click) Click(); }
	UFUNCTION() void OnCaptureEnd() { if (CaptureEnd) CaptureEnd(); }
	UFUNCTION() void OnValue(float V) { if (Value) Value(V); }
};

UCLASS()
class UDIRowButtonStyle : public UCommonButtonStyle
{
	GENERATED_BODY()
public:
	UDIRowButtonStyle();
};

UCLASS()
class UDIMenuRow : public UCommonButtonBase
{
	GENERATED_BODY()
public:
	UDIMenuRow();
	virtual bool Initialize() override;
	// Made for the menu's row Index (its kind and controls from the row as it is now).
	void Setup(TWeakPtr<SDIFrontMenu> InMenu, int32 InIndex);
	// Every frame: the tape's colour, the words and the controls' states from the row as it is now.
	void Show(float Fade);
	int32 GetIndex() const { return Index; }

protected:
	virtual void NativeOnClicked() override;
	virtual void NativeOnHovered() override;

private:
	TWeakPtr<SDIFrontMenu> Menu;
	int32 Index = -1;
	bool bShownEnabled = true;
	UPROPERTY() TObjectPtr<UBorder> TapeBox;
	UPROPERTY() TObjectPtr<UTextBlock> Label;
	UPROPERTY() TObjectPtr<UHorizontalBox> Right;
	UPROPERTY() TObjectPtr<UTextBlock> ValueText;
	UPROPERTY() TObjectPtr<UTextBlock> SideText;
	UPROPERTY() TObjectPtr<UTextBlock> WarnText;
	UPROPERTY() TObjectPtr<UBorder> Lamp;
	UPROPERTY() TObjectPtr<USlider> Slider;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> CellTexts;
	UPROPERTY() TArray<TObjectPtr<UBorder>> Caps;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> CapTexts;
	UPROPERTY() TArray<TObjectPtr<UDIMenuHook>> Hooks;

	UWidget* Arrow(const TCHAR* Glyph, int32 Dir, int32 Cell);
	UWidget* SmallButton(const FString& Words, TFunction<void()> Click, UBorder** OutBox = nullptr, UTextBlock** OutText = nullptr);
	UDIMenuHook* Hook();
};

UCLASS()
class UDIMenuView : public UCommonUserWidget
{
	GENERATED_BODY()
public:
	virtual bool Initialize() override;
	void Setup(TWeakPtr<SDIFrontMenu> InMenu, TSharedRef<SWidget> Picker);
	// The rows made again (the page's shape changed); returns each row's Slate widget for the menu's checks.
	TArray<TSharedPtr<SWidget>> Remake();
	void ScrollTo(int32 Row);
	void ScrollToStart();
	// The plate's Slate widget (the "still" step measures it as the mouse goes over the rows).
	TSharedPtr<SWidget> PanelSlate() const;

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	TWeakPtr<SDIFrontMenu> Menu;
	UPROPERTY() TObjectPtr<USizeBox> PanelSize;
	UPROPERTY() TObjectPtr<UTextBlock> Title;
	UPROPERTY() TObjectPtr<UTextBlock> SubTitle;
	UPROPERTY() TObjectPtr<UScrollBox> Scroll;
	UPROPERTY() TObjectPtr<UVerticalBox> List;
	UPROPERTY() TObjectPtr<UTextBlock> Hint;
	UPROPERTY() TObjectPtr<UTextBlock> Notes;
	UPROPERTY() TObjectPtr<UTextBlock> Keys;
	UPROPERTY() TObjectPtr<UDISlateHost> PickerHost;
	UPROPERTY() TArray<TObjectPtr<UWidget>> RowWidgets;   // a UDIMenuRow, or a heading's or note's words, or the bake's bars
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> NoteTexts;
	TArray<int32> NoteRows;
	float SinceRemade = 10.f;   // s: the rows fade in one after another after a new page
};
