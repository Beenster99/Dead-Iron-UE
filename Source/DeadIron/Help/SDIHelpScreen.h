// The help screen (F1), in Slate like the menus (no editor assets): a search box, the contents page or
// the search's results down the left, the topic on the right with its pictures, tables, tips and links
// to other topics. Opening it is local to this player: in co-op the world carries on (alone, like the
// Esc menu, it pauses). F1 or Esc shuts it. Docs/Help.md.
#pragma once

#include "CoreMinimal.h"
#include "Framework/Text/SlateHyperlinkRun.h"
#include "UObject/GCObject.h"
#include "Widgets/SCompoundWidget.h"

class ADIPlayerController;
class FDIHelpLibrary;
class SEditableTextBox;
class SScrollBox;
class SVerticalBox;
struct FSlateBrush;
class UTexture2D;

class SDIHelpScreen : public SCompoundWidget, public FGCObject
{
public:
	SLATE_BEGIN_ARGS(SDIHelpScreen) {}
	SLATE_ARGUMENT(TWeakObjectPtr<ADIPlayerController>, Owner)
	// The topic to open at (what the player is doing, e.g. "driving"); empty: the last one read, or the
	// first page.
	SLATE_ARGUMENT(FString, StartTopic)
	// One more topic the game made for now (a whole topic file's text, e.g. "What's wrong with her?" for the
	// truck you're at: Sim/Fix/Diagnosis); empty for none.
	SLATE_ARGUMENT(FString, ExtraTopic)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { return FReply::Handled(); }
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { return FReply::Handled(); }

	// For the shots and tests: open a topic, or type into the search box.
	void ShowTopic(const FString& Id, bool bRemember = true);
	void SetQuery(const FString& Query);
	FString CurrentTopic() const { return Current; }
	TSharedPtr<SWidget> SearchBox() const;

	// The first page and the last topic read this session.
	static FString FirstTopic();

	// FGCObject: the pictures' textures stay loaded while the screen is up.
	virtual void AddReferencedObjects(FReferenceCollector& Collector) override { Collector.AddReferencedObjects(Textures); }
	virtual FString GetReferencerName() const override { return TEXT("SDIHelpScreen"); }

private:
	TWeakObjectPtr<ADIPlayerController> Owner;
	TSharedPtr<FDIHelpLibrary> Library;
	TSharedPtr<SEditableTextBox> Search;
	TSharedPtr<SVerticalBox> Left, Body;
	TSharedPtr<SScrollBox> BodyScroll;
	TArray<TSharedPtr<FSlateBrush>> Brushes;
	TArray<TObjectPtr<UTexture2D>> Textures;   // loaded this time the screen is up, by shot id
	TMap<FString, int32> TextureOf;
	UTexture2D* PictureFor(const FString& ShotId);
	TArray<FString> History;
	FString Current, Query;

	void Close();
	void Back();
	void RebuildLeft();
	void RebuildBody();
	void OnLink(const FSlateHyperlinkRun::FMetadata& Meta);
	TSharedRef<SWidget> Rich(const FString& Markup, FName Style = TEXT("Normal"));
};
