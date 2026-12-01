// The fault-finding board, read up close (Docs/Diagnosis.md "The fault-finding board"): a panel over the game,
// opened by UDIDiagnosisHands at the whiteboard (the card of the truck in the bay its drop-down points at) or
// with the clipboard by a truck in the field (her card). Across the top the board's header: FAULT FINDING, the
// bay drop-down (bays 1-4; the board's own, not the clipboard's), one question at a time or the whole chart,
// and the casebook. Under it the card: pick what she does; then the question to answer (why we ask it, where
// and with what), its answers and "can't do this now"; what was found, and "fixed it, try her again"; the
// answers so far with who gave them (each can be taken back); what is still suspected and what was ruled out
// by which answer. Every choice is one command to the host; the panel redraws from the board it sends back,
// so two players at the board see each other's answers as they're given.
// Mouse, keyboard or a pad (D-pad, A; B or Esc closes).
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

#include <string>
#include <vector>

class ADITruck;
class SBox;

// How a panel button looks (SDIDiagnosisPanel.cpp PanelStyle): an answer or choice, the step that moves the
// job on, the header's, or a minor one.
enum class EDIPanelButton : uint8 { Choice, Go, Foil, Minor };
class UDIDiagnosisHands;

class SDIDiagnosisPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDIDiagnosisPanel) {}
	SLATE_ARGUMENT(TWeakObjectPtr<UDIDiagnosisHands>, Hands)
	// The truck (the clipboard's, in the field); null: the board's, the truck in the bay it points at.
	SLATE_ARGUMENT(ADITruck*, Truck)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

	// The first button (it takes the focus, so a pad or the keyboard works at once).
	TSharedPtr<SWidget> FirstButton() const { return First; }

private:
	TWeakObjectPtr<UDIDiagnosisHands> Hands;
	TWeakObjectPtr<ADITruck> FieldTruck;
	bool bField = false;
	bool bDropOpen = false;     // the bay drop-down is down
	bool bCasebook = false;     // the casebook is shown instead of the card
	TSharedPtr<SWidget> First, FirstInBody;
	TSharedPtr<SBox> Top, Body;
	FString DrawnKey;

	ADITruck* Truck() const;
	FString Key() const;
	void Redraw();
	TSharedRef<SWidget> MakeTop();
	TSharedRef<SWidget> MakeCard();
	TSharedRef<SWidget> MakeCasebook();
	TSharedRef<SWidget> Button(const FString& Label, TFunction<void()> Do, EDIPanelButton Look = EDIPanelButton::Choice, bool bFirst = true);
	TSharedRef<SWidget> Words(const FString& S, int32 Size = 13, bool bBold = false, const FLinearColor* Colour = nullptr);
	void Send(const std::vector<std::string>& W);
	FReply Close();
};
