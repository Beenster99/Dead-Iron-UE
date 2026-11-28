// Every hint, prompt and tooltip on screen in one place: a band just above the hot bar, in the middle
// at the bottom, where the eye is when picking a tool (the person's ask, 0.2.1). The kit, the fix,
// workshop and recovery hands and the cab add their lines while the HUD posts; ADIHUD draws them, on a
// dark band so they read against a bright sky, the next frame.
#pragma once

#include "CoreMinimal.h"

class UCanvas;

class FDIPrompts
{
public:
	// A line (or several, split at '\n') for this frame. Repeats are drawn once.
	static void Add(const FString& Lines, const FColor& Colour = FColor::White);
	// What was said back (a step done, a refusal): warmer, under the prompts.
	static void Said(const FString& Line) { Add(Line, FColor(255, 225, 150)); }
	// Draws the lines gathered since the last draw, bottom line just above the hot bar, then forgets them.
	static void Draw(UCanvas* Canvas);
	// From the bottom of the screen (px) to the top of the hot bar (Kit/DIKitComponent draws it there).
	static constexpr float HotBarTop = 58.f;
	// How many lines the band shows, at most (the newest kept).
	static constexpr int32 Most = 6;
	// The lines gathered so far this frame, and the ones last drawn (the tests read them).
	static const TArray<FString>& Gathered();
	static const TArray<FString>& LastDrawn();
};
