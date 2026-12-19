#include "Avatar/Ragdoll.h"

#include <algorithm>
#include <cmath>

namespace DeadIronAvatar
{
namespace
{
const double AirKeep = 0.9995;      // of a point's speed kept each step in the air
const double GroundGrip = 0.45;     // of its sliding taken off each step on the ground (cloth, a jacket and boots on turf)
const double GroundStick = 0.25;    // cm a step: slower than that on the ground and it stops dead (static friction)
const double MaxDt = 0.05;
} // namespace

FRagdoll::FRagdoll(const FBody& InBody) : Body_(InBody)
{
	PointOf.assign(Body_.Num(), -1);
	const int Pelvis = Add("pelvis", 12.0), Chest = Add("spine_03", 13.0), Neck = Add("neck_01", 8.0), Head = Add("head", 9.0);
	const int Crown = AddTip("head", V3(0.5, 0.0, 18.0) * BodyScale, 10.0);
	int Sh[2], El[2], Ha[2], Hi[2], Kn[2], An[2], Ba[2];
	for (int s = 0; s < 2; ++s)
	{
		const std::string S = s ? "_r" : "_l";
		Sh[s] = Add(("upperarm" + S).c_str(), 6.0);
		El[s] = Add(("lowerarm" + S).c_str(), 5.0);
		Ha[s] = Add(("hand" + S).c_str(), 5.0);
		Hi[s] = Add(("thigh" + S).c_str(), 8.0);
		Kn[s] = Add(("calf" + S).c_str(), 6.0);
		An[s] = Add(("foot" + S).c_str(), 5.0);
		Ba[s] = Add(("ball" + S).c_str(), 4.0);
	}
	for (const FPoint& Q : P)
		if (Q.Bone < 0) return;
	// The spine and head.
	Link(Pelvis, Chest);
	Link(Chest, Neck);
	Link(Neck, Head);
	Link(Head, Crown);
	Link(Neck, Crown);
	Link(Chest, Crown, true, 0.85);   // (his chin doesn't fold into his chest)
	for (int s = 0; s < 2; ++s)
	{
		// Shoulders on the chest, arms; hips on the pelvis, legs; the feet rigid.
		Link(Chest, Sh[s]);
		Link(Neck, Sh[s]);
		Link(Sh[s], El[s]);
		Link(El[s], Ha[s]);
		Link(Sh[s], Ha[s], true, 0.55);   // (an elbow bends, but not right shut)
		Link(Pelvis, Hi[s]);
		Link(Chest, Hi[s]);
		Link(Hi[s], Kn[s]);
		Link(Kn[s], An[s]);
		Link(Hi[s], An[s], true, 0.45);   // (nor a knee)
		Link(An[s], Ba[s]);
		Link(Kn[s], Ba[s]);
		// The trunk's braces: shoulder to hip on each side and across.
		Link(Sh[s], Hi[s]);
		Link(Sh[s], Hi[1 - s]);
	}
	Link(Sh[0], Sh[1]);
	Link(Hi[0], Hi[1]);
	// The bones it turns: the trunk's from the pair across it, the limbs' carried from their parent's twist (order:
	// what a bone takes its twist from comes before it).
	auto Aim = [&](const char* Bone, int From, int To, int SideA, int SideB, const char* Ref) {
		FAim A;
		A.Bone = Body_.Find(Bone);
		A.From = From;
		A.To = To;
		A.SideA = SideA;
		A.SideB = SideB;
		A.RefBone = Ref ? Body_.Find(Ref) : -1;
		Aims.push_back(A);
	};
	Aim("pelvis", Pelvis, Chest, Hi[0], Hi[1], nullptr);
	Aim("spine_03", Chest, Neck, Sh[0], Sh[1], nullptr);
	Aim("head", Head, Crown, -1, -1, "spine_03");
	for (int s = 0; s < 2; ++s)
	{
		const std::string S = s ? "_r" : "_l";
		Aim(("upperarm" + S).c_str(), Sh[s], El[s], -1, -1, "spine_03");
		Aim(("lowerarm" + S).c_str(), El[s], Ha[s], -1, -1, ("upperarm" + S).c_str());
		Aim(("thigh" + S).c_str(), Hi[s], Kn[s], -1, -1, "pelvis");
		Aim(("calf" + S).c_str(), Kn[s], An[s], -1, -1, ("thigh" + S).c_str());
		Aim(("foot" + S).c_str(), An[s], Ba[s], -1, -1, ("calf" + S).c_str());
	}
	for (const FAim& A : Aims)
		if (A.Bone < 0) return;
	bOk = true;
}

int FRagdoll::Add(const char* Bone, double Radius)
{
	FPoint Q;
	Q.Bone = Body_.Find(Bone);
	Q.Radius = Radius;
	P.push_back(Q);
	if (Q.Bone >= 0) PointOf[Q.Bone] = int(P.size()) - 1;
	return int(P.size()) - 1;
}

int FRagdoll::AddTip(const char* Bone, const V3& Tip, double Radius)
{
	FPoint Q;
	Q.Bone = Body_.Find(Bone);
	Q.Tip = Tip;
	Q.Radius = Radius;
	P.push_back(Q);
	return int(P.size()) - 1;
}

V3 FRagdoll::RestOf(int I) const
{
	const FPoint& Q = P[I];
	const V3 J = Body_.Rest[Q.Bone];
	return PointOf[Q.Bone] == I ? J : J + Q.Tip;
}

void FRagdoll::Link(int A, int B, bool bOnlyApart, double Scale)
{
	FLink K;
	K.A = A;
	K.B = B;
	K.Length = (RestOf(A) - RestOf(B)).Length() * Scale;
	K.bOnlyApart = bOnlyApart;
	L.push_back(K);
}

void FRagdoll::Start(const FPose& Pose, const V3& Origin, const Quat& Turn, const V3& Velocity, const V3& Spin)
{
	if (!bOk || int(Pose.Pos.size()) != Body_.Num()) return;
	V3 Mid;
	for (size_t I = 0; I < P.size(); ++I)
	{
		FPoint& Q = P[I];
		const V3 Local = PointOf[Q.Bone] == int(I) ? Pose.Pos[Q.Bone] : Pose.Pos[Q.Bone] + Rotate(Pose.W[Q.Bone], Q.Tip);
		Q.At = Origin + Rotate(Turn, Local);
		Mid += Q.At;
	}
	Mid = Mid * (1.0 / double(P.size()));
	// (Each point's speed: the body's, and its tumble about his middle. Kept in Was as the step before, at 60 a second
	// a substep's worth; the first Step puts it at its own.)
	for (FPoint& Q : P)
	{
		const V3 V = Velocity + Spin.Cross(Q.At - Mid);
		Q.Was = Q.At - V * (1.0 / (60.0 * Substeps));
	}
	Age = StillFor = 0.0;
	Fastest = Velocity.Length();
	bStarted = true;
	FirstH = 1.0 / (60.0 * Substeps);
}

void FRagdoll::Step(double Dt, const FGroundAt& Ground)
{
	if (!bOk || !bStarted) return;
	Dt = std::min(Dt, MaxDt);
	if (Dt <= 0.0) return;
	const double H = Dt / Substeps;
	if (FirstH > 0.0)
	{
		// (The start's speeds, put at this step's length.)
		for (FPoint& Q : P) Q.Was = Q.At - (Q.At - Q.Was) * (H / FirstH);
		FirstH = 0.0;
	}
	// The ground under each point, once a frame: a plane through where it stands, for its substeps.
	Under.resize(P.size());
	for (size_t I = 0; I < P.size(); ++I)
	{
		FUnder& U = Under[I];
		U.bHit = Ground && Ground(P[I].At.x, P[I].At.y, U.Z, U.N);
		if (U.bHit) U.N = U.N.Normalized();
	}
	Fastest = 0.0;
	for (int S = 0; S < Substeps; ++S)
	{
		for (FPoint& Q : P)
		{
			const V3 V = (Q.At - Q.Was) * AirKeep;
			Q.Was = Q.At;
			Q.At = Q.At + V + V3(0.0, 0.0, -Gravity * H * H);
		}
		for (int K = 0; K < Iterations; ++K)
		{
			Solve();
			Collide(H);
		}
	}
	for (const FPoint& Q : P) Fastest = std::max(Fastest, (Q.At - Q.Was).Length() / H);
	Age += Dt;
	StillFor = Fastest < RestSpeed ? StillFor + Dt : 0.0;
}

void FRagdoll::Solve()
{
	for (const FLink& K : L)
	{
		V3& A = P[K.A].At;
		V3& B = P[K.B].At;
		const V3 D = B - A;
		const double Len = D.Length();
		if (Len < 1e-6) continue;
		if (K.bOnlyApart && Len >= K.Length) continue;
		const V3 Fix = D * (0.5 * (Len - K.Length) / Len);
		A += Fix;
		B -= Fix;
	}
}

void FRagdoll::Collide(double H)
{
	(void)H;
	for (size_t I = 0; I < P.size(); ++I)
	{
		const FUnder& U = Under[I];
		if (!U.bHit) continue;
		FPoint& Q = P[I];
		const V3 G(Q.At.x, Q.At.y, U.Z);
		const double Above = (Q.At - G).Dot(U.N);
		if (Above >= Q.Radius) continue;
		// Out of the ground along its face, the speed into it gone (no bounce), the slide along it gripped.
		Q.At += U.N * (Q.Radius - Above);
		const V3 Move = Q.At - Q.Was;
		const double Into = Move.Dot(U.N);
		const V3 Slide = Move - U.N * Into;
		const double Sl = Slide.Length();
		V3 Keep = Sl < GroundStick ? V3() : Slide * (1.0 - GroundGrip);
		Q.Was = Q.At - Keep - U.N * std::max(Into, 0.0);
	}
}

V3 FRagdoll::Pelvis() const { return P.empty() ? V3() : P[0].At; }

void FRagdoll::PoseOut(FPose& Out) const
{
	const int N = Body_.Num();
	Out.W.assign(N, Quat());
	Out.Pos.assign(N, V3());
	std::vector<char> Done(N, 0);
	const V3 Forward(1.0, 0.0, 0.0), Up(0.0, 0.0, 1.0);
	for (const FAim& A : Aims)
	{
		const V3 RestDir = RestOf(A.To) - RestOf(A.From), NowDir = P[A.To].At - P[A.From].At;
		Quat W;
		if (A.SideA >= 0)
			W = Align(RestDir, RestOf(A.SideB) - RestOf(A.SideA), NowDir, P[A.SideB].At - P[A.SideA].At);
		else
		{
			// (The twist its parent carries: a rest direction square to it, turned as the parent is.)
			const V3 Ref = std::fabs(RestDir.Normalized().Dot(Forward)) > 0.8 ? Up : Forward;
			W = Align(RestDir, Ref, NowDir, Rotate(Out.W[A.RefBone], Ref));
		}
		Out.W[A.Bone] = W;
		Done[A.Bone] = 1;
	}
	const int Pelvis = Body_.Find("pelvis"), Chest = Body_.Find("spine_03"), Head = Body_.Find("head");
	auto Between = [&](const char* Bone, int From, int To, double T) {
		const int B = Body_.Find(Bone);
		if (B >= 0 && !Done[B])
		{
			Out.W[B] = Slerp(Out.W[From], Out.W[To], T);
			Done[B] = 1;
		}
	};
	Between("spine_01", Pelvis, Chest, 1.0 / 3.0);
	Between("spine_02", Pelvis, Chest, 2.0 / 3.0);
	Between("spine_04", Chest, Head, 0.15);
	Between("spine_05", Chest, Head, 0.3);
	Between("neck_01", Chest, Head, 0.5);
	Between("neck_02", Chest, Head, 0.75);
	// Every bone in order (parents first): its joint at its point, or carried by its parent; the rest turn as their parent.
	// The short chains between points (spine_01-02 under the chest, spine_04-05 and neck_02 under the head, a collarbone
	// under its shoulder) are bent to reach the next point, so no bone stretches: a few passes of cyclic coordinate
	// descent over their turns (the points' own turns stay as aimed).
	std::vector<char> Claimed(N, 0);
	std::vector<int> Chain;
	auto Place = [&](int B) {
		const int Pa = Body_.Parent[B];
		if (Pa >= 0) Out.Pos[B] = Out.Pos[Pa] + Rotate(Out.W[Pa], Body_.Rest[B] - Body_.Rest[Pa]);
	};
	for (int B = 0; B < N; ++B)
	{
		const int Pa = Body_.Parent[B];
		if (!Done[B]) Out.W[B] = Pa >= 0 ? Out.W[Pa] : Out.W[Pelvis];
		if (Pa < 0) Out.Pos[B] = P[0].At - Rotate(Out.W[Pelvis], Body_.Rest[Pelvis] - Body_.Rest[B]);
		else if (PointOf[B] < 0) Place(B);
		else
		{
			// The bones between this point and the one (or a chain already bent) above it.
			Chain.clear();
			for (int C = Pa; C >= 0 && PointOf[C] < 0 && !Claimed[C] && Body_.Parent[C] >= 0; C = Body_.Parent[C])
				Chain.insert(Chain.begin(), C);
			const V3 T = P[PointOf[B]].At;
			if (!Chain.empty())
			{
				for (int C : Chain) Claimed[C] = 1;
				for (int Pass = 0; Pass < 6; ++Pass)
					for (int I = int(Chain.size()) - 1; I >= 0; --I)
					{
						Place(B);
						const V3 J = Out.Pos[Chain[I]], E = Out.Pos[B] - J, Want = T - J;
						const V3 Ax = E.Cross(Want);
						const double Sin = Ax.Length(), Cos = E.Dot(Want);
						if (Sin < 1e-9) continue;
						const Quat Q = AxisAngle(Ax * (1.0 / Sin), std::atan2(Sin, Cos));
						for (size_t K = size_t(I); K < Chain.size(); ++K)
						{
							Out.W[Chain[K]] = Mul(Q, Out.W[Chain[K]]);
							if (K + 1 < Chain.size()) Place(Chain[K + 1]);
						}
					}
			}
			Out.Pos[B] = T;
		}
	}
	Out.Eye = Out.Pos[Head] + Rotate(Out.W[Head], Body_.Eye - Body_.Rest[Head]);
	Out.HandMiss[0] = Out.HandMiss[1] = Out.FootMiss[0] = Out.FootMiss[1] = 0.0;
}
} // namespace DeadIronAvatar
