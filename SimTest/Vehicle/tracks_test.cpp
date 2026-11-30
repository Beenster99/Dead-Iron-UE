// A tracked vehicle in Dead Iron UE beyond the traces (vehicle_test replays those against Dead Iron's own
// sim): her levers from the game's controls, and her running gear as drawn (Sim/Vehicle/TrackRun.h):
// the plates laid round each track from her model, going round at the track's speed, the lower run on
// the road wheels. Docs/VehicleSim.md, "Tracks".
#include <cmath>
#include <string>
#include <vector>

#include "simtest.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/TrackRun.h"
#include "Vehicle/Truck.h"
#include "Vehicle/GridTerrain.h"

using namespace DeadIronSim;

namespace
{
struct Side
{
	std::vector<V3> Plates;
	std::vector<double> Pitch;
	std::vector<V3> Wheels;
};

// Her model's plates and road wheels (vehicle.json, glTF frame) into her design frame, by side (0 her left).
bool ReadGear(const std::string& Kind, Side Out[2])
{
	Json V;
	if (!Json::ParseFile("Data/Vehicles/" + Kind + "/vehicle.json", V)) return false;
	const Json* Parts = V.Get("parts");
	if (!Parts) return false;
	for (const Json& P : Parts->A)
	{
		const std::string Id = P.Str("id");
		if (Id != "trackPlate" && Id != "roadWheel") continue;
		const Json* In = P.Get("instances");
		const Json* Ms = In ? In->Get("matrices") : nullptr;
		if (!Ms) return false;
		for (const Json& M : Ms->A)
		{
			double m[16];
			for (int i = 0; i < 16; i++) m[i] = M.At(size_t(i));
			const V3 D(-m[12], m[13], -m[14]);
			Side& S = Out[D.x < 0 ? 0 : 1];
			if (Id == "trackPlate")
			{
				S.Plates.push_back(D);
				S.Pitch.push_back(PlatePitchFromGltf(m));
			}
			else S.Wheels.push_back(D);
		}
	}
	return true;
}
} // namespace

