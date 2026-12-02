// The player avatar's skeleton as the pose code sees it (Docs/Avatar.md). Plain C++17, no Unreal types:
// SimTest/Avatar reads it from Data/Avatar/avatar.json (Tools/avatar/blender_avatar.py writes it), the
// game builds it from the imported mesh's own reference pose (Avatar/DIAvatarComponent), so the poses
// always fit the mesh that is drawn, and a MetaHuman on the same (UE5 mannequin) bone names would too.
//
// His body frame: centimetres, x forward, y to his right, z up, origin on the ground between his feet.
#pragma once

#include <string>
#include <vector>

#include "Vehicle/VecMath.h"

namespace DeadIronAvatar
{
using DeadIronSim::Quat;
using DeadIronSim::V3;

struct FBody
{
	std::vector<std::string> Name;
	std::vector<int> Parent;   // -1 for the root; every parent comes before its children
	std::vector<V3> Rest;      // where each bone turns (its head), rest pose, body frame
	V3 Eye = V3(10.0, 0.0, 168.3);   // midway between his eyes, rest pose

	int Find(const std::string& Bone) const;
	int Num() const { return static_cast<int>(Name.size()); }
	// Has every bone the pose needs (Why: the first missing one).
	bool Valid(std::string* Why = nullptr) const;
	// The rest pose's height of the eye and of the top of his head's bone.
	double Height() const;
};

// Bones the pose drives, by the UE5 mannequin's names.
extern const char* const NeededBones[];

// How much smaller than the model he is drawn and posed: the model is 1.81 m, he plays 1.68 m (0.5.2 co-op:
// "make avatar a bit shorter"; 2 Dec 2026, the vehicle rebuild: smaller again, so he sits under the Scout's
// roof at its original height rather than the roof being raised for him). Read into the rest bones and eye; Avatar/DIAvatarComponent finds the mesh's
// scale from them, so the mesh shrinks with him. The camera stands at his eye (Game/DICharacter's Eyes).
constexpr double BodyScale = 0.93;
// The size he was when the tools' holds and views were made (Sim/Avatar/ToolGrip; SimTest/Avatar/grip_test):
// his hands keep that size (a handle is as thick as it is), and a tool held before his eyes comes in with his
// reach.
constexpr double ToolsMadeFor = 0.97;

bool ReadAvatarFile(const std::string& Path, FBody& Out, std::string* Error = nullptr);

// Small maths on top of VecMath (Hamilton quaternions, as Unreal's FQuat: A * B turns by B, then A).
Quat Mul(const Quat& A, const Quat& B);
V3 Rotate(const Quat& Q, const V3& V);
Quat Inverse(const Quat& Q);
// The turn that takes the frame (DirA, a second direction RefA) onto (DirB, RefB). The second
// directions need not be square to the first: only their parts across it count.
Quat Align(const V3& DirA, const V3& RefA, const V3& DirB, const V3& RefB);
Quat AxisAngle(const V3& Axis, double Radians);
Quat Slerp(const Quat& A, const Quat& B, double T);
// The part of Q that turns about Axis (unit): swing-twist decomposition.
Quat TwistAbout(const Quat& Q, const V3& Axis);
// V less its part along Axis (unit), made unit; Fallback if that leaves nothing.
V3 Across(const V3& V, const V3& Axis, const V3& Fallback);
double AngleBetween(const V3& A, const V3& B);
} // namespace DeadIronAvatar
