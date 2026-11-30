// Docs/Lie.md. Lying on your back and the creeper (Lie.h).
#include "Lie/Lie.h"

#include <algorithm>

namespace DeadIronLie
{
EAct OnKeys(bool bLying, bool bLie, bool bJump, bool bCrouch, bool bRoom, bool bCreeper)
{
	if (bLying)
	{
		// Again, Jump or Crouch gets you up (Crouch to a crouch); not under a truck.
		if (!bLie && !bJump && !bCrouch) return EAct::None;
		if (!bRoom) return EAct::NoRoom;
		return (bCrouch && !bLie && !bJump) ? EAct::GetUpCrouched : EAct::GetUp;
	}
	if (!bLie) return EAct::None;
	return bCreeper ? EAct::LieOnCreeper : EAct::LieDown;
}

double EyeHeight(bool bOnCreeper, double LookPitch)
{
	// (His head tips back from looking straight up until looking 50 degrees up, then his eyes do the rest.)
	const double T = std::max(0.0, std::min(1.0, (LookPitch - 50.0) / 40.0));
	return EyeBack + (EyeUp - EyeBack) * T * (0.62 + 0.38 * T) + (bOnCreeper ? FCreeper::Deck : 0.0);
}

double StandingPitch(double LyingPitch)
{
	// Lying on his back with his head the way he faces, his face looks up: a look straight up (90) is
	// straight ahead for his face, one along the floor past his forehead (0) is his face turned right back.
	// (His head goes back only so far on the floor, 40 degrees; his eyes take the rest. Sim/Avatar's lying pose.)
	return std::max(-45.0, std::min(40.0, 90.0 - LyingPitch));
}

const char* Prompt(bool bOnCreeper, bool bRoom)
{
	if (!bRoom) return "Under her: no room to get up. Slide out first";
	return bOnCreeper ? "On the creeper   {Lie} or {Jump}: get up   {Crouch}: up to a crouch"
					  : "Lying down   {Lie} or {Jump}: get up   {Crouch}: up to a crouch";
}
} // namespace DeadIronLie
