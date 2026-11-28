// The title and pause menus, in Slate (no editor assets needed). Plain and readable for now; the look
// comes later with the game's own style.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class ADIPlayerController;
class SEditableTextBox;
class SVerticalBox;
class UDISession;

// Your name; Play solo; Host a co-op game; Join (address box); Join with a friend code (with EOS);
// games found on this network; Settings (open my router); Exit.
class SDITitleMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDITitleMenu) {}
	SLATE_ARGUMENT(TWeakObjectPtr<ADIPlayerController>, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }

private:
	TWeakObjectPtr<ADIPlayerController> Owner;
	TSharedPtr<SEditableTextBox> NameBox, AddressBox, CodeBox;
	TSharedPtr<SVerticalBox> LanList;
	int32 ShownLanGames = -1;
	double NextSearch = 0.0;
	UDISession* Session() const;
	void SaveName();
	void RebuildLanList();
};

// Continue; how friends join (hosting) or who you're with; open my router; Leave and return to title; Exit.
class SDIPauseMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDIPauseMenu) {}
	SLATE_ARGUMENT(TWeakObjectPtr<ADIPlayerController>, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	TWeakObjectPtr<ADIPlayerController> Owner;
	UDISession* Session() const;
	FText InfoText() const;
};
