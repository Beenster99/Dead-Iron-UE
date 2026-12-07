// The soundscape's recordings (the person, 7 Dec 2026: new ElevenLabs sounds across the game, recorded sound first,
// computed sound only as a fallback). Each sound is a few takes, Data/Sounds/Workshop/sc_<name>_<n>.wav (imported
// with the workshop's sounds to /Game/Workshop/Sounds by Tools/ue_build_workshop.py); its level, how far it carries
// and how much its pitch varies are in Data/Sounds/Workshop/soundscape.json (read loose, so they can be tuned
// without a rebuild). Docs/Sound.md "The soundscape's recordings".
#pragma once

#include "CoreMinimal.h"

namespace DISoundBank
{
// Plays one take of Name at At (never the same take twice running), placed and heard as its reach says, the room's
// reverb and the distance's dulling included (Game/DISoundReach). Volume scales its level. False if none of its takes
// are imported: the caller then plays what it played before.
bool Play(const UObject* Context, const FString& Name, const FVector& At, float Volume = 1.f);
// Whether any take of Name is imported (for the tests).
bool Has(const FString& Name);
} // namespace DISoundBank
