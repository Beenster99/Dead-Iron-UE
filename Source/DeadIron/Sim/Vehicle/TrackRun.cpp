#include "TrackRun.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace DeadIronSim
{
// (Named, not anonymous: Unreal builds several .cpp files as one.)
namespace TrackRunDetail
{
constexpr double TwoPi = 6.283185307179586;
double Wrap(double A)
{
	while (A > Pi) A -= TwoPi;
	while (A <= -Pi) A += TwoPi;
	return A;
}
// The rotation about +x that takes her +z to the direction (0, Ty, Tz): z' = (0, -sin a, cos a).
double TangentAngle(double Ty, double Tz) { return std::atan2(-Ty, Tz); }
} // namespace TrackRunDetail
using namespace TrackRunDetail;

double PlatePitchFromGltf(const double* M)
{
	// A turn of a about glTF's x has its y axis at (0, cos a, sin a); seen in her design frame (x and z
	// both reversed) the same turn is about her x by -a.
	return -std::atan2(M[6], M[5]);
}

double TrackRun::LowerShare(double Y, double WheelY)
{
	// (The lower run lies just under the road wheels: all of their rise; the top run, over them, none.)
	if (WheelY <= 0) return 0;
	return std::clamp(1.0 - Y / WheelY, 0.0, 1.0);
}

bool TrackRun::Build(const std::vector<V3>& Plates, const std::vector<double>& RestPitch, const std::vector<V3>& WheelRest)
{
	Rest = Plates;
	S.clear();
	Angle.clear();
	Loop = 0;
	if (Rest.size() < 4) return false;
	const size_t N = Rest.size();
	S.resize(N);
	for (size_t i = 0; i < N; i++)
	{
		S[i] = Loop;
		Loop += (Rest[(i + 1) % N] - Rest[i]).Length();
	}
	if (Loop <= 1e-6) return false;
	Wheels = WheelRest;
	WheelOrder.resize(Wheels.size());
	std::iota(WheelOrder.begin(), WheelOrder.end(), 0);
	std::sort(WheelOrder.begin(), WheelOrder.end(), [&](int a, int b) { return Wheels[size_t(a)].z < Wheels[size_t(b)].z; });
	WheelY = 0;
	for (const V3& W : Wheels) WheelY += W.y / double(Wheels.size());
	if (Wheels.empty()) WheelY = 0.4;
	// (Each plate's own set against the loop, as her model lays them: kept as it goes round.)
	Angle.assign(N, 0.0);
	for (size_t i = 0; i < N && i < RestPitch.size(); i++)
	{
		V3 P;
		double T = 0;
		At(S[i], P, T);
		Angle[i] = Wrap(RestPitch[i] - T);
	}
	return true;
}

void TrackRun::At(double s, V3& P, double& Tangent) const
{
	const size_t N = Rest.size();
	s = std::fmod(s, Loop);
	if (s < 0) s += Loop;
	// (The segment it lies on: the points are few, a search along them is cheap.)
	size_t i = size_t(std::upper_bound(S.begin(), S.end(), s) - S.begin());
	i = i == 0 ? 0 : i - 1;
	const V3& A = Rest[i];
	const V3& B = Rest[(i + 1) % N];
	const double Seg = (B - A).Length();
	const double f = Seg > 1e-9 ? (s - S[i]) / Seg : 0;
	P = A + (B - A) * f;
	// The tangent turns smoothly from one point's to the next (each point's from its two neighbours).
	auto PointAngle = [&](size_t k) {
		const V3 D = Rest[(k + 1) % N] - Rest[(k + N - 1) % N];
		return TangentAngle(D.y, D.z);
	};
	const double T0 = PointAngle(i), T1 = PointAngle((i + 1) % N);
	Tangent = T0 + Wrap(T1 - T0) * f;
}

double TrackRun::RiseAt(double Z, const std::vector<double>& Rise) const
{
	if (WheelOrder.empty()) return 0;
	auto R = [&](size_t k) { return size_t(WheelOrder[k]) < Rise.size() ? Rise[size_t(WheelOrder[k])] : 0.0; };
	auto Zk = [&](size_t k) { return Wheels[size_t(WheelOrder[k])].z; };
	if (Z <= Zk(0)) return R(0);
	const size_t L = WheelOrder.size() - 1;
	if (Z >= Zk(L)) return R(L);
	for (size_t k = 0; k < L; k++)
		if (Z <= Zk(k + 1))
		{
			const double Span = Zk(k + 1) - Zk(k);
			const double f = Span > 1e-9 ? (Z - Zk(k)) / Span : 0;
			return R(k) + (R(k + 1) - R(k)) * f;
		}
	return R(L);
}

void TrackRun::Pose(int k, double Travel, const std::vector<double>& Rise, V3& Out, double& Pitch) const
{
	Out = V3();
	Pitch = 0;
	if (k < 0 || size_t(k) >= Rest.size() || Loop <= 0) return;
	double Tangent = 0;
	At(S[size_t(k)] + Travel, Out, Tangent);
	// (Its own set on the loop, as at rest.)
	Pitch = Wrap(Tangent + Angle[size_t(k)]);
	// The lower run rides the road wheels (between, along the line joining them).
	Out.y += LowerShare(Out.y, WheelY) * RiseAt(Out.z, Rise);
}
} // namespace DeadIronSim
