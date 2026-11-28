// A PlayStation pad (DualSense, DualShock 4) as the game's controller, on Windows, without Steam or a
// remapper: Unreal reads only XInput (Xbox) pads there (owner, 28 Nov 2026: "the controller does not
// work at all", with a DualSense on USB). Opens the first Sony pad it finds through Windows' HID API,
// reads its input reports (Sim/Pad/PlayStationPad), and sends them on as an Xbox pad's sticks,
// triggers and buttons, so every binding, the menus and the help work as they do for an Xbox pad.
// Looks again every two seconds while none is open (plug it in at any time). Docs/Controller.md.
#pragma once

#include "CoreMinimal.h"

struct FDIPlayStationPad
{
	// Adds the reader to the platform's input devices, once (the player controller asks at BeginPlay).
	static void Register();

	struct FStatus
	{
		FString Name;          // "DualSense", "" when none is open
		FString Link;          // "USB" or "Bluetooth"
		int64 Reports = 0;     // input reports read since it opened
		int64 Events = 0;      // sticks, triggers and buttons sent on to the game
	};
	static FStatus Status();
};
