// The player avatar's pose, made in code each frame (Docs/Avatar.md): no animation assets, so it is the
// same on every machine from what each already has of a player (their speed, their look, their crouch,
// the truck they sit in and her controls, the tool in their hand), and SimTest/Avatar checks it.
//
//   On foot: a walk or run whose stride, step rate and lift follow the speed (feet planted while they
//   bear: they move back under him at his own speed), the arms swinging against the legs (bent when
//   running), a lean into the pace, a crouch that bends the knees until his eye is at the camera's
//   height, the feet on uneven ground (each lowered or raised to the ground under it), and tucked legs
//   in the air. The head, neck and upper back share the look up and down.
//   Seated: his eye at the cab's eye, the seat's lean back, both hands on what FCabHands gives them
//   (the wheel's rim, a lever, a switch) and both feet on the pedals.
//   Hands: either hand can be given a target (a tool's grip, a wheel's rim): two-bone IK with the elbow
//   kept down and out (a hinge, never a twist), the wrist turned to the target's fingers and palm with
//   half its twist in the forearm's twist bone, and the fingers curled to the grip.
//
// The pose is each bone's turn from its rest (W, in the body frame: the bone's turn in the mesh is
// W times its rest turn) and its joint's place. Body frame: AvatarBody.h.
#pragma once

#include <vector>

#include "Avatar/AvatarBody.h"

namespace DeadIronAvatar
{
// Where a hand should be: At is the middle of the palm (what it holds), Fingers the way the straight
// fingers would point, Palm the way the palm faces, Grip how far the fingers close (0 open, 1 a fist).
struct FHandTarget
{
	bool bOn = false;
	V3 At;
	V3 Fingers = V3(1, 0, 0);
	V3 Palm = V3(0, 0, -1);
	double Grip = 0.8;
	// A handle to close round (Docs/Avatar.md "Tool grips"; 0 Half: none, the fingers closed by Grip). Its
	// cross-section is a rounded rectangle about Mid, square to Along (the way the hand's thumb side lies
	// along it): Half deep under the palm (Palm faces into it), Wide across, its corners Round (a round
	// handle: all three its radius). The palm presses on it at At; Fingers is then worked out (the fingers
	// go round it one way, the thumb the other).
	V3 Mid, Along = V3(0, 0, 1);
	double Half = 0.0, Wide = 0.0, Round = 0.0;
	// A trigger in front of it: the first and second fingers close round it and the trigger together, the
	// outline Fore longer across toward ForeDir (a spray gun's two-finger trigger).
	double Fore = 0.0;
	V3 ForeDir = V3(1, 0, 0);
};

struct FAvatarIn
{
	double Dt = 1.0 / 60.0;
	// On foot.
	V3 Velocity;               // cm/s, body frame (x forward, y right)
	bool bInAir = false;
	double EyeHeight = 156.0;  // where his eye should be above the ground (the camera's), cm
	double GroundL = 0.0, GroundR = 0.0;   // the ground under each foot, cm above his origin's
	// Both: where he looks, degrees from straight ahead (pitch + up, yaw + right, relative to his body).
	double LookPitch = 0.0, LookYaw = 0.0;
	// Seated: hands and feet are given relative to his eye (body frame axes), and he leans back.
	bool bSeated = false;
	FHandTarget Hand[2];       // [0] left, [1] right; on foot in the body frame, seated relative to the eye
	V3 Foot[2];                // seated: each ankle, relative to the eye
	// Seated: Foot's z is the ankle's height (her floor's and the ankle's), y its side, x a pedal's push
	// forward: the heel goes as far forward of his hip as a comfortable knee lets it.
	bool bFeetOnFloor = true;
	// Seated: her seat's cushion, cm below his eye (0: not known). Her eye is often lower over the cushion
	// than a sitting man's (Dead Iron's drivers sit forward, low behind the wheel): he leans forward from
	// the hips, back kept straight and face level, until his seat is on her cushion (at most MaxSeatLean).
	double SeatBelowEye = 0.0;
	// Seated, hands given: 0 the elbows down and out (a wheel, a tool) .. 1 up and out, level with the bars (a motocross
	// rider's attack position: Docs/Bikes.md "Rider and crashes (M3)").
	double ElbowsUp = 0.0;
	// On foot: how far his eye is forward of where it stands (cm; the player leaning in over an engine
	// bay or a wheel, DICharacter Lean): he bends from the hips until it is there (at most MaxReachLean).
	double EyeForward = 0.0;
	// On foot: leaning on a vehicle to push her (Docs/Push.md), 0 none .. 1 shoving hard: he leans into her from
	// the hips (up to PushLeanDeg), one foot set back to drive from; his hands go on her by their targets.
	double PushLean = 0.0;
	// Lying on his back (Docs/Lie.md): his head the way he faces, his face up, his eye EyeHeight over the
	// ground (the camera's) and his feet back along the floor behind him; his back on what is LieBack over
	// the ground (0: the floor; a creeper's pad), his heels on the floor. LookPitch is the look's (+ up from
	// the floor's level); moving (Velocity) he shuffles his heels. Hand targets are in his body frame as on foot.
	bool bLying = false;
	double LieBack = 0.0;
};

struct FPose
{
	std::vector<Quat> W;   // per bone: its turn from rest, body frame
	std::vector<V3> Pos;   // per bone: its joint, body frame
	V3 Eye;                // his eye, body frame
	// The hands as solved: how far each palm ended from its target (cm; 0 when not given one).
	double HandMiss[2] = {0.0, 0.0};
	double FootMiss[2] = {0.0, 0.0};
};

class FPoser
{
public:
	explicit FPoser(const FBody& InBody);
	bool Ok() const { return bOk; }
	const FBody& Body() const { return Body_; }
	void Step(const FAvatarIn& In, FPose& Out);

