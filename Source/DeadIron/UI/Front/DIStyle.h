// Dead Iron UE's look for its screens (Docs/Menus.md "The look"): a 1970s workshop. The quality audit (8 Dec
// 2026) found the menus in Unreal's default font on a plain dark box; the person said yes to bringing them
// up to a shipped game's, in keeping with the period.
//
//   - Type: Stardos Stencil for titles (painted army stencil), Barlow Condensed for labels and values (the
//     DIN-like lettering of road signs and dash plates), Courier Prime for anything typed (hints, notes).
//     All three are SIL Open Font License, in Data/UI/Fonts with their licences.
//   - Surfaces: an olive painted steel plate with its chips and rust runs (Poly Haven "green_metal_rust",
//     CC0) and a manila card (ambientCG "Paper004", CC0), in Data/UI/Textures.
//   - Rows are embossed label tape (Dymo): black, red when picked. Headings are yellow stencil paint.
//   - Sounds: a switch detent on moving, a toggle snapping on choosing, a tool drawer shutting on going back
//     (made for the game, Data/UI/Sounds).
//
// Fonts are made as Unreal runtime fonts straight from the .ttf files, as the engine makes its own default
// font, so the same faces serve Slate, UMG and the HUD's canvas. Everything is loaded once and kept.
#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Styling/SlateBrush.h"

class UFont;
class UTexture2D;
class UWorld;

enum class EDIFace : uint8
{
	Stencil,    // titles
	Label,      // row labels, buttons (Barlow Condensed SemiBold)
	Value,      // values, small print (Barlow Condensed Medium)
	Heading,    // section headings (Barlow Condensed Bold)
	Type,       // typewritten (Courier Prime)
	TypeBold,
	Count
};

enum class EDISurface : uint8
{
	Plate,      // olive painted steel
	Paper,      // manila card
	Count
};

enum class EDIMenuSound : uint8
{
	Move,       // the pick moved to another row
	Choose,     // a row chosen or a setting changed
	Back,       // a page closed
	Step,       // a value stepped left or right
	Count
};

struct FDIStyle
{
	// The face as an Unreal font (runtime cache), for Slate, UMG and the canvas. Never null once the game
	// is up: a missing file falls back to Unreal's own Roboto (and says so in the log).
	static UFont* Font(EDIFace Face);
	static FSlateFontInfo Info(EDIFace Face, int32 Size, float LetterSpacing = 0.f);
	static UTexture2D* Texture(EDISurface Surface);
	// The surface as an image brush, tinted, tiled across the widget at Scale texels per pixel (Plate) or
	// stretched (Paper).
	static FSlateBrush Brush(EDISurface Surface, const FLinearColor& Tint = FLinearColor::White);
	static void Play(UWorld* World, EDIMenuSound Sound);
	// Load every font, surface and sound now (the loading screen calls it), so no menu stalls on first use.
	static void Warm();

	// The palette.
	static const FLinearColor Paint;      // off-white stencil paint
	static const FLinearColor PaintDim;   // the same, worn
	static const FLinearColor Yellow;     // headings, the rule under the title
	static const FLinearColor Tape;       // label tape, black
	static const FLinearColor TapeOn;     // label tape, red (picked)
	static const FLinearColor TapeOff;    // a row that can't be used
	static const FLinearColor Emboss;     // the tape's raised letters
	static const FLinearColor Ink;        // typewriter ink on the card
	static const FLinearColor Warn;       // a problem
	static const FLinearColor Shade;      // the plate's darkened edge

	// The folder (Data/UI) the files are read from.
	static FString Dir();
};
