// Which device the player is using now, so the prompts show its keys or buttons (UI/DIPrompts): the
// keyboard and mouse, an Xbox pad, or a PlayStation pad (a DualSense or DualShock 4, read by
// Pad/DIPlayStationPad). It follows the last input: a key, a mouse button, the wheel or the mouse moved
// a little switches to the keyboard; a pad's button, or a stick or trigger pushed past its slack,
// switches to the pad. Docs/Prompts.md.
#pragma once

#include "CoreMinimal.h"
#include "Prompts/PromptText.h"

struct FDIInputDevice
{
	// Watches Slate's input, once (the player controller asks at BeginPlay).
	static void Register();
	static DeadIronPrompts::EDevice Current();
	static bool IsPad() { return Current() != DeadIronPrompts::EDevice::Keyboard; }
	// A pad's kind, from whether a Sony pad is open (an Xbox pad otherwise).
	static DeadIronPrompts::EDevice PadKind();
	// The checks: hold the device (none: follow the input again).
	static void SetForTest(TOptional<DeadIronPrompts::EDevice> Device);
	// Told by the watcher (and the tests).
	static void Used(bool bPad);
};
