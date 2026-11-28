// The controller's sticks and triggers in play, as Dead Iron shapes them (Sim/Pad/PadLayout.h, FTuning):
// the right stick looks at a steady rate whatever the frame rate, the left stick walks and, pushed
// right over, runs. The buttons are rebindable and live in Game/DIKeys (the pad column). Docs/Controller.md.
#pragma once

#include "CoreMinimal.h"

class APawn;
class UInputMappingContext;
class UInputAction;
class UObject;

struct FDIPad
{
	// The right stick (raw, -1..1 each way, up is +Y) turns the view: Dead Iron's 2.2 rad/s at full push,
	// times Settings' stick look speed, Invert look obeyed.
	static void Look(APawn* Pawn, const FVector2D& Raw);

	// The left stick as a walk (each axis shaped, x right, y forward) and whether it is pushed far enough to run.
	static FVector2D Walk(const FVector2D& Raw);
	static bool Runs(const FVector2D& Raw);

	// Maps the triggers onto a pedal action, with Dead Iron's slack at the top of their travel.
	static void MapTrigger(UObject* Outer, UInputMappingContext* Mapping, UInputAction* Action, bool bRight);
	// Maps the left stick's x onto the steering, with Settings' dead zone, Dead Iron's curve, then Settings' response.
	static void MapSteer(UObject* Outer, UInputMappingContext* Mapping, UInputAction* Action);
};
