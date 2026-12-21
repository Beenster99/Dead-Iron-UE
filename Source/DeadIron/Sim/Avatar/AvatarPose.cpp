// Docs/Avatar.md. The avatar's pose in code (AvatarPose.h).
#include "Avatar/AvatarPose.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace DeadIronAvatar
{
namespace
{
constexpr double Pi = 3.14159265358979323846;
constexpr double Deg = Pi / 180.0;
const V3 Up(0, 0, 1), Fwd(1, 0, 0), Right(0, 1, 0);

double Clamp01(double X) { return std::max(0.0, std::min(1.0, X)); }
double Smooth(double T)
{
	T = Clamp01(T);
	return T * T * (3.0 - 2.0 * T);
}
double Ease(double Rate, double Dt) { return 1.0 - std::exp(-Rate * Dt); }
V3 Lerp(const V3& A, const V3& B, double T) { return A + (B - A) * T; }
double Frac(double X) { return X - std::floor(X); }
// Dir turned toward Axis until it is no more than Max (radians) off it: smoothly, so the hand doesn't jump
// as a wrist comes to its limit (0.6.0's went there in quarter steps: grip_test came out differently on
// another machine).
V3 WithinOf(const V3& Dir, const V3& Axis, double Max)
{
	const V3 D = Dir.Normalized(), A = Axis.Normalized();
	const double C = D.Dot(A);
	if (C >= std::cos(Max)) return D;
	V3 Perp = D - A * C;
	if (Perp.Length() < 1e-9) Perp = Across(V3(0, 0, 1), A, V3(1, 0, 0));
	return (A * std::cos(Max) + Perp.Normalized() * std::sin(Max)).Normalized();
}
} // namespace

FPoser::FPoser(const FBody& InBody) : Body_(InBody)
{
	std::string Why;
	bOk = Body_.Valid(&Why);
	if (!bOk) return;
	auto F = [&](const std::string& N) { return Body_.Find(N); };
	Root = F("root");
	Pelvis = F("pelvis");
	Head = F("head");
	const char* SpineNames[] = {"spine_01", "spine_02", "spine_03", "spine_04", "spine_05", "neck_01", "neck_02"};
	const double Share[] = {0.0, 0.04, 0.08, 0.08, 0.1, 0.2, 0.15};
	double Sum = 0.3;   // the head's own
	for (int i = 0; i < 7; ++i)
		if (const int B = F(SpineNames[i]); B >= 0)
		{
			Spine.push_back(B);
			PitchShare.push_back(Share[i]);
			Sum += Share[i];
		}
	PitchShare.push_back(0.3);
	for (double& S : PitchShare) S /= Sum;
	const char* Fn[5] = {"thumb", "index", "middle", "ring", "pinky"};
	for (int s = 0; s < 2; ++s)
	{
		const std::string X = s ? "_r" : "_l";
		Clav[s] = F("clavicle" + X);
		Upper[s] = F("upperarm" + X);
		Lower[s] = F("lowerarm" + X);
		Twist[s] = F("lowerarm_twist_01" + X);
		Hand[s] = F("hand" + X);
		Thigh_[s] = F("thigh" + X);
		Calf[s] = F("calf" + X);
		Foot[s] = F("foot" + X);
		Ball[s] = F("ball" + X);
		for (int f = 0; f < 5; ++f)
		{
			Finger[s][f][0] = F(std::string(Fn[f]) + "_metacarpal" + X);
			for (int j = 1; j < 4; ++j) Finger[s][f][j] = F(std::string(Fn[f]) + "_0" + std::to_string(j) + X);
		}
		const V3 Wr = Body_.Rest[Hand[s]];
		const int Mid = Finger[s][2][1] >= 0 ? Finger[s][2][1] : Finger[s][1][1];
		const V3 Knuckles = Body_.Rest[Mid];
		HandDir[s] = (Knuckles - Wr).Normalized();
		const V3 AcrossV = (Body_.Rest[Finger[s][1][1]] - Body_.Rest[Finger[s][4][1]]).Normalized();
		V3 N = AcrossV.Cross(HandDir[s]).Normalized();
		const int T2 = Finger[s][0][2] >= 0 ? Finger[s][0][2] : Finger[s][0][1];
		if ((Body_.Rest[T2] - Wr).Dot(N) < 0.0) N = -N;   // (the thumb is on the palm's side)
		HandPalm[s] = N;
		ThumbDir[s] = Finger[s][0][2] >= 0 ? (Body_.Rest[Finger[s][0][2]] - Body_.Rest[Finger[s][0][1]]).Normalized() : HandDir[s];
		ThumbSide[s] = AcrossV.Dot(HandDir[s].Cross(HandPalm[s])) >= 0.0 ? 1.0 : -1.0;
		FootDir[s] = (Body_.Rest[Ball[s]] - Body_.Rest[Foot[s]]).Normalized();
		AnkleHeight[s] = Body_.Rest[Foot[s]].z;
		HandGrip[s] = 0.3;
	}
	UpperArm = (Body_.Rest[Lower[1]] - Body_.Rest[Upper[1]]).Length();
	ForeArm = (Body_.Rest[Hand[1]] - Body_.Rest[Lower[1]]).Length();
	Thigh = (Body_.Rest[Calf[1]] - Body_.Rest[Thigh_[1]]).Length();
	Shin = (Body_.Rest[Foot[1]] - Body_.Rest[Calf[1]]).Length();
	PalmAlong = 0.8 * (Body_.Rest[Finger[1][2][1] >= 0 ? Finger[1][2][1] : Finger[1][1][1]] - Body_.Rest[Hand[1]]).Length();
}

void FPoser::Fk(FPose& P, std::vector<char>& Set, int Bone, const Quat& Local) const
{
	const int Pa = Body_.Parent[Bone];
	if (Pa < 0)
	{
		P.W[Bone] = Local;
		P.Pos[Bone] = Body_.Rest[Bone];
	}
	else
	{
		P.W[Bone] = Mul(P.W[Pa], Local);
		P.Pos[Bone] = P.Pos[Pa] + Rotate(P.W[Pa], Body_.Rest[Bone] - Body_.Rest[Pa]);
	}
	Set[Bone] = 1;
}

V3 FPoser::WristFor(int Side, const V3& At, const V3& Fingers, const V3& Palm) const
{
	const V3 F = Fingers.Normalized();
	const V3 N = Across(Palm, F, HandPalm[Side]);
	return At - F * PalmAlong - N * (HoldOut[Side] > 0.0 ? HoldOut[Side] : PalmOut);
}

void FPoser::Spine_(FPose& P, std::vector<char>& Set, const FAvatarIn& In, double PelvisDrop, double LeanDeg, double Bob, double Sway, double TwistDeg)
{
	// The pelvis: lowered, tipped forward by part of the lean, turned with the stride.
	Fk(P, Set, Root, Quat());
	const Quat PelvisTurn = Mul(AxisAngle(Up, TwistDeg * Deg), AxisAngle(Right, (In.bSeated ? -10.0 + LeanDeg : LeanDeg * 0.4 + Hinge) * Deg));
	P.W[Pelvis] = PelvisTurn;
	// (Bending from the hips to lean in, his seat goes back over his heels.)
	P.Pos[Pelvis] = Body_.Rest[Pelvis] + V3(-10.0 * std::sin(Hinge * Deg), Sway, -PelvisDrop + Bob);
	Set[Pelvis] = 1;
	// Up the back: the rest of the lean, the look up and down (+ pitch up is a turn back about his right)
	// and round (+ yaw right about up), each bone its share; the shoulders turn back against the hips.
	// (The eyes take a fifth of a look: the head and back turn the rest.)
	const double Pitch = -0.8 * std::max(-75.0, std::min(75.0, In.LookPitch));
	const double Yaw = std::max(-100.0, std::min(100.0, In.LookYaw));
	const double SpineLean = In.bSeated ? 6.0 + LeanDeg * 0.15 : LeanDeg * 0.6;   // (seated, the lean is from the hips)
	const int NS = static_cast<int>(Spine.size());
	for (int i = 0; i < NS; ++i)
	{
		const std::string& N = Body_.Name[Spine[i]];
		const bool bNeck = N.rfind("neck", 0) == 0;
		const double Lean_ = bNeck ? -SpineLean * 0.5 / 2.0 : SpineLean / std::max(1, NS - 2);
		const double YawShare = bNeck ? 0.2 : (i >= 2 ? 0.08 : 0.0);
		const double Counter = (i == 2) ? -TwistDeg * 1.5 : 0.0;
		const Quat L = Mul(AxisAngle(Up, (Yaw * YawShare + Counter) * Deg), AxisAngle(Right, (Pitch * PitchShare[i] + Lean_) * Deg));
		Fk(P, Set, Spine[i], L);
	}
	const double HeadYaw = Yaw * std::max(0.0, 1.0 - 0.2 * 2 - 0.08 * std::max(0, NS - 4));
	Fk(P, Set, Head, Mul(AxisAngle(Up, HeadYaw * Deg), AxisAngle(Right, Pitch * PitchShare.back() * Deg)));
	if (In.bSeated || Hinge > 0.5)
	{
		// Leaning to the wheel (or in over an engine bay) his neck takes the lean back out: his face where he looks.
		const V3 Face = Rotate(P.W[Head], Fwd);
		const double Got = std::atan2(-Face.z, std::sqrt(Face.x * Face.x + Face.y * Face.y)) / Deg;   // + down
		P.W[Head] = Mul(AxisAngle(Right, (Pitch - Got) * Deg), P.W[Head]);
	}
	P.Eye = P.Pos[Head] + Rotate(P.W[Head], Body_.Eye - Body_.Rest[Head]);
	for (int s = 0; s < 2; ++s) Fk(P, Set, Clav[s], Quat());
}

void FPoser::SolveArm(FPose& P, std::vector<char>& Set, int Side, const V3& WristIn, const V3& FingersIn, const V3& PalmIn, double Grip, const V3& Pole, const V3* PalmAt)
{
	const int U = Upper[Side], L = Lower[Side], H = Hand[Side], Cl = Clav[Side];
	const double L1 = UpperArm, L2 = ForeArm;
	// A far reach brings the shoulder forward to it (the collarbone turns up to 14 degrees).
	{
		const V3 S0 = P.Pos[Cl] + Rotate(P.W[Cl], Body_.Rest[U] - Body_.Rest[Cl]);
		const double Over = ((WristIn - S0).Length() - 0.85 * (L1 + L2)) / (0.2 * (L1 + L2));
		if (Over > 0.0)
		{
			const V3 RestDir = Body_.Rest[U] - Body_.Rest[Cl];
			const V3 ToT = Rotate(Inverse(P.W[Cl]), (WristIn - S0).Normalized());
			const double A = std::min(1.0, Over) * 14.0 * Deg;
			const V3 Ax = RestDir.Normalized().Cross(ToT);
			if (Ax.Length() > 1e-6)
			{
				const Quat Turn = AxisAngle(Ax, std::min(A, AngleBetween(RestDir, ToT)));
				P.W[Cl] = Mul(P.W[Cl], Turn);
			}
		}
	}
	const V3 S = P.Pos[Cl] + Rotate(P.W[Cl], Body_.Rest[U] - Body_.Rest[Cl]);
	V3 Wrist = WristIn;
	V3 Fi = FingersIn.Normalized();
	// (Twice with a palm target: once to find the forearm, again with the wrist bent no further than it can.)
	for (int Pass = 0; Pass < (PalmAt ? 4 : 1); ++Pass)
	{
		if (PalmAt) Wrist = WristFor(Side, *PalmAt, Fi, PalmIn);
		const V3 D0 = Wrist - S;
		const double Di = std::max(std::fabs(L1 - L2) + 1.0, std::min(D0.Length(), (L1 + L2) * 0.999));
		const V3 Dr = D0.Length() > 1e-6 ? D0.Normalized() : V3(0, 0, -1);
		const double A0 = (L1 * L1 - L2 * L2 + Di * Di) / (2.0 * Di);
		const V3 Pp = Across(Pole, Dr, Across(V3(-1, 0, -0.3), Dr, V3(0, 0, -1)));
		const V3 E0 = S + Dr * A0 + Pp * std::sqrt(std::max(0.0, L1 * L1 - A0 * A0));
		const V3 Fore0 = (S + Dr * Di - E0).Normalized();
		Fi = FingersIn.Normalized();
		Fi = WithinOf(Fi, Fore0, 75.0 * Deg);
	}
	V3 D = Wrist - S;
	const double Dist = std::max(std::fabs(L1 - L2) + 1.0, std::min(D.Length(), (L1 + L2) * 0.999));
	const V3 Dir = D.Length() > 1e-6 ? D.Normalized() : V3(0, 0, -1);
	const double A = (L1 * L1 - L2 * L2 + Dist * Dist) / (2.0 * Dist);
	const double Hh = std::sqrt(std::max(0.0, L1 * L1 - A * A));
	const V3 PoleP = Across(Pole, Dir, Across(V3(-1, 0, -0.3), Dir, V3(0, 0, -1)));
	const V3 E = S + Dir * A + PoleP * Hh;
	const V3 Wr = S + Dir * Dist;
	const V3 RestK(-1, 0, 0);   // in the A pose the elbow points back
	const V3 RU = Body_.Rest[L] - Body_.Rest[U], RL = Body_.Rest[H] - Body_.Rest[L];
	P.W[U] = Align(RU, RestK, E - S, PoleP);
	P.Pos[U] = S;
	P.W[L] = Align(RL, RestK, Wr - E, PoleP);
	P.Pos[L] = E;
	Set[U] = Set[L] = 1;
	// The wrist: the hand turned to its fingers and palm, bent no more than 75 degrees off the forearm.
	const V3 Fore = (Wr - E).Normalized();
	Fi = WithinOf(Fi, Fore, 76.0 * Deg);
	const Quat WH = Align(HandDir[Side], HandPalm[Side], Fi, PalmIn);
	P.W[H] = WH;
	P.Pos[H] = Wr;
	Set[H] = 1;
	if (Twist[Side] >= 0)
	{
		const Quat Rel = Mul(Inverse(P.W[L]), WH);
		const Quat Half = Slerp(Quat(), TwistAbout(Rel, RL.Normalized()), 0.5);
		P.W[Twist[Side]] = Mul(P.W[L], Half);
		P.Pos[Twist[Side]] = E + Rotate(P.W[L], Body_.Rest[Twist[Side]] - Body_.Rest[L]);
		Set[Twist[Side]] = 1;
	}
	Fingers(P, Set, Side, Grip);
}

void FPoser::Fingers(FPose& P, std::vector<char>& Set, int Side, double Grip)
{
	const V3 CurlAxis = HandDir[Side].Cross(HandPalm[Side]).Normalized();
	const V3 ThumbAxis = ThumbDir[Side].Cross(HandPalm[Side]).Normalized();
	const double Fing[4] = {0.0, 8.0 + 62.0 * Grip, 10.0 + 75.0 * Grip, 6.0 + 50.0 * Grip};
	const double Thumb[4] = {0.0, 4.0 + 14.0 * Grip, 4.0 + 28.0 * Grip, 4.0 + 32.0 * Grip};
	for (int f = 0; f < 5; ++f)
		for (int j = 0; j < 4; ++j)
		{
			const int B = Finger[Side][f][j];
			if (B < 0) continue;
			const double A = f == 0 ? Thumb[j] : Fing[j];
			Fk(P, Set, B, j == 0 ? Quat() : AxisAngle(f == 0 ? ThumbAxis : CurlAxis, A * Deg));
		}
}

// Round a handle (Docs/Avatar.md "Tool grips"): each finger and the thumb laid round its cross-section
// joint by joint, every bone's far joint on the handle's outline grown by the finger's half thickness, the
// fingers going round it one way from the palm and the thumb the other, each bone's pad toward the handle.
void FPoser::WrapFingers(FPose& P, std::vector<char>& Set, int Side, const FHandTarget& T, const V3& Mid)
{
	const V3 Ax = T.Along.Normalized();
	const V3 E1 = Across(-T.Palm, Ax, HandPalm[Side]);   // from its middle to the palm
	const V3 E2 = Ax.Cross(E1);
	constexpr int N = 240;
	auto Outline = [&](double R, double Ext, std::vector<double>& X, std::vector<double>& Y) {
		// The rounded rectangle grown by R (and Ext longer across), as its points with each outward normal
		// round a full turn.
		const double Hx = T.Half + R, Hy = std::max(T.Wide, 0.01) + 0.5 * Ext + R;
		const double Rc = std::min(std::max(T.Round, 0.0), std::min(T.Half, std::max(T.Wide, 0.01))) + R;
		X.resize(N);
		Y.resize(N);
		for (int k = 0; k < N; ++k)
		{
			const double A = 2.0 * Pi * k / N, Ux = std::cos(A), Uy = std::sin(A);
			X[k] = (Ux >= 0.0 ? 1.0 : -1.0) * (Hx - Rc) + Rc * Ux;
			Y[k] = (Uy >= 0.0 ? 1.0 : -1.0) * (Hy - Rc) + Rc * Uy;
		}
	};
	auto Outside = [&](const std::vector<double>& X, const std::vector<double>& Y, double Qx, double Qy) {
		for (int k = 0; k < N; ++k)
		{
			const int K2 = (k + 1) % N;
			if ((X[K2] - X[k]) * (Qy - Y[k]) - (Y[K2] - Y[k]) * (Qx - X[k]) < 0.0) return true;   // (the outline runs anticlockwise)
		}
		return false;
	};
	const double ForeSign = T.ForeDir.Dot(E2) >= 0.0 ? 1.0 : -1.0;
	V3 Centre = Mid;   // (the outline's middle: the trigger's fingers' further forward)
	auto Flat = [&](const V3& W, double& X, double& Y) { const V3 D = W - Centre; X = D.Dot(E1); Y = D.Dot(E2); };
	// Which way round the fingers go: the way the straight fingers point, seen from the handle's middle.
	const int Kn = Finger[Side][2][1] >= 0 ? Finger[Side][2][1] : Finger[Side][1][1];
	if (Kn < 0) return;
	double Kx, Ky;
	Flat(P.Pos[Kn], Kx, Ky);
	const V3 Fd = Rotate(P.W[Hand[Side]], HandDir[Side]);
	const double Sense = Kx * Fd.Dot(E2) - Ky * Fd.Dot(E1) >= 0.0 ? 1.0 : -1.0;
	std::vector<double> X, Y;
	for (int f = 0; f < 5; ++f)
	{
		const double Way = f == 0 ? -Sense : Sense;
		const double Ext = (f == 1 || f == 2) ? std::max(0.0, T.Fore) : 0.0;
		Centre = Mid + E2 * (ForeSign * 0.5 * Ext);
		int Prev = Finger[Side][f][0] >= 0 ? Finger[Side][f][0] : Hand[Side];
		for (int j = 1; j < 4; ++j)
		{
			const int B = Finger[Side][f][j];
			if (B < 0) break;
			const int C = j < 3 ? Finger[Side][f][j + 1] : -1;
			const V3 RestDir = C >= 0 ? Body_.Rest[C] - Body_.Rest[B] : Body_.Rest[B] - Body_.Rest[Prev];
			const double L = C >= 0 ? RestDir.Length() : 0.8 * RestDir.Length();
			const V3 At = P.Pos[B];
			double Qx, Qy;
			Flat(At, Qx, Qy);
			// (A joint already in closer than the finger's half thickness, as the thumb's root in the palm's
			// heel can be: the outline that far out, so the bone still lies round it rather than through it.)
			double Grow = FingerHalf[f];
			Outline(Grow, Ext, X, Y);
			while (Grow > 0.0 && !Outside(X, Y, Qx, Qy))
			{
				Grow = std::max(0.0, Grow - 0.2);
				Outline(Grow, Ext, X, Y);
			}
			// The nearest point of the outline to this joint; then round it the finger's way to where it is a
			// bone's length from the joint (the bone a chord across the outline's corner), or, when that chord
			// would cut deep into it (a thin handle, a bone longer than the way round), along the line from the
			// joint that just touches the outline, past where it touches.
			const double Gw = Grow;
			auto Depth = [&](double Ax0, double Ay0, double Bx0, double By0) {
				// How deep into the grown outline the chord goes (cm, 0 none).
				const double Hx = T.Half, Hy = std::max(T.Wide, 0.01) + 0.5 * Ext;
				const double Rc = std::min(std::max(T.Round, 0.0), std::min(T.Half, std::max(T.Wide, 0.01)));
				double Worst = 0.0;
				for (int k = 1; k < 8; ++k)
				{
					const double U = k / 8.0, Px0 = std::fabs(Ax0 + (Bx0 - Ax0) * U), Py0 = std::fabs(Ay0 + (By0 - Ay0) * U);
					const double Dx = Px0 - (Hx - Rc), Dy = Py0 - (Hy - Rc);
					const double Gap = std::hypot(std::max(Dx, 0.0), std::max(Dy, 0.0)) + std::min(std::max(Dx, Dy), 0.0) - Rc - Gw;
					Worst = std::max(Worst, -Gap);
				}
				return Worst;
			};
			int Ks = 0;
			double Best = 1e18, Nx = X[0], Ny = Y[0];
			for (int k = 0; k < N; ++k)
			{
				const int K2 = (k + 1) % N;
				const double Sx = X[K2] - X[k], Sy = Y[K2] - Y[k], A2 = Sx * Sx + Sy * Sy;
				const double U = A2 > 1e-12 ? std::max(0.0, std::min(1.0, ((Qx - X[k]) * Sx + (Qy - Y[k]) * Sy) / A2)) : 0.0;
				const double Cx = X[k] + Sx * U, Cy = Y[k] + Sy * U, D = std::hypot(Cx - Qx, Cy - Qy);
				if (D < Best) Best = D, Ks = k, Nx = Cx, Ny = Cy;
			}
			const bool bOutside = Outside(X, Y, Qx, Qy);
			double Tx, Ty;
			if (Best >= L)
			{
				Tx = Qx + (Nx - Qx) / Best * L;
				Ty = Qy + (Ny - Qy) / Best * L;
			}
			else
			{
				// Walk the outline from the nearest point, vertex by vertex the finger's way.
				const int Wy = static_cast<int>(Way);
				int Next = Wy > 0 ? (Ks + 1) % N : Ks;
				double Px = Nx, Py = Ny;
				double Cx = X[Next], Cy = Y[Next];   // (the chord's end)
				double Gx = 0.0, Gy = 0.0;           // (the touching line's way)
				bool bTouch = false, bChord = false;
				const double A0 = std::atan2(Ny - Qy, Nx - Qx);
				double Turned = -1e9;
				for (int k = 0; k < N + 1; ++k)
				{
					const double Vx = X[Next], Vy = Y[Next];
					const double D = std::hypot(Vx - Qx, Vy - Qy);
					if (!bChord && D >= L)
					{
						const double Sx = Vx - Px, Sy = Vy - Py, Rx = Px - Qx, Ry = Py - Qy;
						const double A2 = Sx * Sx + Sy * Sy, B2 = 2.0 * (Sx * Rx + Sy * Ry), C2 = Rx * Rx + Ry * Ry - L * L;
						const double Disc = B2 * B2 - 4.0 * A2 * C2;
						const double U = A2 > 1e-12 && Disc >= 0.0 ? std::max(0.0, std::min(1.0, (-B2 + std::sqrt(Disc)) / (2.0 * A2))) : 1.0;
						Cx = Px + Sx * U;
						Cy = Py + Sy * U;
						bChord = true;
					}
					if (bOutside && !bTouch)
					{
						double Turn = std::atan2(Vy - Qy, Vx - Qx) - A0;
						while (Turn > Pi) Turn -= 2.0 * Pi;
						while (Turn < -Pi) Turn += 2.0 * Pi;
						Turn *= -Way;   // (seen from outside, the way to it turns against the way round)
						if (Turn < Turned - 1e-9 && D > 1e-6)
						{
							Gx = (Px - Qx) / std::hypot(Px - Qx, Py - Qy);
							Gy = (Py - Qy) / std::hypot(Px - Qx, Py - Qy);
							bTouch = !bChord;   // (only when the bone reaches past where it touches)
						}
						Turned = std::max(Turned, Turn);
					}
					if (bChord) break;
					Px = Vx;
					Py = Vy;
					Next = ((Next + Wy) % N + N) % N;
				}
				Tx = Cx;
				Ty = Cy;
				// (No point of the outline a bone's length away, round a thin handle: along the touching line.)
				if (bTouch && (!bChord || Depth(Qx, Qy, Cx, Cy) > 0.2 * FingerHalf[f]))
				{
					Tx = Qx + Gx * L;
					Ty = Qy + Gy * L;
				}
			}
			V3 D = E1 * (Tx - Qx) + E2 * (Ty - Qy);
			if (D.Length() < 1e-6) D = Rotate(P.W[B], RestDir);
			D = D.Normalized();
			// No joint bends back, nor more than a finger can.
			const V3 Before = (At - P.Pos[Prev]).Length() > 1e-6 ? (At - P.Pos[Prev]).Normalized() : Rotate(P.W[Prev], RestDir.Normalized());
			const double MaxBend = (f == 0 ? 80.0 : 105.0) * Deg;
			if (j > 1 && AngleBetween(Before, D) > MaxBend)
			{
				const V3 Ax2 = Before.Cross(D).Normalized();
				D = Rotate(AxisAngle(Ax2, MaxBend), Before).Normalized();
			}
			// Its pad toward the handle.
			const V3 Core = Mid + Ax * (At - Mid).Dot(Ax);
			const V3 Pad = Across(Core - (At + D * (0.5 * L)), D, Rotate(P.W[B], HandPalm[Side]));
			const Quat W = Align(RestDir, HandPalm[Side], D, Pad);
			P.W[B] = W;
			P.Pos[B] = At;
			Set[B] = 1;
			Wrapped[Side][f][j - 1] = At;
			const V3 Tip = At + Rotate(W, RestDir.Normalized()) * L;
			if (C >= 0) P.Pos[C] = At + Rotate(W, Body_.Rest[C] - Body_.Rest[B]);
			Wrapped[Side][f][j] = C >= 0 ? P.Pos[C] : Tip;
			Prev = B;
		}
	}
	bWrapped[Side] = true;
}

void FPoser::SolveLeg(FPose& P, std::vector<char>& Set, int Side, const V3& Ankle, const V3& FootFwd, const V3& Pole, double ToeBend)
{
	const int T = Thigh_[Side], C = Calf[Side], F = Foot[Side];
	const V3 S = P.Pos[Pelvis] + Rotate(P.W[Pelvis], Body_.Rest[T] - Body_.Rest[Pelvis]);
	const double L1 = Thigh, L2 = Shin;
	const V3 D = Ankle - S;
	const double Dist = std::max(std::fabs(L1 - L2) + 1.0, std::min(D.Length(), (L1 + L2) * 0.9995));
	const V3 Dir = D.Length() > 1e-6 ? D.Normalized() : V3(0, 0, -1);
	const double A = (L1 * L1 - L2 * L2 + Dist * Dist) / (2.0 * Dist);
	const double Hh = std::sqrt(std::max(0.0, L1 * L1 - A * A));
	const V3 PoleP = Across(Pole, Dir, Across(Fwd, Dir, V3(1, 0, 0)));
	const V3 K = S + Dir * A + PoleP * Hh;
	const V3 An = S + Dir * Dist;
	const V3 RestK(1, 0, 0);   // knees point forward
	P.W[T] = Align(Body_.Rest[C] - Body_.Rest[T], RestK, K - S, PoleP);
	P.Pos[T] = S;
	P.W[C] = Align(Body_.Rest[F] - Body_.Rest[C], RestK, An - K, PoleP);
	P.Pos[C] = K;
	P.W[F] = Align(FootDir[Side], Up, FootFwd, Up);
	P.Pos[F] = An;
	Set[T] = Set[C] = Set[F] = 1;
	Fk(P, Set, Ball[Side], AxisAngle(FootDir[Side].Cross(Up), ToeBend * Deg));
}

void FPoser::Step(const FAvatarIn& In, FPose& Out)
{
	const int N = Body_.Num();
	Out.W.assign(N, Quat());
	Out.Pos = Body_.Rest;
	Out.HandMiss[0] = Out.HandMiss[1] = Out.FootMiss[0] = Out.FootMiss[1] = 0.0;
	if (!bOk) return;
	std::vector<char> Set(N, 0);
	const double Dt = std::max(0.0, std::min(0.1, In.Dt));
	if (In.bSeated != bWasSeated || In.bLying != bWasLying) bFirst = true;   // (a new posture: no easing from the old one)
	bWasSeated = In.bSeated;
	bWasLying = In.bLying && !In.bSeated;
	// Lying: posed as a standing man (the hand targets turned into his standing frame), then laid down.
	const bool bLie = bWasLying;
	const Quat ToLie = LieTurn(), FromLie = Inverse(ToLie);
	const V3 LieEye(0.0, 0.0, In.EyeHeight + LieLift);   // (last frame's lift: this one's comes with the back's pose)
	FAvatarIn Lain;
	if (bLie)
	{
		Lain = In;
		for (int s = 0; s < 2; ++s)
		{
			FHandTarget& T = Lain.Hand[s];
			if (!T.bOn) continue;
			T.At = Body_.Eye + Rotate(FromLie, In.Hand[s].At - LieEye);
			T.Fingers = Rotate(FromLie, In.Hand[s].Fingers);
			T.Palm = Rotate(FromLie, In.Hand[s].Palm);
			T.Mid = Body_.Eye + Rotate(FromLie, In.Hand[s].Mid - LieEye);
			T.Along = Rotate(FromLie, In.Hand[s].Along);
		}
	}
	const FAvatarIn& Src = bLie ? Lain : In;

	V3 Wrist[2], Fingers[2], Palm[2], Pole[2];
	double Grip[2];
	Hinge = 0.0;
	ReachLean = In.bSeated ? 0.0 : ReachLean;
	if (In.bSeated)
	{
		// (His eye is the cab's eye, the camera's.) Upright when her cushion is a sitting man's height under
		// it; lower, he leans forward from the hips until his seat is on it (0.4.0: upright, he sat through
		// her seat). The lean found by halving (each try is a few bones' turns).
		double Lean0 = 0.0;
		if (In.SeatBelowEye > 0.0)
		{
			const double Want = In.SeatBelowEye - PelvisOverSeat;   // his eye over his pelvis's joint
			auto Over = [&](double L) {
				Spine_(Out, Set, In, 0.0, L, 0.0, 0.0, 0.0);
				return Out.Eye.z - Out.Pos[Pelvis].z;
			};
			if (Over(0.0) > Want)
			{
				double Lo = 0.0, Hi = MaxSeatLean;
				if (Over(Hi) >= Want) Lo = Hi;
				else
					for (int It = 0; It < 14; ++It)
					{
						const double M = 0.5 * (Lo + Hi);
						(Over(M) > Want ? Lo : Hi) = M;
					}
				Lean0 = Hi <= Lo ? Lo : 0.5 * (Lo + Hi);
			}
		}
		SeatLean = bFirst ? Lean0 : SeatLean + (Lean0 - SeatLean) * Ease(6.0, Dt);
		Spine_(Out, Set, In, 0.0, SeatLean, 0.0, 0.0, 0.0);
		for (int s = 0; s < 2; ++s)
		{
			const double Sg = s ? 1.0 : -1.0;
			V3 Want = Out.Eye + In.Foot[s];
			if (In.bFeetOnFloor)
			{
				// The heel forward of the hip as far as a comfortable knee lets it (In.Foot's x is a pedal's push).
				const V3 Hip = Out.Pos[Pelvis] + Rotate(Out.W[Pelvis], Body_.Rest[Thigh_[s]] - Body_.Rest[Pelvis]);
				const double Dz = Hip.z - Want.z;
				const double Reach = 0.86 * (Thigh + Shin);
				Want.x = Hip.x + std::sqrt(std::max(0.0, Reach * Reach - Dz * Dz)) + In.Foot[s].x;
			}
			FootAt[s] = bFirst ? Want : Lerp(FootAt[s], Want, Ease(14.0, Dt));
			const V3 KneePole(1.0, 0.05 * Sg, 0.6);
			SolveLeg(Out, Set, s, FootAt[s], V3(0.87, 0.06 * Sg, 0.5).Normalized(), KneePole, 0.0);
			Out.FootMiss[s] = (Out.Pos[Foot[s]] - Want).Length();
		}
	}
	else if (bLie)
		LieLegsAndArms(Out, Set, In, Dt, Wrist, Fingers, Palm, Grip, Pole);
	else
	{
		// The gait.
		const V3 Flat(In.Velocity.x, In.Velocity.y, 0.0);
		const double S = Flat.Length();
		Speed = bFirst ? S : Speed + (S - Speed) * Ease(8.0, Dt);
		const double Move = Smooth((Speed - 5.0) / 35.0);
		const double Run = Clamp01((Speed - 480.0) / 180.0);
		const double Cycle = std::max(100.0, std::min(360.0, 100.0 + 0.42 * Speed));
		Phase = Frac(Phase + Speed * Dt / Cycle);
		const V3 Dir = S > 1.0 ? Flat * (1.0 / S) : LastDir;
		LastDir = Dir;
		const double Stance = 0.6 - 0.22 * Run;
		const double Lift = (9.0 + 13.0 * Run) * Move;
		AirTuck = AirTuck + ((In.bInAir ? 1.0 : 0.0) - AirTuck) * Ease(10.0, Dt);
		double Along[2], Up_[2], Toe[2];
		for (int s = 0; s < 2; ++s)
		{
			const double U = Frac(Phase + (s ? 0.5 : 0.0));
			if (U < Stance)
			{
				const double T = U / Stance;
				Along[s] = (0.5 - T) * Stance * Cycle;
				Up_[s] = 0.0;
				Toe[s] = T > 0.7 ? (T - 0.7) / 0.3 * 25.0 : 0.0;
			}
			else
			{
				const double T = (U - Stance) / (1.0 - Stance);
				Along[s] = -0.5 * Stance * Cycle + Stance * Cycle * Smooth(T);
				Up_[s] = Lift * std::sin(Pi * T);
				Toe[s] = (1.0 - T) * 15.0;
			}
			Along[s] *= Move;
			Toe[s] *= Move;
		}
		const double Bob = -Move * (2.0 + 2.5 * Run) * (0.5 + 0.5 * std::cos(4.0 * Pi * Phase)) - 4.0 * Run;
		const double TwistDeg = 6.0 * Move * std::sin(2.0 * Pi * Phase);
		const double GroundDrop = std::max(0.0, -std::min(In.GroundL, In.GroundR));
		// The crouch: lower and lean until the eye is at the camera's height (twice: a lean lowers it too).
		// Leaning in (EyeForward): bend from the hips until the eye is that far forward of where the same
		// pose without it puts it.
		const double Push = std::max(0.0, std::min(1.0, In.PushLean));
		double WantLean = 3.0 * Move + 7.0 * Run + PushLeanDeg * Push;
		double WantDrop = Drop;
		const bool bReach = In.EyeForward > 0.5 && !In.bInAir;
		double WantReach = bReach ? ReachLean : 0.0, BaseX = 0.0;
		for (int Pass = 0; Pass < (bReach ? 6 : 3); ++Pass)
		{
			const double L0 = WantLean + std::max(0.0, WantDrop - 6.0) * 0.45;
			if (bReach && Pass == 0)
			{
				Hinge = 0.0;
				Spine_(Out, Set, In, WantDrop + GroundDrop, L0, Bob, 0.0, TwistDeg);
				BaseX = Out.Eye.x;
			}
			Hinge = WantReach;
			Spine_(Out, Set, In, WantDrop + GroundDrop, L0, Bob, 0.0, TwistDeg);
			const double Err = (Out.Eye.z + GroundDrop) - In.EyeHeight;
			const double MinDrop = bReach ? 1.5 : -1.0;   // (his seat back over his heels: knees soft)
			WantDrop = std::max(MinDrop, std::min(62.0, WantDrop + Err));
			// (About 1.3 cm of eye forward a degree of bend near upright; but never bent so far that his eye
			// is under the camera with his legs already straight: past that it is more than a body reaches.)
			if (bReach)
				WantReach = std::max(0.0, std::min(MaxReachLean, Err < -2.0 && WantDrop <= MinDrop + 0.01
					? WantReach + Err * 0.8 : WantReach + (BaseX + In.EyeForward - Out.Eye.x) / 1.3));
		}
		if (In.bInAir) WantDrop = std::min(WantDrop, 4.0);
		Drop = bFirst ? WantDrop : Drop + (WantDrop - Drop) * Ease(10.0, Dt);
		ReachLean = bFirst ? WantReach : ReachLean + (WantReach - ReachLean) * Ease(10.0, Dt);
		Lean = WantLean + std::max(0.0, Drop - 6.0) * 0.45;
		Hinge = ReachLean;
		Spine_(Out, Set, In, Drop + GroundDrop, Lean, Bob, 0.0, TwistDeg);
		for (int s = 0; s < 2; ++s)
		{
			const double Sg = s ? 1.0 : -1.0;
			const V3 R = Body_.Rest[Foot[s]];
			const double Ground = s ? In.GroundR : In.GroundL;
			// A deep crouch spreads the feet and sets one back; in the air both tuck up.
			const double Crouch = Clamp01((Drop - 10.0) / 40.0);
			V3 G(R.x * (1.0 - Move) + (s ? -8.0 : 4.0) * Crouch, R.y * (1.0 - 0.25 * Move) + Sg * 6.0 * Crouch, Ground);
			G += Dir * Along[s];
			// Pushing: his right foot set back to drive from, the left a little forward under him.
			G.x += Push * (s ? -PushFootBack : 6.0);
			G.z += Up_[s] + AirTuck * 16.0;
			G.x += AirTuck * 6.0;
			const V3 Ankle = G + V3(0, 0, AnkleHeight[s]);
			const V3 FootFwd = Across(V3(1.0, 0.08 * Sg, 0.0), Up, Fwd);
			SolveLeg(Out, Set, s, Ankle, Rotate(AxisAngle(Right, -Toe[s] * 0.4 * Deg), FootFwd), V3(1, 0.1 * Sg, 0), Toe[s] + Crouch * 20.0);
			Out.FootMiss[s] = (Out.Pos[Foot[s]] - Ankle).Length();
		}
		// The arms' own swing (bent when running), against the legs.
		for (int s = 0; s < 2; ++s)
		{
			const double Sg = s ? 1.0 : -1.0;
			const V3 Sh = Out.Pos[Clav[s]] + Rotate(Out.W[Clav[s]], Body_.Rest[Upper[s]] - Body_.Rest[Clav[s]]);
			const double Swing = -Along[s] * (0.3 + 0.15 * Run);
			const double Reach = UpperArm + ForeArm;
			const V3 Hang = Sh + Rotate(Out.W[Spine.empty() ? Pelvis : Spine[std::min<size_t>(2, Spine.size() - 1)]], V3(3.0, 5.0 * Sg, -Reach * 0.95)) + Dir * Swing;
			const V3 Pump = Sh + V3(12.0, 7.0 * Sg, -Reach * 0.55) + Dir * (Swing * 1.3);
			Wrist[s] = Lerp(Hang, Pump, Run);
			Fingers[s] = Lerp(V3(0.15, 0.0, -1.0), V3(1.0, -0.2 * Sg, -0.2), Run).Normalized();
			Palm[s] = V3(0.1, -Sg, 0.0).Normalized();
			Grip[s] = 0.3 + 0.35 * Run;
			Pole[s] = V3(-1.0, 0.35 * Sg, -0.2 * (1.0 - Run));
		}
	}
	// Hands given a target ease in and out of it.
	for (int s = 0; s < 2; ++s)
	{
		const FHandTarget& T = Src.Hand[s];
		const double Sg = s ? 1.0 : -1.0;
		if (In.bSeated)
		{
			// On his thigh, above the knee.
			const V3 Knee = Out.Pos[Calf[s]];
			Wrist[s] = Knee + V3(-14.0, 0.0, 7.0);
			Fingers[s] = V3(1.0, 0.0, -0.2).Normalized();
			Palm[s] = V3(0, 0, -1);
			Grip[s] = 0.35;
			Pole[s] = V3(-0.3, 0.8 * Sg, -0.6);
		}
		// Round a handle: the palm on it, the thumb's side of the hand along it (Docs/Avatar.md "Tool grips").
		const bool bHold = T.bOn && T.Half > 0.0;
		// (The handle lies across the palm on the slant of its crease: its thumb end nearer the fingertips.)
		const V3 Square = Across(T.Palm.Cross(T.Along) * ThumbSide[s], T.Palm.Normalized(), T.Fingers);
		const V3 TFingers = bHold ? (Square * std::cos(HoldSlant * Deg) + Across(T.Along, T.Palm.Normalized(), V3()) * std::sin(HoldSlant * Deg)).Normalized() : T.Fingers;
		HoldOut[s] = bHold ? T.Half + PalmSkin : 0.0;
		bWrapped[s] = false;
		if (T.bOn)
		{
			const V3 At = In.bSeated ? Out.Eye + T.At : T.At;
			const double K = bFirst || HandBlend[s] <= 0.0 ? 1.0 : Ease(In.bSeated ? 30.0 : 18.0, Dt);
			HandAt[s] = Lerp(HandAt[s], At, K);
			HandFingers[s] = Lerp(HandFingers[s], TFingers.Normalized(), K).Normalized();
			HandPalmS[s] = Lerp(HandPalmS[s], T.Palm.Normalized(), K).Normalized();
			HandGrip[s] = HandGrip[s] + (T.Grip - HandGrip[s]) * K;
		}
		HandBlend[s] = bFirst ? (T.bOn ? 1.0 : 0.0) : HandBlend[s] + ((T.bOn ? 1.0 : 0.0) - HandBlend[s]) * Ease(9.0, Dt);
		if (HandBlend[s] > 0.001)
		{
			const V3 W = WristFor(s, HandAt[s], HandFingers[s], HandPalmS[s]);
			const double B = HandBlend[s];
			Wrist[s] = Lerp(Wrist[s], W, B);
			Fingers[s] = Lerp(Fingers[s], HandFingers[s], B).Normalized();
			Palm[s] = Lerp(Palm[s], HandPalmS[s], B).Normalized();
			Grip[s] = Grip[s] + (HandGrip[s] - Grip[s]) * B;
			// The elbow down and out, as a man holds a wheel or a tool; on a motorbike up and out (ElbowsUp).
			const double ElbowUp = In.bSeated ? std::clamp(In.ElbowsUp, 0.0, 1.0) : 0.0;
			Pole[s] = Lerp(Pole[s], Lerp(V3(-0.4, 0.9 * Sg, -1.0), V3(-0.25, 1.0 * Sg, 0.15), ElbowUp), B);
		}
		const V3 Want = In.bSeated ? Out.Eye + T.At : T.At;
		const bool bFull = T.bOn && HandBlend[s] > 0.999;
		SolveArm(Out, Set, s, Wrist[s], Fingers[s], Palm[s], Grip[s], Pole[s], bFull ? &HandAt[s] : nullptr);
		if (bHold && bFull)
			WrapFingers(Out, Set, s, T, HandAt[s] + ((In.bSeated ? Out.Eye + T.Mid : T.Mid) - Want));   // (the handle moves with the eased palm)
		if (T.bOn)
		{
			const V3 Got = Out.Pos[Hand[s]] + Rotate(Out.W[Hand[s]], HandDir[s] * PalmAlong + HandPalm[s] * (HoldOut[s] > 0.0 ? HoldOut[s] : PalmOut));
			Out.HandMiss[s] = (Got - Want).Length();
		}
	}
	// Everything not posed above follows its parent.
	for (int B = 0; B < N; ++B)
		if (!Set[B]) Fk(Out, Set, B, Quat());
	if (bLie)
	{
		// Laid down: his rest eye at the camera's, the rest turned about it.
		const V3 At(0.0, 0.0, In.EyeHeight + LieLift);
		for (int B = 0; B < N; ++B)
		{
			Out.W[B] = Mul(ToLie, Out.W[B]);
			Out.Pos[B] = At + Rotate(ToLie, Out.Pos[B] - Body_.Eye);
		}
		Out.Eye = At + Rotate(ToLie, Out.Eye - Body_.Eye);
	}
	bFirst = false;
}

Quat FPoser::LieTurn()
{
	// Tipped back a quarter turn about his right (his up to our back, his face to our up), then turned half
	// round about up (his head to our forward).
	return Mul(AxisAngle(Up, Pi), AxisAngle(Right, -0.5 * Pi));
}

void FPoser::LieLegsAndArms(FPose& P, std::vector<char>& Set, const FAvatarIn& In, double Dt, V3 Wrist[2], V3 Fingers[2], V3 Palm[2], double Grip[2], V3 Pole[2])
{
	const Quat ToLie = LieTurn(), FromLie = Inverse(ToLie);
	// The back, head and look: his face up, so a look straight up is straight ahead for him.
	Hinge = 0.0;
	FAvatarIn S = In;
	S.bSeated = false;
	S.LookPitch = std::max(-45.0, std::min(40.0, 90.0 - In.LookPitch));   // (his eyes take the rest: Sim/Lie StandingPitch)
	S.LookYaw = 0.0;
	Spine_(P, Set, S, 0.0, 0.0, 0.0, 0.0, 0.0);
	// Laid with his rest eye at the camera's, then lifted (or let down) until his back and the back of his
	// head are on what he lies on: the look tips his head, so the eye goes a little off the camera (his own
	// copy is nudged to it: Avatar/DIAvatarComponent).
	{
		const V3 Eye0(0.0, 0.0, In.EyeHeight);
		const double Back = (Eye0 + Rotate(ToLie, P.Pos[Spine.size() > 2 ? Spine[2] : Pelvis] - Body_.Eye)).z;
		const double HeadZ = (Eye0 + Rotate(ToLie, P.Pos[Head] - Body_.Eye)).z;
		LieLift = std::max(In.LieBack + BackOverJoint - Back, In.LieBack + SkullOverJoint - HeadZ);
	}
	const V3 LieEye(0.0, 0.0, In.EyeHeight + LieLift);
	auto ToStanding = [&](const V3& L) { return Body_.Eye + Rotate(FromLie, L - LieEye); };
	auto ToLying = [&](const V3& S2) { return LieEye + Rotate(ToLie, S2 - Body_.Eye); };
	// Shuffling along: the heels pushed in turn, quicker as he goes.
	const V3 Flat(In.Velocity.x, In.Velocity.y, 0.0);
	const double Sp = Flat.Length();
	Speed = bFirst ? Sp : Speed + (Sp - Speed) * Ease(8.0, Dt);
	const double Move = Smooth((Speed - 3.0) / 30.0);
	Phase = Frac(Phase + Dt * (0.6 + Speed / 120.0) * Move);
	for (int s = 0; s < 2; ++s)
	{
		const double Sg = s ? 1.0 : -1.0;
		// Where his ankle lies with his legs straight out, then his heel on the floor and pulled up a little in turn.
		const V3 R = Body_.Rest[Foot[s]];
		V3 Want = ToLying(V3(R.x, R.y, AnkleHeight[s]));
		Want.z = AnkleHeight[s] * 0.8;
		Want.x += 6.0 + Move * 14.0 * (0.5 + 0.5 * std::sin(2.0 * Pi * (Phase + 0.5 * s)));
		FootAt[s] = bFirst ? Want : Lerp(FootAt[s], Want, Ease(14.0, Dt));
		// Knees up (his forward), toes up and falling out a little.
		SolveLeg(P, Set, s, ToStanding(FootAt[s]), V3(1.0, 0.25 * Sg, -0.35).Normalized(), V3(1.0, 0.1 * Sg, 0.0), 0.0);
		P.FootMiss[s] = (ToLying(P.Pos[Foot[s]]) - Want).Length();
	}
	// The arms down his sides, the backs of his hands on what he lies on.
	for (int s = 0; s < 2; ++s)
	{
		const double Sg = s ? 1.0 : -1.0;
		const V3 Sh = P.Pos[Clav[s]] + Rotate(P.W[Clav[s]], Body_.Rest[Upper[s]] - Body_.Rest[Clav[s]]);
		const double Reach = UpperArm + ForeArm;
		V3 Rest = ToLying(Sh + V3(0.0, 9.0 * Sg, -Reach * 0.9));
		Rest.z = std::max(Rest.z, In.LieBack + 4.0);
		Wrist[s] = ToStanding(Rest);
		Fingers[s] = V3(0.0, 0.1 * Sg, -1.0).Normalized();
		Palm[s] = V3(1.0, 0.0, 0.0);
		Grip[s] = 0.35;
		Pole[s] = V3(-0.5, Sg, 0.0);
	}
}
} // namespace DeadIronAvatar
