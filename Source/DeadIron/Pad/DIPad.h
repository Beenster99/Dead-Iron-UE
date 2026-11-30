// The controller's sticks in play, as Dead Iron shapes them (Sim/Pad/PadLayout.h, FTuning):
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
	// times Settings' stick look speed, Invert look obeyed. Up looks up through her eyes; bOrbit (a camera
	// round a truck from outside) has up lift the camera and look down, as a chase camera's stick does.
	static void Look(APawn* Pawn, const FVector2D& Raw, bool bOrbit = false);

	// The left stick as a walk (each axis shaped, x right, y forward) and whether it is pushed far enough to run.
	static FVector2D Walk(const FVector2D& Raw);
	static bool Runs(const FVector2D& Raw);

	// Maps the left stick's x onto the steering, with Settings' dead zone, Dead Iron's curve, then Settings' response.
	static void MapSteer(UObject* Outer, UInputMappingContext* Mapping, UInputAction* Action);
};
