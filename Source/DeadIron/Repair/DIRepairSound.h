// Dent and bend repair's sounds (Docs/Repair.md): Dead Iron's own panel hammer recordings (hit-D on a
// dent, dull and heavy; hit-A on flat metal, bright), its pump strokes, the workshop jack's creak and
// stroke, and a dropped-steel clunk for straight. All in /Game/Workshop/Sounds (Tools/ue_build_workshop.py).
#pragma once

#include "CoreMinimal.h"

class USoundBase;
class UObject;

enum class EDIRepairSound : uint8
{
	Tap,      // a hammer tap: Tone (0 a thud .. 1 a ring) blends the dent piece into the bright one
	Ding,     // a dent out: a bright, high ring
	Flat,     // the whole panel flat: two rings
	Pump,     // a pump of the ram or the press
	Creak,    // metal creeping round under the winch or the jack
	Stroke,   // the jack's stroke against it
	Clunk,    // straight: stops dead
	Count
};

namespace DIRepairSound
{
USoundBase* Load(const TCHAR* Name);
// Plays one where it happened (every machine calls it for itself).
void Play(const UObject* Context, EDIRepairSound Which, const FVector& At, float Tone = 1.f);
}
