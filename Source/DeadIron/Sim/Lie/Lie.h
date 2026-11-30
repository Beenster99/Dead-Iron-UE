// Lying on your back and the mechanic's creeper (Docs/Lie.md). Plain C++17, no Unreal types: the
// numbers and the rules the game (Game/DICharacter, Lie/DICreeper) and SimTest/Lie share.
//
// The person (2026-11-30): "add a floor trolley for me to lay on and slide about" and "allow my avatar to
// lie down on the floor". Dead Iron's own lying down (its App.ts, CONFIG.desktop.lie, change set 238): its
// key, or a controller's LB + the right stick's click, lies you on your back; again, or Jump, gets you up;
// Crouch gets you up to a crouch. Lying, a truck's body is above you, so you slide under her; you can't
// get up while you are under her ("No room to get up under her: slide out first"). Slow on the floor.
//
// On a creeper (a padded board on six castors, bought as the shed's "Creeper" upgrade): lie down on it
// (looking at it or standing over it) and you roll about on it, quicker than shuffling on the floor, your
// back on its pad a little higher up. It rolls with you, turned the way you face; getting up leaves it
// where it is.
//
// Lying, his head is where he stood (the capsule: a ball round his head and chest) and his feet go back
// along the floor behind him; he looks up past his forehead at pitch 0 and straight up at pitch 90.
#pragma once

namespace DeadIronLie
{
// The capsule lying down: half height (cm). Its radius is the standing one's (34), so it is a ball.
constexpr double CapsuleHalf = 34.0;
// The eye above the floor lying on it (cm), the back of his head on the floor: looking straight up, and
// with his head tipped back (looking along the floor past his forehead), as the avatar's pose has it
// (Sim/Avatar AvatarPose, lying; SimTest/Lie checks the two agree at every pitch).
constexpr double EyeUp = 22.5, EyeBack = 11.1;
// How fast (cm/s): shuffling on your back on the floor (Dead Iron: 0.4 of its 1.8 m/s walk), rolling on a creeper.
constexpr double FloorPace = 70.0;
constexpr double CreeperPace = 220.0;

// The creeper (Tools/upgrades/make_upgrade_models.py creeper; the shed prop "creeper", gear kind "creeper").
struct FCreeper
{
	static constexpr double Length = 100.0;   // cm, head end to foot end
	static constexpr double Width = 44.0;
	static constexpr double Deck = 13.5;      // the pad's top above the floor (cm)
	static constexpr double HeadPad = 18.0;   // the head rest's top
	// Its model's origin is this far behind the middle of its length (towards the foot end), so its
	// bounds' middle says which end is the head in any importer's frame.
	static constexpr double HeadBias = 5.0;
	// Where its head end is, ahead of the rider's eye (cm): the crown of his head just short of it.
	static constexpr double HeadAhead = 16.0;
	// How far from it you can be to lie down on it (cm, from your feet to its nearest edge), and how far
	// you can look at it.
	static constexpr double Near = 120.0;
	static constexpr double LookReach = 260.0;
};

// The eye's height lying (cm above the floor): on the floor, or with the back on a creeper's pad, for the
// look's pitch (degrees, + up): his head tips back as he looks from straight up towards along the floor.
double EyeHeight(bool bOnCreeper, double LookPitch = 90.0);
// The back's height (cm above the floor): what the pose lays him on.
inline double BackHeight(bool bOnCreeper) { return bOnCreeper ? FCreeper::Deck : 0.0; }
inline double Pace(bool bOnCreeper) { return bOnCreeper ? CreeperPace : FloorPace; }
// The creeper's middle, back from the rider's eye along the way he faces (cm).
inline double CreeperMidBehindEye() { return FCreeper::Length * 0.5 - FCreeper::HeadAhead; }
// A left click on a creeper (the click rule, Docs/Gear.md; as a work light's head and stand): on its pad
// (the look meets it within 3 cm of the pad's top or above, the head rest included) it lies you down on it;
// on its frame, ends or castors it picks it up. HitOverBottom: the look's hit above its bottom (cm).
inline bool ClickLiesOn(double HitOverBottom) { return HitOverBottom >= FCreeper::Deck - 3.0; }

// The keys, on foot (each frame on the player's own machine). Lie: its key (L, the pad's LB + right
// stick click); Jump; Crouch. bRoom: there is room to stand up where he lies (not under a truck).
// bCreeper: a free creeper is looked at or stood over (lying down goes onto it).
enum class EAct
{
	None,
	LieDown,          // on the floor
	LieOnCreeper,
	GetUp,            // to standing
	GetUpCrouched,    // to a crouch
	NoRoom            // under a truck: say so, stay lying
};
EAct OnKeys(bool bLying, bool bLie, bool bJump, bool bCrouch, bool bRoom, bool bCreeper);

// The pose: the look's pitch lying (degrees, + up from the floor's level, along his body) as a
// standing man's look (+ up from straight ahead): pitch 90 (straight up) is his face's own way.
double StandingPitch(double LyingPitch);

// What the prompt band says lying (keys as tokens: {Lie}, {Jump}, {Crouch}).
const char* Prompt(bool bOnCreeper, bool bRoom);
} // namespace DeadIronLie
