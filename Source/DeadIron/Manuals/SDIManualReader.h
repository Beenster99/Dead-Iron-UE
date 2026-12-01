// An open workshop manual (Docs/Manuals.md), in Slate like the help screen: the book's own pages (pictures
// made by Tools/manual, Data/Manuals/<kind>/pages/NNN.jpg) as a two-page spread, the cover alone on the right.
// A search box is always at the top; what it finds is listed down the left, each under its heading, and a
// click turns to that page. The contents' lines and the index's page numbers turn to their pages as in the
// printed book. Turn with the arrows, Left/Right or Page Up/Down, the mouse wheel or the pad's shoulders;
// Home: the contents, End: the index, Backspace: back to where you were. Esc (or the pad's B) puts it back.
// Opened on the player's own machine only (UDIManualHands): the game carries on round them.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Manuals/Manual.h"
#include "Styling/SlateBrush.h"
#include "UObject/GCObject.h"
#include "Widgets/SCompoundWidget.h"

class ADIPlayerController;
class SBox;
class SEditableTextBox;
class SVerticalBox;
class UTexture2D;

class SDIManualReader : public SCompoundWidget, public FGCObject
{
public:
	SLATE_BEGIN_ARGS(SDIManualReader) : _StartPage(0) {}
	SLATE_ARGUMENT(TWeakObjectPtr<ADIPlayerController>, Owner)
	SLATE_ARGUMENT(TSharedPtr<const DeadIronManuals::Book>, Book)
	// The book's folder (Data/Manuals/<kind>).
	SLATE_ARGUMENT(FString, Dir)
	// The page to open at (0: the cover).
	SLATE_ARGUMENT(int32, StartPage)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { return FReply::Handled(); }
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { return FReply::Handled(); }

	// For the tests and the buttons: turn to a page (remembering where you were), turn one spread on or back,
	// search, and where it is now.
	void Show(int32 Page, bool bRemember = true);
	void TurnBy(int32 Dir);
	void SetQuery(const FString& Query);
	int32 Current() const { return At; }
	const DeadIronManuals::Found& Results() const { return Hits; }
	// The pictures showing now loaded (left, right: -1 for no page there); false if one won't load.
	bool PicturesShown() const;
	// How many link buttons the spread showing has (the tests click through the contents with them).
	int32 LinksShown() const { return Links; }
	void Close();

	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override { return TEXT("SDIManualReader"); }

private:
	TWeakObjectPtr<ADIPlayerController> Owner;
	TSharedPtr<const DeadIronManuals::Book> Book;
	FString Dir, Query;
	int32 At = 0, Links = 0;
	TArray<int32> History;
	DeadIronManuals::Found Hits;
	TSharedPtr<SEditableTextBox> Search;
	TSharedPtr<SBox> LeftSlot, RightSlot, ResultsSide;
	TSharedPtr<SVerticalBox> ResultsList;
	FSlateBrush Brush[2];
	// The pages' pictures, loaded as they're turned to (a few kept either side).
	TMap<int32, TObjectPtr<UTexture2D>> Pictures;
	UTexture2D* Picture(int32 Page);
	void Rebuild();
	void RebuildResults();
	TSharedRef<SWidget> MakePage(int32 Page, int32 Side);
	void Back();
	FText Counter() const;
};
