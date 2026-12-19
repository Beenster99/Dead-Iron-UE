// The thrown rider (Source/DeadIron/Sim/Avatar/Ragdoll, Docs/Bikes.md "Rider and crashes (M3)"), on the real skeleton
// (Data/Avatar/avatar.json):
//
//   1. Dropped standing onto flat ground he folds and comes to rest on it: no point under the ground, at rest within a
//      few seconds, every bone its own length.
//   2. Thrown at a bike's speed (15 m/s, tumbling) he slides, rolls and stops on the ground within a sensible distance.
//   3. Onto a 25 degree slope he comes to rest lying on it (the ground's face is followed, not only its height).
//   4. Nothing goes to NaN, the pose out has every bone, his eye stays by his head.
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>

#include "simtest.h"
#include "Avatar/AvatarBody.h"
#include "Avatar/AvatarPose.h"
#include "Avatar/Ragdoll.h"

using namespace DeadIronAvatar;

namespace
{
constexpr double Dt = 1.0 / 60.0;
char Buf[512];
const char* Say(const char* Fmt, ...) __attribute__((format(printf, 1, 2)));
const char* Say(const char* Fmt, ...)
{
	va_list A;
	va_start(A, Fmt);
	std::vsnprintf(Buf, sizeof Buf, Fmt, A);
	va_end(A);
	return Buf;
}
bool Finite(const V3& V) { return std::isfinite(V.x) && std::isfinite(V.y) && std::isfinite(V.z); }

// The worst change of a driven bone's length (cm) between the pose out and rest, and whether every number is finite.
double Stretch(const FBody& B, const FPose& P, bool& bFinite)
{
	double Worst = 0.0;
	bFinite = true;
	for (int i = 0; i < B.Num(); ++i)
	{
		if (!Finite(P.Pos[i])) bFinite = false;
		const int Pa = B.Parent[i];
		if (Pa < 0 || B.Parent[Pa] < 0) continue;
		const double Rest = (B.Rest[i] - B.Rest[Pa]).Length(), Now = (P.Pos[i] - P.Pos[Pa]).Length();
		Worst = std::max(Worst, std::fabs(Rest - Now));
	}
	return Worst;
}

struct FRun
{
	double RestAt = -1.0, Lowest = 1e9, WorstStretch = 0.0, Travel = 0.0, EyeOff = 0.0;
	bool bFinite = true;
	V3 End;
};

FRun Run(const FBody& Body, const FPose& Start, const V3& Origin, const V3& Vel, const V3& Spin, const FGroundAt& Ground,
		 double (*Height)(double, double), double Seconds)
{
	FRagdoll R(Body);
	FRun Out;
	R.Start(Start, Origin, Quat(), Vel, Spin);
	const V3 From = R.Pelvis();
	FPose P;
	for (int i = 0; i < int(Seconds / Dt); ++i)
	{
		R.Step(Dt, Ground);
		for (const auto& Q : R.Points())
		{
			if (!Finite(Q.At)) Out.bFinite = false;
			// (How far the point's middle is under the ground: its radius is its flesh.)
			Out.Lowest = std::min(Out.Lowest, Q.At.z - Height(Q.At.x, Q.At.y));
		}
		R.PoseOut(P);
		bool b = true;
		if (R.Time() > 0.3) Out.WorstStretch = std::max(Out.WorstStretch, Stretch(Body, P, b));
		Out.bFinite = Out.bFinite && b;
		const int Head = Body.Find("head");
		Out.EyeOff = std::max(Out.EyeOff, (P.Eye - P.Pos[Head]).Length());
		if (Out.RestAt < 0 && R.AtRest()) Out.RestAt = R.Time();
	}
	Out.End = R.Pelvis();
	Out.Travel = std::hypot(Out.End.x - From.x, Out.End.y - From.y);
	return Out;
}

double Flat(double, double) { return 0.0; }
const double SlopeTan = std::tan(25.0 * 3.14159265358979 / 180.0);
double Slope(double X, double) { return -X * SlopeTan; }   // falling away along +x
} // namespace

