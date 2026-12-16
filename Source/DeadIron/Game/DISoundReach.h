// How far each kind of sound carries, made Unreal's (Sim/TruckSound/Reach.h, Docs/Sound.md "How far sounds carry").
// Every sound placed in the world goes through here or carries an attenuation of its own; Tools/sound/check_reach.py
// fails a pull request that plays one without.
#pragma once

#include "CoreMinimal.h"
#include "Sim/TruckSound/Reach.h"

class UAudioComponent;
class USoundAttenuation;
class USoundBase;

namespace DISoundReach
{
// The attenuation for a kind (made once, kept).
USoundAttenuation* Of(DeadIronSim::EReach R);
// A component's sound carries this far.
void Apply(UAudioComponent* A, DeadIronSim::EReach R);
// A one-off at a place, carrying this far.
void PlayAt(const UObject* Context, USoundBase* Sound, const FVector& At, DeadIronSim::EReach R, float Volume = 1.f, float Pitch = 1.f);
// (0.18.0: "in the cabin of the ranger I can only hear the noise of the engine from the right speaker") A truck's own
// engine and running sounds to the player sitting in her cab: all round them, not panned from the one point they hang
// on (her middle, beside the seat). Outside the cab: placed as Apply set them.
void SetInCab(UAudioComponent* A, DeadIronSim::EReach R, bool bInCab);
} // namespace DISoundReach
