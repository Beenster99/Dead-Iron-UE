// The thrown rider (Docs/Bikes.md "Rider and crashes (M3)"): the avatar as a ragdoll made in code, so it needs no
// physics asset made in the editor and is the same on every machine from the same start. Plain C++17, no Unreal
// types: SimTest/Avatar/ragdoll_test checks it.
//
// His main joints are points (pelvis, chest, neck, head and its crown, shoulders, elbows, hands, hips, knees, ankles,
// the balls of his feet) held at their bones' lengths by stiff links, with braces across his chest and hips and
// between them so his trunk keeps its shape, and stops that keep an elbow or a knee from folding right shut. Each point
// falls under gravity, drags a little in the air, and meets the ground (its height and slope under it, from the game)
// with friction: thrown off a bike he tumbles, slides and comes to rest by himself. Verlet steps (4 a frame), the links
// solved 10 times a step, as Jakobsen's (2001) cloth and ragdolls.
//
// Out: the same pose the posed body takes (FPose: each bone's turn from rest and its joint, in the world frame given
// at the start, cm), so the game draws it as it draws him walking or riding.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "Avatar/AvatarPose.h"

namespace DeadIronAvatar
{
// The ground under a point (world cm, z up): its height there and which way its face points (unit). False: nothing
// under it (he keeps falling).
using FGroundAt = std::function<bool(double X, double Y, double& Z, V3& Normal)>;

class FRagdoll
{
public:
	explicit FRagdoll(const FBody& InBody);
	bool Ok() const { return bOk; }

	// Thrown from a pose: Pose is in his body frame, laid in the world by (Origin, Turn); Velocity (cm/s, world) the
	// speed he leaves at, Spin (rad/s, world) how fast he tumbles about his middle.
	void Start(const FPose& Pose, const V3& Origin, const Quat& Turn, const V3& Velocity, const V3& Spin);
	void Step(double Dt, const FGroundAt& Ground);
	// The pose now, in the world frame (Origin zero, no turn): each bone's turn from rest and its joint.
	void PoseOut(FPose& Out) const;

	// Where his pelvis is (world cm), how fast his fastest point moves (cm/s), and whether he has come to rest (every
	// point slower than RestSpeed for RestFor seconds).
	V3 Pelvis() const;
	double FastestNow() const { return Fastest; }
	bool AtRest() const { return StillFor >= RestFor; }
	double Time() const { return Age; }

	static constexpr double Gravity = 981.0;   // cm/s^2
	static constexpr double RestSpeed = 25.0, RestFor = 0.6;
	static constexpr int Substeps = 4, Iterations = 10;

	struct FPoint
	{
		int Bone = -1;     // the bone whose joint it is (-1: a tip, Tip off its Bone's joint in the rest pose)
		V3 Tip;
		double Radius = 6.0;
		V3 At, Was;        // now and last step (Verlet)
	};
	struct FLink
	{
		int A = 0, B = 0;
		double Length = 0.0;
		bool bOnlyApart = false;   // a stop: pushes apart when nearer than Length, never pulls
	};
	const std::vector<FPoint>& Points() const { return P; }
	const std::vector<FLink>& Links() const { return L; }

private:
	const FBody& Body_;
	bool bOk = false;
	std::vector<FPoint> P;
	std::vector<FLink> L;
	// Each driven bone: the point at its joint, the one it points to, and (trunk and head) the pair across it.
	struct FAim
	{
		int Bone = -1, From = -1, To = -1, SideA = -1, SideB = -1;
		int RefBone = -1;   // (limbs) the bone whose turn carries its twist
	};
	std::vector<FAim> Aims;
	std::vector<int> PointOf;   // per bone: its point, or -1
	double Age = 0.0, StillFor = 0.0, Fastest = 0.0;
	bool bStarted = false;
	double FirstH = 0.0;   // the substep the start's speeds were set for (0 once the first Step has rescaled them)
	// The ground under each point this frame: a plane through (x, y, Z) facing N.
	struct FUnder
	{
		bool bHit = false;
		double Z = 0.0;
		V3 N = V3(0.0, 0.0, 1.0);
	};
	std::vector<FUnder> Under;

	int Add(const char* Bone, double Radius);
	int AddTip(const char* Bone, const V3& Tip, double Radius);
	void Link(int A, int B, bool bOnlyApart = false, double Scale = 1.0);
	V3 RestOf(int Point) const;
	void Solve();
	void Collide(double H);
};
} // namespace DeadIronAvatar