int main()
{
	FBody Body;
	std::string Err;
	SIMTEST_SECTION("The skeleton and the ragdoll on it");
	if (!SIMTEST_CHECK(ReadAvatarFile("Data/Avatar/avatar.json", Body, &Err), Say("reads (%s)", Err.c_str())))
		return SimTest::Finish("ragdoll_test");
	FRagdoll Probe(Body);
	SIMTEST_CHECK(Probe.Ok(), Say("finds every bone it needs (%d points, %d links)", int(Probe.Points().size()), int(Probe.Links().size())));
	if (!Probe.Ok()) return SimTest::Finish("ragdoll_test");

	FPoser S(Body);
	FAvatarIn In;
	FPose Stand;
	for (int i = 0; i < 60; ++i) S.Step(In, Stand);
	const double StandGap = Body.Rest[Body.Find("foot_r")].z;

	const FGroundAt FlatG = [](double, double, double& Z, V3& N) { Z = 0.0; N = V3(0, 0, 1); return true; };
	const FGroundAt SlopeG = [](double X, double, double& Z, V3& N) { Z = -X * SlopeTan; N = V3(SlopeTan, 0, 1).Normalized(); return true; };

	SIMTEST_SECTION("Dropped standing onto flat ground");
	{
		// Stood with his ankles just over the ground and a little nudge forward, he crumples.
		const FRun R = Run(Body, Stand, V3(0, 0, 1.0), V3(60, 0, 0), V3(0, 0.5, 0), FlatG, Flat, 5.0);
		SIMTEST_CHECK(R.bFinite, "no number goes to NaN");
		SIMTEST_CHECK(R.RestAt > 0 && R.RestAt < 4.0, Say("comes to rest (%.2f s)", R.RestAt));
		SIMTEST_CHECK(R.Lowest > -1.0, Say("no point sinks into the ground (lowest middle %.2f cm)", R.Lowest));
		SIMTEST_CHECK(R.End.z < 40.0, Say("ends lying down (pelvis %.1f cm up; stood it is ~%.0f)", R.End.z, Body.Rest[Body.Find("pelvis")].z));
		SIMTEST_CHECK(R.WorstStretch < 3.0, Say("every bone keeps its length (worst %.2f cm)", R.WorstStretch));
		SIMTEST_CHECK(R.EyeOff < 30.0, Say("his eye stays at his head (%.1f cm)", R.EyeOff));
		(void)StandGap;
	}

	SIMTEST_SECTION("Thrown off a bike at 15 m/s, tumbling");
	{
		const FRun R = Run(Body, Stand, V3(0, 0, 90.0), V3(1500, 200, 250), V3(0, 6, 2), FlatG, Flat, 10.0);
		SIMTEST_CHECK(R.bFinite, "no number goes to NaN");
		SIMTEST_CHECK(R.RestAt > 0 && R.RestAt < 8.0, Say("slides and rolls to a stop (%.2f s)", R.RestAt));
		SIMTEST_CHECK(R.Travel > 300 && R.Travel < 2500, Say("goes a sensible way (%.1f m)", R.Travel / 100.0));
		SIMTEST_CHECK(R.Lowest > -2.0, Say("never through the ground (lowest middle %.2f cm)", R.Lowest));
		SIMTEST_CHECK(R.End.z < 40.0, Say("ends lying down (pelvis %.1f cm up)", R.End.z));
		SIMTEST_CHECK(R.WorstStretch < 5.0, Say("every bone keeps its length (worst %.2f cm)", R.WorstStretch));
	}

	SIMTEST_SECTION("Onto a 25 degree slope");
	{
		const FRun R = Run(Body, Stand, V3(0, 0, 40.0), V3(500, 0, 0), V3(0, 3, 0), SlopeG, Slope, 12.0);
		SIMTEST_CHECK(R.bFinite, "no number goes to NaN");
		SIMTEST_CHECK(R.RestAt > 0, Say("comes to rest on it (%.2f s)", R.RestAt));
		SIMTEST_CHECK(R.Lowest > -2.0, Say("lies on its face, not through it (lowest middle %.2f cm)", R.Lowest));
		SIMTEST_CHECK(R.End.z - Slope(R.End.x, R.End.y) < 40.0, Say("lying on it (pelvis %.1f cm over it)", R.End.z - Slope(R.End.x, R.End.y)));
		SIMTEST_CHECK(R.WorstStretch < 5.0, Say("every bone keeps its length (worst %.2f cm)", R.WorstStretch));
	}

	SIMTEST_SECTION("Without ground under him");
	{
		FRagdoll R(Body);
		R.Start(Stand, V3(0, 0, 500), Quat(), V3(), V3());
		const FGroundAt None = [](double, double, double&, V3&) { return false; };
		for (int i = 0; i < 60; ++i) R.Step(Dt, None);
		SIMTEST_NEAR(R.Pelvis().z, 500 + Stand.Pos[Body.Find("pelvis")].z - 0.5 * 981.0, 15.0, "falls as anything falls (half g t^2 in a second)");
		SIMTEST_CHECK(!R.AtRest(), "and isn't at rest");
	}
	return SimTest::Finish("ragdoll_test");
}