	// The gait's phase (0..1 a cycle of two steps) and how far each foot is through it.
	double Phase = 0.0;
	// Limbs' lengths (cm), from the rest pose.
	double UpperArm = 0, ForeArm = 0, Thigh = 0, Shin = 0;
	// Seated: how far his seat bones sit under his pelvis's joint (cm), the most he leans forward to sit on
	// her cushion (degrees), and the lean he took this frame. On foot, leaning in (EyeForward): the most he
	// bends from the hips, and the bend he took this frame.
	static constexpr double PelvisOverSeat = 11.0, MaxSeatLean = 55.0, MaxReachLean = 70.0;
	// Pushing (PushLean 1): how far he leans in, degrees, and how far back his back foot goes (cm).
	static constexpr double PushLeanDeg = 26.0, PushFootBack = 30.0;
	double SeatLean = 0.0, ReachLean = 0.0;
	// The palm's middle from the wrist, along the fingers and out of the palm (cm). Round a handle the palm's
	// skin is PalmSkin out of its bones (Docs/Avatar.md "Tool grips").
	double PalmAlong = 0, PalmOut = 2.2;
	static constexpr double PalmSkin = 1.3;
	// How far a handle slants across the palm from square to the fingers (degrees): the palm's crease runs
	// from the first finger's root to the heel of the hand (SimTest/Avatar/grip_test).
	static constexpr double HoldSlant = 25.0;
	// Each finger's half thickness round a handle (cm): thumb, index, middle, ring, little.
	static constexpr double FingerHalf[5] = {1.0, 0.85, 0.85, 0.8, 0.72};
	// The fingers' joints as last posed round a handle: [side][finger][joint 1..3 and the tip] (SimTest).
	V3 Wrapped[2][5][4];
	bool bWrapped[2] = {false, false};

private:
	FBody Body_;
	bool bOk = false;
	// Bones, by role.
	int Root = -1, Pelvis = -1, Head = -1;
	std::vector<int> Spine;          // spine_01.., neck_01.. (pelvis's children up to the head)
	std::vector<double> PitchShare;  // of the look, per Spine entry (and the head last)
	int Clav[2], Upper[2], Lower[2], Twist[2], Hand[2], Thigh_[2], Calf[2], Foot[2], Ball[2];
	int Finger[2][5][4];             // [side][thumb, index, middle, ring, pinky][metacarpal, 01, 02, 03]
	// Rest frames.
	V3 HandDir[2], HandPalm[2];      // along the hand, out of the palm
	V3 ThumbDir[2];
	double ThumbSide[2] = {1.0, 1.0};   // +1 when the thumb's side of the hand is HandDir x HandPalm
	double HoldOut[2] = {0.0, 0.0};     // round a handle, the palm's middle out of its bones (0: PalmOut)
	V3 FootDir[2];
	double AnkleHeight[2] = {8.5, 8.5};
	// Smoothing.
	bool bFirst = true;
	double Drop = 0.0, Lean = 0.0, Hinge = 0.0, AirTuck = 0.0, Speed = 0.0;
	double HandBlend[2] = {0, 0};
	V3 HandAt[2], HandFingers[2], HandPalmS[2];
	double HandGrip[2] = {0.3, 0.3};
	V3 FootAt[2];
	V3 LastDir = V3(1, 0, 0);
	bool bWasSeated = false;
	bool bWasLying = false;
	// Lying: the turn from a standing man's pose to lying on his back, head forward (his up to our forward,
	// his face to our up), about his rest eye, which goes to the camera.
	static Quat LieTurn();
	// Lying: how far his back's and his skull's joints lie over what he lies on (cm), and the lift this frame.
	static constexpr double BackOverJoint = 11.0, SkullOverJoint = 9.5;
	double LieLift = 0.0;
	void LieLegsAndArms(FPose& P, std::vector<char>& Set, const FAvatarIn& In, double Dt, V3 Wrist[2], V3 Fingers[2], V3 Palm[2], double Grip[2], V3 Pole[2]);

	void Fk(FPose& P, std::vector<char>& Set, int Bone, const Quat& Local) const;
	void SolveArm(FPose& P, std::vector<char>& Set, int Side, const V3& Wrist, const V3& Fingers, const V3& Palm, double Grip, const V3& Pole, const V3* PalmAt);
	void SolveLeg(FPose& P, std::vector<char>& Set, int Side, const V3& Ankle, const V3& FootFwd, const V3& Pole, double ToeBend);
	void Fingers(FPose& P, std::vector<char>& Set, int Side, double Grip);
	void WrapFingers(FPose& P, std::vector<char>& Set, int Side, const FHandTarget& T, const V3& Mid);
	V3 WristFor(int Side, const V3& At, const V3& Fingers, const V3& Palm) const;
	void Spine_(FPose& P, std::vector<char>& Set, const FAvatarIn& In, double PelvisDrop, double LeanDeg, double Bob, double Sway, double TwistDeg);
};
} // namespace DeadIronAvatar