int main()
{
	SIMTEST_SECTION("Her levers from the game's controls");
	{
		SimWorld World;
		VehicleSpec Thane, Ranger;
		std::string Err;
		const bool Ok = SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err) && VehicleSpec::LoadFile("Data/Sim/Vehicles/thane.json", Thane, &Err) &&
						VehicleSpec::LoadFile("Data/Sim/Vehicles/ranger.json", Ranger, &Err);
		SIMTEST_CHECK(Ok, ("the kinds load " + Err).c_str());
		SIMTEST_CHECK(Thane.Tracked && Thane.Track.Stations.size() == 6 && std::fabs(Thane.Track.HalfTrack * 2 - 2.72) < 1e-9, "the Thane is on tracks: six road wheels a side, 2.72 m apart");
		SIMTEST_CHECK(!Ranger.Tracked, "the Ranger is on wheels");
		TruckState t;
		t.Spec = &Thane;
		SteerFromControls(t, 0.6, 0, 0);
		SIMTEST_CHECK(t.Levers[0] == 0 && t.Levers[1] == 0.6 && t.Steer == 0.6, "steering right pulls her right lever back by as much");
		SteerFromControls(t, -1, 0, 0);
		SIMTEST_CHECK(t.Levers[0] == 1 && t.Levers[1] == 0, "steering hard left pulls her left lever right back");
		SteerFromControls(t, 0.3, 0.5, 0);
		SIMTEST_CHECK(t.Levers[0] == 0.5 && t.Levers[1] == 0 && t.Steer == -0.5, "a lever held back by hand wins over the keys: she turns its way");
		SteerFromControls(t, 0, 1, 1);
		SIMTEST_CHECK(t.Levers[0] == 1 && t.Levers[1] == 1 && t.Steer == 0, "both levers back: she runs straight (and brakes)");
		TruckState w;
		w.Spec = &Ranger;
		SteerFromControls(w, 0.4, 1, 0);
		SIMTEST_CHECK(w.Steer == 0.4 && w.Levers[0] == 0 && w.Levers[1] == 0, "a truck on wheels has no levers: only her steer counts");

		// Driven with her levers in the game's way (both brake her where she stands).
		GridTerrain Ground;
		SIMTEST_CHECK(Ground.Load("SimTest/Vehicle/data/proving", &Err), "the proving ground loads");
		TruckSim Sim(Thane, World);
		TruckState T = Sim.NewTruck("tank", 90, 150, 0, Ground);
		T.Master = true;
		T.Starter = true;
		for (int i = 0; i < 4 * 60 * 3 && !T.Engine.Running; i++) Sim.Step(T, 1.0 / 240, Ground);
		T.Starter = false;
		SIMTEST_CHECK(T.Engine.Running, "she starts");
		T.Handbrake = false;
		T.Gear = 1;
		T.Throttle = 1;
		for (int i = 0; i < 4 * 60 * 6; i++) Sim.Step(T, 1.0 / 240, Ground);
		const double V = T.Speed;
		SIMTEST_CHECK(V > 1, "in first, flat out, she drives off on her tracks");
		const V3 Was = T.Pos;
		SteerFromControls(T, 0, 1, 1);
		T.Throttle = 0;
		for (int i = 0; i < 4 * 60 * 4; i++) Sim.Step(T, 1.0 / 240, Ground);
		SIMTEST_CHECK(std::fabs(T.Speed) < 0.05 && (T.Pos - Was).Length() < 6, "both levers right back stop her");
	}

	SIMTEST_SECTION("Her running gear as drawn (TrackRun)");
	{
		Side Sides[2];
		SIMTEST_CHECK(ReadGear("thane", Sides), "the Thane's model has her plates and road wheels");
		for (int s = 0; s < 2; s++)
		{
			const std::string Name = s ? "right: " : "left: ";
			const Side& Sd = Sides[s];
			SIMTEST_CHECK(Sd.Plates.size() == 94 && Sd.Wheels.size() == 6, (Name + "94 plates and six road wheels").c_str());
			TrackRun Run;
			SIMTEST_CHECK(Run.Build(Sd.Plates, Sd.Pitch, Sd.Wheels), (Name + "a loop is laid from them").c_str());
			SIMTEST_CHECK(Run.Length() > 14 && Run.Length() < 17, (Name + "a loop of about 15.5 m").c_str());
			const std::vector<double> Still(6, 0.0);
			double E = 0, EP = 0;
			for (int k = 0; k < Run.Plates(); k++)
			{
				V3 P;
				double A;
				Run.Pose(k, 0, Still, P, A);
				E = std::fmax(E, (P - Sd.Plates[size_t(k)]).Length());
				EP = std::fmax(EP, std::fabs(std::remainder(A - Sd.Pitch[size_t(k)], 6.283185307179586)));
			}
			SIMTEST_CHECK(E < 1e-9 && EP < 1e-9, (Name + "at rest every plate is where her model lays it").c_str());
			// Gone a whole loop round: back where they were.
			E = 0;
			for (int k = 0; k < Run.Plates(); k++)
			{
				V3 P;
				double A;
				Run.Pose(k, Run.Length() * 3, Still, P, A);
				E = std::fmax(E, (P - Sd.Plates[size_t(k)]).Length());
			}
			SIMTEST_CHECK(E < 1e-6, (Name + "three loops on, each plate is back in its place").c_str());
			// Driving forward 10 cm: the lower run goes back under her (+z), the top run forward.
			int Low = -1, Top = -1;
			for (int k = 0; k < Run.Plates(); k++)
			{
				const V3& P = Sd.Plates[size_t(k)];
				if (std::fabs(P.z) < 0.4 && P.y < 0.1) Low = k;
				if (std::fabs(P.z) < 0.4 && P.y > 0.9) Top = k;
			}
			V3 L, T;
			double AL, AT;
			Run.Pose(Low, 0.1, Still, L, AL);
			Run.Pose(Top, 0.1, Still, T, AT);
			SIMTEST_CHECK(std::fabs(L.z - Sd.Plates[size_t(Low)].z - 0.1) < 1e-6 && std::fabs(T.z - Sd.Plates[size_t(Top)].z + 0.1) < 1e-3,
						  (Name + "driving forward the lower run goes back under her, the top run forward").c_str());
			// Spacing kept and plates turned smoothly anywhere round.
			bool Even = true, Smooth = true;
			for (double Travel : {0.05, 0.37, 2.9, 7.7})
				for (int k = 0; k < Run.Plates(); k++)
				{
					V3 A, B;
					double PA, PB;
					Run.Pose(k, Travel, Still, A, PA);
					Run.Pose((k + 1) % Run.Plates(), Travel, Still, B, PB);
					const double D = (B - A).Length();
					if (D < 0.09 || D > 0.2) Even = false;
					if (std::fabs(std::remainder(PB - PA, 6.283185307179586)) > 0.9) Smooth = false;
				}
			SIMTEST_CHECK(Even, (Name + "the plates stay a link apart wherever they are").c_str());
			SIMTEST_CHECK(Smooth, (Name + "and turn smoothly round the sprocket and idler").c_str());
			// A road wheel risen 10 cm: the lower run under it rises with it, the top run stays.
			std::vector<double> Rise(6, 0.0);
			int Mid = 0;
			for (int w = 0; w < 6; w++)
				if (std::fabs(Sd.Wheels[size_t(w)].z - Sd.Plates[size_t(Low)].z) < std::fabs(Sd.Wheels[size_t(Mid)].z - Sd.Plates[size_t(Low)].z)) Mid = w;
			Rise[size_t(Mid)] = 0.1;
			V3 L2, T2;
			Run.Pose(Low, 0, Rise, L2, AL);
			Run.Pose(Top, 0, Rise, T2, AT);
			const double Under = 0.1 * (1 - std::fabs(Sd.Wheels[size_t(Mid)].z - L2.z) / 0.96);
			SIMTEST_CHECK(L2.y - Sd.Plates[size_t(Low)].y > Under * 0.9 && std::fabs(T2.y - Sd.Plates[size_t(Top)].y) < 1e-9,
						  (Name + "a road wheel rising lifts the lower run under it, not the top run").c_str());
		}
	}
	return SimTest::Finish("tracks_test");
}
