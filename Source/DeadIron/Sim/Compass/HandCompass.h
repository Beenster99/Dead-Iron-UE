// The hand compass (Docs/Ping.md, "The compass held up"): hold K (EDIKey::Compass), on foot or driving, and
// your left hand brings the pocket compass up before your eyes; let go and it goes back down. Its card floats
// and swings round to north the way a real one does, a little past and back, settling in about a second.
// Plain C++17, no Unreal types: the numbers the game (Compass/DIHandCompass) and SimTest/Compass share.
//
// The person, 16 Dec 2026: "The compass needs to be easier to use. The player should be able to hold the K key
// and an actual compass is brought up in hand so that we can just look at the compass. This should be accessible
// on foot and also while driving."
//
// Bearings are the paper map's and the HUD card's (UI/DIHUD DrawCompass): degrees clockwise from north, north
// along Unreal's -Y, so an Unreal yaw of 0 (+X) is a bearing of 090.
#pragma once

namespace DeadIronCompass
{
// A bearing (0 <= b < 360) from an Unreal yaw (degrees).
double BearingOfYaw(double Yaw);
// An angle brought into (-180, 180] (degrees): the short way round.
double Wrap180(double Deg);

// The card's swing: a damped spring turning it toward where north is in its case. Liquid-damped as a
// prismatic compass's card is: it goes a little past (under a fifth) and comes back, near enough still
// (within 2 degrees) in about a second and a half after a quarter turn.
struct FCardSwing
{
	static constexpr double Omega = 6.0;   // its natural turn rate (rad/s)
	static constexpr double Zeta = 0.5;    // its damping (1 would never go past)
	// How far it is off north when the compass is first brought up (degrees), so it is seen to swing round.
	static constexpr double StartOff = 35.0;

	double Angle = 0.0;   // the card's turn in its case (degrees, clockwise seen from above)
	double Rate = 0.0;    // degrees/s
	bool bSet = false;

	// Want: where north is in the case now (degrees, clockwise from the lubber mark). The first step after
	// Reset starts StartOff from it.
	void Step(double Want, double Dt);
	void Reset() { bSet = false; Rate = 0.0; }
};

// Bringing it up and putting it down: 0 down out of sight, 1 up before the eyes.
struct FRaise
{
	static constexpr double UpTime = 0.28;     // s, from down to up
	static constexpr double DownTime = 0.22;   // s, back down
	double Up = 0.0;
	void Step(bool bHeld, double Dt);
	// Eased (smooth at both ends) for the place.
	double Eased() const;
	bool Shown() const { return Up > 0.0; }
	bool Ready() const { return Up >= 1.0; }
};

// Where the compass's middle is and how it is turned, in a frame (cm and degrees): x ahead, y right, z up,
// Pitch tipping its face (+z) back toward the eye (an Unreal pitch, nose up), Roll about its own x.
struct FHeld
{
	double X = 0.0, Y = 0.0, Z = 0.0;
	double Pitch = 0.0, Yaw = 0.0, Roll = 0.0;
};
// Seen from your own eyes, in the camera's frame: held low, a little left (it is in the left hand), its face
// tipped up to you, north (its lubber mark) away from you. Up: FRaise::Eased(). Fov: the camera's field of view
// (degrees; the cab's 80 by default, the walker's 90, 50 to 130 with Settings > Graphics > Field of view): held
// nearer in a wide view and further in a narrow one, so it is the same size in the same place on the screen
// (never nearer than MinAhead, clear of the near clip plane).
FHeld InView(double Up, double Fov = 80.0);
constexpr double MinAhead = 17.0;
// As the others see you, in your body frame at your eye: held in front of your chest, looked down at.
FHeld InFront(double Up);
// The compass's radius (cm): the model's case (Tools/tools/blender_hand_tools.py build_compass_case).
constexpr double Radius = 2.9;
} // namespace DeadIronCompass
