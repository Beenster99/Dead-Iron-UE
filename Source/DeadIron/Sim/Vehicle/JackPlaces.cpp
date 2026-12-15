#include "JackPlaces.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
namespace JackPlacesDetail
{
const char* SideName(double X) { return X < 0 ? "left" : "right"; }
} // namespace JackPlacesDetail

std::vector<JackPlace> JackPlaces(const VehicleSpec& S, const TruckKit& K)
{
	using namespace JackPlacesDetail;
	std::vector<JackPlace> Out;
	const int N = int(K.Mounts.size());
	const double Down = S.Suspension.HangLength() + S.Running.Jack.Foot;
	// (Just inboard of the wheel, under the axle tube: her own axle end where she has one described.)
	// (And far enough in that the jack's plates and casters stand clear of the tyre's inside wall.)
	const double Inboard = std::fmax(S.Body.HasAxleEnd && S.Body.AxleEndInboard > 0 ? S.Body.AxleEndInboard : 0.0, S.Wheel.Width * 0.5 + 0.22);
	// Her axle ends: the wheels' own places, as Dead Iron's.
	for (int i = 0; i < N; i++)
	{
		const TruckKit::Mount& m = K.Mounts[size_t(i)];
		const double Sgn = m.P.x < 0 ? -1.0 : 1.0;
		JackPlace J;
		J.Name = std::string("her ") + (m.Front ? "front" : "back") + " axle's " + SideName(m.P.x) + " end";
		J.P = V3(Sgn * std::fmax(0.0, std::fabs(m.P.x) - Inboard), m.P.y - Down, m.P.z);
		J.Wheel = i;
		J.Lifts = 1u << unsigned(i);
		// (Slid in along her, from her middle: clear of the tyre.)
		J.Along = V3(0, 0, m.P.z + K.Com.z < 0 ? -1.0 : 1.0);
		Out.push_back(J);
	}
	// Each axle's middle: the pairs of wheels at the same z.
	std::vector<int> Done;
	for (int i = 0; i < N; i++)
	{
		if (std::find(Done.begin(), Done.end(), i) != Done.end()) continue;
		JackPlace J;
		J.Lifts = 1u << unsigned(i);
		const TruckKit::Mount& m = K.Mounts[size_t(i)];
		for (int k = i + 1; k < N; k++)
			if (std::fabs(K.Mounts[size_t(k)].P.z - m.P.z) < 0.05)
			{
				J.Lifts |= 1u << unsigned(k);
				Done.push_back(k);
			}
		if (J.Lifts == (1u << unsigned(i))) continue;
		J.Name = std::string("the middle of her ") + (m.Front ? "front" : (i >= 4 ? "rearmost" : "back")) + " axle";
		J.P = V3(0, m.P.y - Down, m.P.z);
		J.Along = V3(0, 0, m.P.z + K.Com.z < 0 ? -1.0 : 1.0);
		Out.push_back(J);
	}
	// Her sills: under the chassis rail on each side, behind the front wheels and ahead of the back ones.
	if (!S.Trailer && N >= 4)
	{
		double Rail = 1e9;
		for (const V3& P : S.Body.Points)
			if (P.y > S.Wheel.Radius * 0.8) Rail = std::fmin(Rail, P.y);
		if (Rail > 1e8) Rail = S.Wheel.Radius + 0.15;
		double FrontZ = 1e9, BackZ = -1e9;
		for (const TruckKit::Mount& m : K.Mounts)
		{
			const double Z = m.P.z + K.Com.z;
			FrontZ = std::fmin(FrontZ, Z);
			BackZ = std::fmax(BackZ, Z);
		}
		const double Za = FrontZ + S.Wheel.Radius + 0.3, Zb = BackZ - S.Wheel.Radius - 0.3;
		const double X = std::fmax(0.3, S.Front.HalfTrack - 0.25);
		for (double Sgn : {-1.0, 1.0})
		{
			unsigned Side = 0;
			for (int i = 0; i < N; i++)
				if ((K.Mounts[size_t(i)].P.x < 0) == (Sgn < 0)) Side |= 1u << unsigned(i);
			const double Zs[2] = {Za, Zb};
			const char* Where[2] = {"behind her front wheel", "ahead of her back wheel"};
			for (int k = 0; k < (Zb - Za > 0.3 ? 2 : (Zb > Za ? 1 : 0)); k++)
			{
				JackPlace J;
				J.Name = std::string("her ") + SideName(Sgn) + " sill, " + Where[k];
				J.P = V3(Sgn * X, Rail, Zs[k]) - K.Com;
				J.Lifts = Side;
				// (Slid in from her side, square to her: its handle out where you stand.)
				J.Along = V3(-Sgn, 0, 0);
				Out.push_back(J);
			}
		}
		// Her crossmembers (the person, 2026-12-03: "under the engine ... and the specific jack points on the chassis
		// behind the axles"): the middle of her chassis ahead of her front axle, under her engine's front, and behind
		// her back axle. Each takes that end's two wheels up. (Added last: the places before keep their numbers.)
		unsigned FrontPair = 0, BackPair = 0;
		for (int i = 0; i < N; i++)
		{
			const double Z = K.Mounts[size_t(i)].P.z + K.Com.z;
			if (std::fabs(Z - FrontZ) < 0.05) FrontPair |= 1u << unsigned(i);
			if (std::fabs(Z - BackZ) < 0.05) BackPair |= 1u << unsigned(i);
		}
		const double Out2 = S.Wheel.Radius * 0.6 + 0.2;
		const struct { const char* Name; double Z, Dir; unsigned Lifts; } Cross[2] = {
			{"her front crossmember, under her engine", FrontZ - Out2, 1.0, FrontPair},
			{"her back crossmember, behind her back axle", BackZ + Out2, -1.0, BackPair}};
		for (const auto& C : Cross)
		{
			JackPlace J;
			J.Name = C.Name;
			J.P = V3(0, Rail, C.Z) - K.Com;
			J.Lifts = C.Lifts;
			// (Slid in from her end, along her: its handle out past her bumper.)
			J.Along = V3(0, 0, C.Dir);
			Out.push_back(J);
		}
	}
	return Out;
}

double JackLoadTonnes(double MassKg, unsigned Lifts, int Wheels)
{
	if (Wheels <= 0 || MassKg <= 0) return 0.0;
	int N = 0;
	for (unsigned L = Lifts; L; L &= L - 1) ++N;
	return MassKg * double(std::min(N, Wheels)) / double(Wheels) / 1000.0;
}
} // namespace DeadIronSim
