#include "Severity/Severity.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include "Fix/Faults.h"
#include "Fix/FixSpec.h"
#include "Fix/Service.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "Workshop/PartsRegister.h"

namespace DeadIronSeverity
{
using DeadIronSim::Json;
using DeadIronSim::TruckState;
using DeadIronSim::VehicleSpec;

bool Tuning::LoadFile(const std::string& Path, std::string* Error)
{
	Json J;
	if (!Json::ParseFile(Path, J, Error)) return false;
	Classes.clear();
	if (const Json* C = J.Get("classes"))
		for (const Json& E : C->A) Classes.push_back({E.Str("name"), E.Str("short"), E.Str("bring")});
	if (Classes.size() != 4)
	{
		if (Error) *Error = Path + ": wants four classes";
		return false;
	}
	Estate.clear();
	if (const Json* E = J.Get("estate"))
		for (size_t i = 0; i < E->Size(); i++) Estate.push_back(int(E->At(i)));
	LockFrom = J.Num("lockFrom", LockFrom);
	HandMost = J.Num("handMost", HandMost);
	Scouted = int(J.Num("scouted", Scouted));
	return true;
}

const ClassInfo* ClassOf(const Tuning& Tu, int Cls)
{
	return Cls >= 1 && Cls <= int(Tu.Classes.size()) ? &Tu.Classes[size_t(Cls - 1)] : nullptr;
}

namespace SeverityDetail
{
const VehicleSpec* KindOf(const Subject& Of)
{
	if (Of.S && Of.S->Truck) return Of.S->Truck;
	return Of.T ? Of.T->Spec : nullptr;
}

// Her catalogue slots (Dead Iron slotsOf): her kind's, with "wheel" one for each of her wheels.
std::vector<std::string> SlotsOf(const TruckState& T, const VehicleSpec& K)
{
	std::vector<std::string> Out;
	for (const std::string& S : K.Slots)
	{
		if (S == "wheel")
			for (size_t i = 0; i < T.Wheels.size(); i++) Out.push_back("wheel" + std::to_string(i));
		else Out.push_back(S);
	}
	return Out;
}

// Whether her own part in a slot is one only a crane lifts: an axle (which never comes off), or a part
// over HandMost (her engine, a heavy gearbox). Dead Iron weighs the catalogue's part; here her register's
// place, which is the same number for every part that comes off.
bool Major(const std::string& Slot, const Subject& Of, const Tuning& Tu)
{
	if (Slot.rfind("axle", 0) == 0) return true;
	if (const DeadIronWorkshop::Place* P = Of.Reg ? Of.Reg->Find(Slot) : nullptr) return P->Mass > Tu.HandMost;
	return Slot == "engine";
}

std::vector<const DeadIronFix::FaultDef*> PoolOf(const Subject& Of, int Cls)
{
	std::vector<const DeadIronFix::FaultDef*> Pool;
	const VehicleSpec* K = KindOf(Of);
	if (!K || !Of.T || !Of.F || !Of.S) return Pool;
	for (const DeadIronFix::FaultDef& F : DeadIronFix::Faults())
		if (F.Needs == Cls && F.bEstate && F.bModelled && DeadIronFix::FaultApplies(F, *K) && F.Present(*Of.T, *Of.F, *Of.S) <= 0) Pool.push_back(&F);
	return Pool;
}
} // namespace SeverityDetail
using namespace SeverityDetail;

int SeverityOf(const Subject& Of, const Tuning& Tu)
{
	const VehicleSpec* K = KindOf(Of);
	if (!Of.T || !Of.F || !Of.S || !K) return 0;
	int Worst = 0;
	for (const DeadIronFix::FaultDef& F : DeadIronFix::Faults())
		if (F.Needs > Worst && DeadIronFix::FaultApplies(F, *K) && F.Present(*Of.T, *Of.F, *Of.S) > 0) Worst = F.Needs;
	for (const std::string& Sl : SlotsOf(*Of.T, *K))
		if (Of.T->IsGone(Sl.c_str())) Worst = std::max(Worst, Major(Sl, Of, Tu) ? 3 : 2);
	return Worst;
}

std::function<double()> Stream(double Seed)
{
	auto S = std::make_shared<int64_t>(int64_t(std::fmod(std::fabs(std::floor(Seed)), 2147483646.0)) + 1);
	return [S]() {
		*S = (*S * 16807) % 2147483647;
		return double(*S - 1) / 2147483646.0;
	};
}

std::vector<int> EstateClasses(double Seed, int N, const Tuning& Tu)
{
	std::vector<int> Out(size_t(std::max(0, N)), 0);
	if (Tu.Estate.empty()) return Out;
	auto R = Stream(Seed);
	R();
	std::vector<int> Pool = Tu.Estate;
	for (size_t i = Pool.size() - 1; i > 0; i--)
	{
		const size_t j = size_t(std::floor(R() * double(i + 1)));
		std::swap(Pool[i], Pool[j]);
	}
	for (size_t i = 0; i < Out.size(); i++) Out[i] = Pool[i % Pool.size()];
	return Out;
}

Found DealClass(const Subject& Of, int Cls, double Seed, const Tuning& Tu)
{
	Found Out;
	if (!Of.T) return Out;
	auto R = Stream(Seed);
	R();
	if (Cls > 0 && SeverityOf(Of, Tu) < Cls)
	{
		const std::vector<const DeadIronFix::FaultDef*> Pool = PoolOf(Of, Cls);
		if (!Pool.empty())
		{
			const size_t k = size_t(std::floor(R() * double(Pool.size()))) % Pool.size();
			const DeadIronFix::Random Rf = [&R]() { return R(); };
			Pool[k]->Deal(*Of.T, *Of.F, *Of.S, Rf);
		}
	}
	Out.bSet = true;
	Out.X = Of.T->Pos.x;
	Out.Z = Of.T->Pos.z;
	Out.Cls = SeverityOf(Of, Tu);
	return Out;
}

std::vector<Found> DealJobs(const std::vector<Subject>& Trucks, const Tuning& Tu)
{
	auto Where = [](const Subject& S) { return S.T ? std::round(S.T->Pos.x * 31 + S.T->Pos.z * 17) : 0.0; };
	double Sum = 7;
	for (const Subject& S : Trucks) Sum += Where(S);
	const std::vector<int> Classes = EstateClasses(Sum, int(Trucks.size()), Tu);
	std::vector<Found> Out;
	for (size_t i = 0; i < Trucks.size(); i++) Out.push_back(DealClass(Trucks[i], Classes[i], Where(Trucks[i]) * 13 + 5, Tu));
	return Out;
}

bool ReportOpen(const TruckState& T, const Found& At, const Tuning& Tu)
{
	return At.bSet && std::hypot(T.Pos.x - At.X, T.Pos.z - At.Z) < Tu.LockFrom;
}

bool Reports::Report(const std::string& Id, const TruckState& T, const Found& At, int Cls, const std::string& By, const Tuning& Tu, std::string* Why)
{
	auto No = [Why](const char* S) {
		if (Why) *Why = S;
		return false;
	};
	if (!At.bSet) return No("Nobody has found her yet");
	if (!ReportOpen(T, At, Tu)) return No("She has been moved from where she was found: the report stands");
	if (Cls < 0 || Cls > 4) return No("Not a class of job");
	if (Cls == 0) Lines.erase(Id);
	else Lines[Id] = {Cls, By};
	return true;
}

int Reports::Of(const std::string& Id) const
{
	const Line* L = LineOf(Id);
	return L ? L->Cls : 0;
}

const Reports::Line* Reports::LineOf(const std::string& Id) const
{
	auto It = Lines.find(Id);
	return It == Lines.end() ? nullptr : &It->second;
}

bool Reports::Good(const std::string& Id, const Found& At) const { return At.bSet && At.Cls > 0 && Of(Id) == At.Cls; }

void Reports::Forget(const std::string& Id) { Lines.erase(Id); }
} // namespace DeadIronSeverity
