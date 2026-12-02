// Every hint, prompt and tooltip on screen in one place: a band just above the hot bar, in the middle
// at the bottom, where the eye is when picking a tool (the person's ask, 0.2.1). The kit, the fix,
// workshop and recovery hands and the cab add their lines while the HUD posts; ADIHUD draws them, on a
// dark band so they read against a bright sky, the next frame.
//
// The keys in a line follow the device in use (the owner, 0.3.1): name an action as a token,
// Key(EDIKey::Work) ("{Work}"), and it is drawn as the key bound to it on the keyboard, or as the pad's
// button (Xbox's or PlayStation's) when a pad was used last, switching as the player does. Lines still
// written with keyboard names ("Left mouse: ...", "G: put it down") are read back to their actions the
// same way (Sim/Prompts/PromptText). Docs/Prompts.md.
//
// Only what fits the moment is shown (the person, 1 Dec 2026: "they should only show the buttons for the tool
// in hand"): each line says what kind it is (Sim/Prompts/PromptPick), and a hint for where the player
// stands (Place) is dropped while anything is in hand or in the seat. The thing looked at is named at the
// pointer, not in the box ("The mouse over should have text (at the pointer location) to describe the thing
// you are looking at"): DrawHover. A vehicle is "it" in every line.
#pragma once

#include "CoreMinimal.h"

class UCanvas;
class UFont;
enum class EDIKey : uint8;
namespace DeadIronPrompts { enum class EKind : unsigned char; }

class FDIPrompts
{
public:
	// A line (or several, split at '\n') for this frame: what the hands (or the seat) can do now. Repeats
	// are drawn once.
	static void Add(const FString& Lines, const FColor& Colour = FColor::White);
	static void Add(const FString& Lines, const FColor& Colour, DeadIronPrompts::EKind Kind);
	// A hint for where the player stands, not for what is in hand ("{Board}: get in the driving seat"): shown
	// only on foot with empty hands.
	static void Place(const FString& Lines, const FColor& Colour = FColor::White);
	// What the thing looked at is (Look/DILookDescriber; the person, 30 Nov 2026: "when i roll my mouse over
	// an object its should be described to me in the tooltip section"), "Name: about": drawn at the pointer
	// (DrawHover), the name over what it is. The last said this frame wins.
	static void Describe(const FString& Line);
	static const FString& Described();
	// What was said back (a step done, a refusal): warmer, under the prompts.
	static void Said(const FString& Line);
	// Whether the player has something in hand (a tool, a thing carried): the HUD sets it each frame.
	static void SetHolding(bool bHolding);
	// Draws the thing looked at by the pointer (the dot at Cx, Cy) and forgets it. Before Draw.
	static void DrawHover(UCanvas* Canvas, float Cx, float Cy);
	// The pointer's label as last drawn, "Name" or "Name: about" (what the tests read).
	static const FString& LastHover();
	// An action's key or button in a line: "{Work}", drawn for the device in use.
	static FString Key(EDIKey A);
	// A line as plain text for the device in use and where the player is ("Cross: pick up the jack").
	static FString Resolve(const FString& Line);
	// Draws one line with its keys as caps, its top left at X, Y; returns its width (bDraw false: only measures).
	static float DrawLine(UCanvas* Canvas, UFont* Font, const FString& Line, float X, float Y, const FLinearColor& Colour, float Scale, bool bDraw = true);
	// Draws the lines gathered since the last draw, bottom line just above the hot bar, then forgets them.
	static void Draw(UCanvas* Canvas);
	// Where the player is, for actions with a button in each place (the HUD sets it each frame).
	static void SetDriving(bool bDriving);
	static bool IsDriving();
	// Keeps the band above this much of the bottom of the screen (px) at its next draw, then forgets it: the
	// centred driving panel (Dash/DIDashSubsystem) asks each frame it is up.
	static void ReserveBottom(float Px);
	// The band's text scale for a canvas this tall.
	static float ScaleFor(float ClipY);
	// From the bottom of the screen (px) to the top of the hot bar (Kit/DIKitComponent draws it there).
	static constexpr float HotBarTop = 58.f;
	// How many lines the band shows, at most (the newest kept).
	static constexpr int32 Most = 6;
	// The lines gathered so far this frame (as written), and the ones last drawn (as shown, in plain
	// text: what the tests read).
	static const TArray<FString>& Gathered();
	static const TArray<FString>& LastDrawn();
};
