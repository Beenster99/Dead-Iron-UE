// What the player is looking at, said in the prompt box (the person, 30 Nov 2026: "when i roll my mouse
// over an object its should be described to me in the tooltip section"). On foot, each frame, before the
// box is drawn (UI/DIHUD): the look from the eye meets a thing within reach, and its name and a short line
// about it go first in the box (FDIPrompts::Describe), above whatever the hands say can be done with it.
// The words are Data/Look/look.json's (Sim/Look/Describe); a truck's part is said from her parts register.
// Docs/Look.md.
#pragma once

#include "CoreMinimal.h"

class APlayerController;
class AActor;

class FDILookDescriber
{
public:
	// Says what PC's player looks at (nothing on a menu, in a seat, or looking at nothing within reach).
	static void Say(const APlayerController* PC);
	// The line for a thing (a truck with the part looked at, or any actor), "" if it isn't one to say.
	static FString LineFor(const AActor* A, FName Part = NAME_None);
	// What the local player's look met last frame (on foot, within reach), or null: the hints for where the
	// player stands ask it (Kit/DIKitComponent's "the driver's door is on its left", Radio's CB set).
	static const AActor* LastSeen();
	// How far a thing may be and still be said (cm).
	static constexpr float Reach = 350.f;
};
