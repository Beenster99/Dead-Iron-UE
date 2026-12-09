// The front end: the title menu and the Esc menu, with Torque Shed UE's menu tree and its Settings
// pages, in Slate (no editor assets needed). Docs/Menus.md.
//
//   Title:   Start Solo (New Game, Load Game, Delete Game), Host Game (New Game, Load Game, open my
//            router), Join Game (address, friend code, games on this network), Make a Map (name, place,
//            size, distances, seed, Bake; My maps: play, export, delete; Import a map), Settings, Help, Exit.
//   Esc:     Continue, Save game, Settings, Help, how friends join / who's here, Return to title, Exit.
//   Settings: Graphics, Sound, Gameplay (date, time, day length, weather), Controller (looking,
//            steering, Key bindings, Controller check), Profile (name, colour).
//
// Every page is a list of rows, as Torque Shed's are: Up / Down (or the mouse) picks one, Left / Right
// (or its arrows) changes it, Enter chooses, Esc goes back. A setting is saved and put on the game the
// moment it changes. Help is F1 (rebindable) and never taken by the menu.
//
// Hands-off check: -DITitleTest=<steps> (comma separated, 1.5 s apart) presses its way round the menus
// and logs "title: ..." lines and "DI TEST PASS/FAILED title ..." (Tools/menu_test.ps1). Steps:
//   solo, host, join, settings, graphics, sound, gameplay, controller, keys, padcheck, profile, help,
//   back, new, load:N, delete:N, yes, sweep (steps every row of the page there and back), still (hovers every row: the panel must not change size), expect:cvar=<name>/<number>, debug, maxmoney, maxrep, expect:purse=<pounds>, expect:tier=<1..5>, quit,
//   set:<row label>=<+n|-n> (steps one row; _ for a space), bind:<action id>=<key>, save, pause, resume,
//   closehelp, map:<name>, wipe (the check's own games), wait:<s>, expect:<what>=<value> (saves, weather,
//   timescale, clock, date, key, page, playing),
//   makemap, bakestart (a bake with no Python, its lines fed in as bake.py's), bakefeed (more of them),
//   bakecheck (the bars where they were drawn: nothing overlaps, nothing remade, the bars moved on), bakedone.
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"
#include "UI/Front/DIStyle.h"

class ADIPlayerController;
class UDISession;
class UDIMenuView;
class UDIMenuRow;

class SDIFrontMenu : public SCompoundWidget
{
	// (The CommonUI / UMG widgets that draw the pages: UI/Front/DIMenuWidgets.)
	friend class UDIMenuView;
	friend class UDIMenuRow;

public:
	SLATE_BEGIN_ARGS(SDIFrontMenu) {}
	SLATE_ARGUMENT(TWeakObjectPtr<ADIPlayerController>, Owner)
	SLATE_ARGUMENT(bool, Title)   // the title menu (else the Esc menu over a game)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnKeyUp(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

	enum class EPage : uint8
	{
		Main, Solo, Host, Join, Load, Delete, Confirm, Pause, Settings, Graphics, Sound, Gameplay, Controller, Keys, PadCheck, Profile,
		MakeMap, MyMaps, MapOne, ImportMap, PickPlace,	// the map baker (Docs/MapBaker.md)
		Debug	// Settings > Debug: for testing (max my money, max my rep)
	};
	// A row of a page (Torque Shed's FRow).
	struct FRow
	{
		enum class EKind : uint8 { Action, Heading, Note, Choice, Toggle, Slider, Keys, Text, Date, Bake };   // Bake: Make a Map's bars
		EKind Kind = EKind::Action;
		FString Label, Value, Hint, Warning, Side;
		bool bDisabled = false, bOn = false;
		float Frac = 0.f;
		TFunction<void()> Choose;           // Enter / a click
		TFunction<void(int32)> Step;        // Left / Right
		TFunction<void(float)> SetFrac;     // a slider dragged
		TArray<FString> Caps;               // Keys: each slot's key
		int32 CapOn = 0;
		FString* Text = nullptr;            // Text: the string edited
		TFunction<void()> Commit;           // Text: Enter or leaving the box
		int32 MaxLen = 64;
		// Date: day, month and year, each stepped on its own.
		struct FCell
		{
			FString Text;
			TFunction<void(int32)> Step;
		};
		TArray<FCell> Cells;
		bool Works() const { return !bDisabled && (Choose || Step || SetFrac || Text); }
	};

