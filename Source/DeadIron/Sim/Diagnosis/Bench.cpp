#include "Diagnosis/Observe.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/EngineModel.h"

namespace DeadIronDiagnosis
{
void Bench::Run(double Seconds)
{
	const int Ticks = int(Seconds * 60 + 0.5);
	for (int k = 0; k < Ticks; k++)
	{
		T.Events = 0;
		for (int s = 0; s < 4; s++) Sim->Step(T, 1.0 / 240, Ground);
		DeadIronFix::StepFix(*Fix, T, F);
	}
}

bool Bench::ChokeOut() const { return Petrol() && T.Engine.Warm < Spec->Engine.Ignition.Choke.ColdBelow; }

bool Bench::HasEngine() const { return Spec && !Spec->Trailer && Spec->HasSlot("engine"); }
bool Bench::Petrol() const { return Spec && DeadIronSim::IsPetrol(*Spec); }

Bench::Crank Bench::TryStart(double Seconds)
{
	Crank C;
	if (!HasEngine()) return C;
	T.Master = true;
	// (A petrol engine's stop knob is her choke: out while she is cold, as a player starts her.)
	T.Stop = Petrol() && ChokeOut();
	T.Gear = 0;
	T.Starter = true;
	for (int k = 0; k < int(Seconds * 60); k++)
	{
		Run(1.0 / 60);
		C.MinVolts = std::min(C.MinVolts, DeadIronFix::MultimeterVolts(T));
		const DeadIronFix::Smoke S = DeadIronFix::ExhaustSmoke(*Fix, T);
		C.MaxWhite = std::max(C.MaxWhite, S.White);
		C.MaxBlack = std::max(C.MaxBlack, S.Black);
		C.MaxRpm = std::max(C.MaxRpm, std::fabs(T.Engine.Rpm));
		if (Petrol()) T.Stop = ChokeOut();
		if (T.Engine.Running) break;
	}
	C.bFired = T.Engine.Running;
	T.Starter = false;
	for (int k = 0; k < 180; k++)
	{
		if (Petrol()) T.Stop = ChokeOut();
		Run(1.0 / 60);
	}
	C.bRunning = T.Engine.Running;
	return C;
}

bool BenchKind::Load(const std::string& Kind, std::string* Error)
{
	const std::string Path = "Data/Sim/Vehicles/" + Kind + ".json";
	return VehicleSpec::LoadFile(Path, Spec, Error) && DeadIronSim::SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, Error)
		&& FixSpec::LoadFiles(Path, "Data/Fix/fix.json", Spec, Fix, nullptr, Error);
}

Bench BenchKind::New(double Slope) const
{
	Bench B;
	B.Spec = &Spec;
	B.World = &World;
	B.Fix = &Fix;
	B.Sim = std::make_shared<DeadIronSim::TruckSim>(Spec, World);
	B.Ground.Slope = Slope;
	B.T = B.Sim->NewTruck("bench-1", 0, 0, 0, B.Ground);
	B.Run(2);
	return B;
}

Observer ObserverTable::Find(const std::string& Check) const
{
	auto It = ById.find(Check);
	return It == ById.end() ? nullptr : It->second;
}

const ObserverTable& Observers()
{
	static const ObserverTable Table = [] {
		ObserverTable O;
		AddCoreObservers(O);
		AddLeakObservers(O);
		AddEngineObservers(O);
		AddRunningObservers(O);
		AddMachineObservers(O);
		return O;
	}();
	return Table;
}
} // namespace DeadIronDiagnosis
