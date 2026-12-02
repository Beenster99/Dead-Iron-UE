// Docs/Avatar.md. The avatar's skeleton and its small maths (AvatarBody.h).
#include "Avatar/AvatarBody.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronAvatar
{
const char* const NeededBones[] = {
	"root", "pelvis", "spine_01", "spine_02", "spine_03", "neck_01", "head",
	"clavicle_l", "upperarm_l", "lowerarm_l", "hand_l", "clavicle_r", "upperarm_r", "lowerarm_r", "hand_r",
	"index_01_l", "middle_01_l", "pinky_01_l", "thumb_01_l", "index_01_r", "middle_01_r", "pinky_01_r", "thumb_01_r",
	"thigh_l", "calf_l", "foot_l", "ball_l", "thigh_r", "calf_r", "foot_r", "ball_r", nullptr};

int FBody::Find(const std::string& Bone) const
{
	for (size_t i = 0; i < Name.size(); ++i)
		if (Name[i] == Bone) return static_cast<int>(i);
	return -1;
}

bool FBody::Valid(std::string* Why) const
{
	for (int i = 0; NeededBones[i]; ++i)
		if (Find(NeededBones[i]) < 0)
		{
			if (Why) *Why = std::string("no bone ") + NeededBones[i];
			return false;
		}
	for (size_t i = 0; i < Parent.size(); ++i)
		if (Parent[i] >= static_cast<int>(i))
		{
			if (Why) *Why = "bone " + Name[i] + " comes before its parent";
			return false;
		}
	return true;
}

double FBody::Height() const
{
	const int H = Find("head");
	return H < 0 ? 0.0 : std::max(Eye.z, Rest[H].z);
}

bool ReadAvatarFile(const std::string& Path, FBody& Out, std::string* Error)
{
	DeadIronSim::Json J;
	if (!DeadIronSim::Json::ParseFile(Path, J, Error)) return false;
	const DeadIronSim::Json* Bones = J.Get("bones");
	if (!Bones || !Bones->IsArray())
	{
		if (Error) *Error = "no bones";
		return false;
	}
	Out = FBody();
	for (const DeadIronSim::Json& B : Bones->A)
	{
		const DeadIronSim::Json* H = B.Get("head");
		Out.Name.push_back(B.Str("name"));
		Out.Rest.push_back(H ? V3(H->At(0), H->At(1), H->At(2)) * BodyScale : V3());
		Out.Parent.push_back(Out.Find(B.Str("parent")));
	}
	if (const DeadIronSim::Json* E = J.Get("eye"); E && E->Size() >= 3) Out.Eye = V3(E->At(0), E->At(1), E->At(2)) * BodyScale;
	// His hands keep the size the tools' holds were made for (ToolsMadeFor): each bone below a wrist stands
	// off it as far as it did then.
	for (const char* W : {"hand_l", "hand_r"})
	{
		const int Hw = Out.Find(W);
		if (Hw < 0) continue;
		for (size_t i = 0; i < Out.Rest.size(); ++i)
		{
			int Up = Out.Parent[i];
			while (Up >= 0 && Up != Hw) Up = Out.Parent[Up];
			if (Up == Hw) Out.Rest[i] = Out.Rest[Hw] + (Out.Rest[i] - Out.Rest[Hw]) * (ToolsMadeFor / BodyScale);
		}
	}
	return Out.Valid(Error);
}

Quat Mul(const Quat& A, const Quat& B) { return DeadIronSim::Quat::Mul(A, B); }

V3 Rotate(const Quat& Q, const V3& V) { return V.Rotated(Q); }

Quat Inverse(const Quat& Q) { return Q.Conjugate(); }

namespace
{
// A turn from a proper rotation matrix given by its columns.
Quat FromColumns(const V3& X, const V3& Y, const V3& Z)
{
	const double m00 = X.x, m10 = X.y, m20 = X.z;
	const double m01 = Y.x, m11 = Y.y, m21 = Y.z;
	const double m02 = Z.x, m12 = Z.y, m22 = Z.z;
	const double Tr = m00 + m11 + m22;
	Quat Q;
	if (Tr > 0.0)
	{
		const double S = std::sqrt(Tr + 1.0) * 2.0;
		Q = Quat((m21 - m12) / S, (m02 - m20) / S, (m10 - m01) / S, 0.25 * S);
	}
	else if (m00 > m11 && m00 > m22)
	{
		const double S = std::sqrt(1.0 + m00 - m11 - m22) * 2.0;
		Q = Quat(0.25 * S, (m01 + m10) / S, (m02 + m20) / S, (m21 - m12) / S);
	}
	else if (m11 > m22)
	{
		const double S = std::sqrt(1.0 + m11 - m00 - m22) * 2.0;
		Q = Quat((m01 + m10) / S, 0.25 * S, (m12 + m21) / S, (m02 - m20) / S);
	}
	else
	{
		const double S = std::sqrt(1.0 + m22 - m00 - m11) * 2.0;
		Q = Quat((m02 + m20) / S, (m12 + m21) / S, 0.25 * S, (m10 - m01) / S);
	}
	return Q.Normalized();
}
} // namespace

V3 Across(const V3& V, const V3& Axis, const V3& Fallback)
{
	const V3 P = V - Axis * V.Dot(Axis);
	if (P.Length() < 1e-6) return Fallback;
	return P.Normalized();
}

Quat Align(const V3& DirA, const V3& RefA, const V3& DirB, const V3& RefB)
{
	const V3 Xa = DirA.Normalized(), Xb = DirB.Normalized();
	auto AnyAcross = [](const V3& X) { return std::fabs(X.z) < 0.9 ? Across(V3(0, 0, 1), X, V3(1, 0, 0)) : Across(V3(1, 0, 0), X, V3(0, 1, 0)); };
	const V3 Ya = Across(RefA, Xa, AnyAcross(Xa)), Yb = Across(RefB, Xb, AnyAcross(Xb));
	const V3 Za = Xa.Cross(Ya), Zb = Xb.Cross(Yb);
	// B = R * A, so R = B * A^T: as turns, R = QB * QA^-1.
	return Mul(FromColumns(Xb, Yb, Zb), Inverse(FromColumns(Xa, Ya, Za))).Normalized();
}

Quat AxisAngle(const V3& Axis, double Radians) { return Quat::FromAxisAngle(Axis.Normalized(), Radians); }

Quat Slerp(const Quat& A, const Quat& B0, double T)
{
	Quat B = B0;
	double C = A.x * B.x + A.y * B.y + A.z * B.z + A.w * B.w;
	if (C < 0.0)
	{
		B = Quat(-B.x, -B.y, -B.z, -B.w);
		C = -C;
	}
	if (C > 0.9995)
		return Quat(A.x + (B.x - A.x) * T, A.y + (B.y - A.y) * T, A.z + (B.z - A.z) * T, A.w + (B.w - A.w) * T).Normalized();
	const double Th = std::acos(std::min(1.0, C)), S = std::sin(Th);
	const double Wa = std::sin((1.0 - T) * Th) / S, Wb = std::sin(T * Th) / S;
	return Quat(A.x * Wa + B.x * Wb, A.y * Wa + B.y * Wb, A.z * Wa + B.z * Wb, A.w * Wa + B.w * Wb);
}

Quat TwistAbout(const Quat& Q, const V3& Axis)
{
	const V3 R(Q.x, Q.y, Q.z);
	const V3 P = Axis * R.Dot(Axis);
	const Quat T(P.x, P.y, P.z, Q.w);
	const double L = std::sqrt(T.x * T.x + T.y * T.y + T.z * T.z + T.w * T.w);
	return L < 1e-9 ? Quat() : T.Normalized();
}

double AngleBetween(const V3& A, const V3& B)
{
	const double C = A.Normalized().Dot(B.Normalized());
	return std::acos(std::max(-1.0, std::min(1.0, C)));
}
} // namespace DeadIronAvatar
