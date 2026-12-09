// Glare on every bright light (Docs/Lighting.md "Glare and lens flare"): Unreal's convolution bloom with our own
// kernel (a soft halo, a long thin horizontal streak, star spikes and fine rays; Tools/lights/make_glare.py) and
// its image-based lens flare with six-sided ghost rings. It works on the picture, so every lamp lens, bulb, the
// sun and bright glints get it in proportion to their brightness, with nothing added per light.
//
// Data/Lights/glare.json 'ue' and 'flare' are read each time the settings are applied (tuning needs no rebuild).
// Without the imported kernel (/Game/Lights/Glare, builder 'glare') the bloom stays Unreal's own and the log
// says so once.
#pragma once

#include "CoreMinimal.h"

struct FPostProcessSettings;

namespace DIGlare
{
// Puts the glare on a post-process volume's settings (bStar: the star glare, else Unreal's plain bloom;
// bFlare: the lens flare's ghosts, else none). Returns the bloom intensity the glare asks for, times which the
// Bloom setting goes (the plain bloom's own when bStar is off or the kernel is missing: -1).
float Apply(FPostProcessSettings& S, bool bStar, bool bFlare);
// Whether the kernel loaded (the light test checks it).
bool KernelReady();
}
