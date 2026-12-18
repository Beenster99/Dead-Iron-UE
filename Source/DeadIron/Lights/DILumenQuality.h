// Lumen quality by tier (lighting plan L2, Docs/Lighting.md "Lumen quality by tier"): on top of Unreal's own
// scalability, the post-process volume's Lumen figures (scene lighting, final gather, reflections, how far and how
// fast) and a few console variables for the top tier (sharper sun shadows from virtual shadow maps, hardware ray
// traced short-range shadowing), so Cinematic is the most a 4090 can show and Epic a little above Unreal's.
//
// Data/Lights/quality.json is read each time the settings are applied (tuning needs no rebuild). Levels with no
// tier in it are left as Unreal has them.
#pragma once

#include "CoreMinimal.h"

struct FPostProcessSettings;

namespace DILumenQuality
{
// Re-reads Data/Lights/quality.json (the settings call it when they're applied).
void Reload();
// The console variables of the tier for this global illumination quality (0..4).
void ApplyCVars(int32 GiQuality);
// The volume's Lumen figures for this global illumination quality. Returns whether a tier was found.
bool ApplyPpv(FPostProcessSettings& S, int32 GiQuality);
// The global illumination quality now in use (Unreal's scalability).
int32 GiQualityNow();
}