	// For the test and the controller: where the menu is.
	EPage GetPage() const { return Page; }
	FString PageTitle() const;
	void GoTo(EPage To);
	void Back();

private:
	TWeakObjectPtr<ADIPlayerController> Owner;
	bool bTitle = true;
	EPage Page = EPage::Main;
	TArray<EPage> Stack;
	TArray<FRow> Rows;
	FString BuiltShape;          // the rows' kinds and labels when the widgets were made
	int32 Selected = 0;
	TMap<uint8, int32> SelectedOn;
	FString Note;                // "Game 3 deleted" and the like, under the menu
	FString Address, Code, NameEdit;
	bool bHosting = false;       // the Load page came from Host Game
	struct FGame
	{
		FString Slot, Name, When, Hint;
	};
	TArray<FGame> Games;
	int32 DeleteIndex = -1;
	TArray<FIntPoint> Resolutions;
	// Key bindings: the slot picked, and the action waiting for a key.
	int32 KeySlot = 0, ListenAction = -1, ListenSlot = 0;   // slots: 0, 1 the keyboard's, 2 (3) the controller's
	bool ListenLB = false;   // LB held while waiting for a controller button: a combo
	double ListenSince = 0.0;
	double NextLanSearch = 0.0, NextRefresh = 0.0;
	FString Busy;
	// Make a map: what's typed and chosen, the map picked in My maps, a delete waiting for its second press.
	FString BakeName, BakePlace, BakeSeed;
	int32 BakeSize = 6000;
	double BakeShorten = 1.0;
	FString MapId;
	bool bDeleteArmed = false;
	FString JobNote;	 // the last bake, export or import's outcome
	TSharedPtr<class SDIMapPicker> Picker;	 // Make a Map > Pick on a map: OpenStreetMap's Britain beside the panel
	double NextJobPoll = 0.0;

	// What draws the pages (UI/Front/DIMenuWidgets), held here so it lives as long as the menu.
	TStrongObjectPtr<UObject> ViewHeld;
	UDIMenuView* View = nullptr;
	TSharedPtr<SWidget> PanelBox;          // the menu's panel (its size is checked by the "still" step)
	TArray<TSharedPtr<SWidget>> RowWidgets;
	// Make a Map's bake bars, each by its BakeScreen name ("overall", "stage 3 bar"): the "bakecheck" step
	// measures them where they were drawn.
	TArray<TPair<FString, TSharedPtr<SWidget>>> BakeBoxes;
	int32 Remade = 0;            // how many times the rows' widgets were made (a bake must not remake them)
	FString BakeScreenCheck();   // "" if the bake screen is laid out cleanly and its bars moved on

	UDISession* Session() const;
	UWorld* World() const;
	bool InGame() const { return !bTitle; }
	bool IsClient() const;
	bool IsHostOrSolo() const;

	TArray<FRow> BuildRows();
	// What the hint card says (the picked row's hint, or what a key binding waits for), and the notes under the rows.
	FString HintNow() const;
	FString NotesNow() const;
	// A menu sound (UI/Front/DIStyle): moving, choosing, stepping, going back.
	void Sound(EDIMenuSound S) const;
	// The keyboard and pad back to the menu (after a click on one of its buttons).
	void TakeFocusBack();
	void Refresh();              // the rows again; their widgets remade only when the page's shape changed
	void MakeWidgets();
	TSharedRef<SWidget> MakeBakeBars();   // Make a Map while baking: the whole bake's bar and one per stage
	void Changed();              // a setting changed: saved and put on the game
	void Move(int32 Dir);
	void StepRow(int32 Index, int32 Dir);
	void ChooseRow(int32 Index);
	void ReadGames();
	void StartGame(const FString& Slot, bool bNew);
	void OpenHelp(const TCHAR* Topic);
	bool KeyToBind(const FKey& Key);
	void LogPage() const;

public:
	static constexpr float PanelWidth = 880.f;   // fixed, so nothing in it can resize the panel
	// The hands-off check (run by a ticker in DIMenus.cpp, the menu up now doing each step): "" when the
	// step was done, else why it couldn't be.
	FString RunTestStep(const FString& Step);
	int32 FindRow(const FString& Label) const;
	const TArray<FRow>& GetRows() const { return Rows; }
};
