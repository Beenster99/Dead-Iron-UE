// What the eyes are on, exactly: the line from the eye meets a thing's own shape (each of its drawn meshes'
// boxes, turned as the mesh is), not "roughly in its direction". The shed's radio, wall clock and light
// switches were picked by a 37 degree cone round their middles (0.13.0 playtest: "click spot needs to be more
// accurate for radio, clock and light switches"), so a look a hand's width off still worked them, or worked
// the wrong one. Every machine, no physics query: hidden and collision-less props count as drawn.
#pragma once

#include "CoreMinimal.h"

class AActor;

namespace DIAim
{
// How far along the line from Eye (Dir a unit vector) it first meets one of A's visible meshes, each mesh's
// own box grown by PadCm all round (a small thing is easier to hit with a little margin), no further than
// MaxCm. False if it doesn't.
bool Hit(const AActor* A, const FVector& Eye, const FVector& Dir, float MaxCm, float PadCm, float& OutCm);
}
