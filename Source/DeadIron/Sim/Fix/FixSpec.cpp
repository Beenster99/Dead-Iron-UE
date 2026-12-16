#include "Fix/FixSpec.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "Vehicle/SimJson.h"

namespace DeadIronFix
{
using DeadIronSim::Json;

namespace FixSpecDetail
{
void Pair(const Json* J, std::array<double, 2>& Out)
{
	if (J && J->IsArray() && J->Size() >= 2)
	{
		Out[0] = J->At(0, Out[0]);
		Out[1] = J->At(1, Out[1]);
	}
}

const Json* Path(const Json& J, std::initializer_list<const char*> Keys)
{
	const Json* At = &J;
	for (const char* K : Keys)
	{
		At = At ? At->Get(K) : nullptr;
		if (!At) return nullptr;
	}
	return At;
}

double BestTorque(const DeadIronSim::VehicleSpec& T)
{
	double Best = 0;
	for (const auto& P : T.Engine.TorqueCurve) Best = std::max(Best, P[1]);
	return Best;
}
} // namespace FixSpecDetail
using namespace FixSpecDetail;

bool ToolSpec::FromJson(const Json& J)
{
	if (const Json* C = J.Get("cans"))
	{
		Jerry = C->Num("jerry", Jerry);
		Water = C->Num("water", Water);
		EngineOil = C->Num("engineOil", EngineOil);
		Radiator = C->Num("radiator", Radiator);
		Sump = C->Num("sump", Sump);
		if (const Json* P = C->Get("pour"))
		{
			PourJerry = P->Num("jerry", PourJerry);
			PourWater = P->Num("water", PourWater);
			PourOil = P->Num("engineOil", PourOil);
			PourGearOil = P->Num("gearOil", PourGearOil);
			PourBrakeFluid = P->Num("brakeFluid", PourBrakeFluid);
		}
		BleedFull = C->Num("bleedFull", BleedFull);
	}
	if (const Json* P = J.Get("pump"))
	{
		PumpPerSecond = P->Num("perSecond", PumpPerSecond);
		LetDownPerSecond = P->Num("letDownPerSecond", LetDownPerSecond);
	}
	BoosterSlipSpeed = J.Num("boosterSlipSpeed", BoosterSlipSpeed);
	if (const Json* D = J.Get("dash"))
	{
		OilWarn = D->Num("oilWarn", OilWarn);
		TempWarn = D->Num("tempWarn", TempWarn);
	}
	if (const Json* D = J.Get("desktop"))
	{
		PrimeBeat = D->Num("primeBeat", PrimeBeat);
		StopWorkRate = D->Num("stopWorkRate", StopWorkRate);
		BleedTurn = D->Num("bleedTurn", BleedTurn);
		OilSquirt = D->Num("oilSquirt", OilSquirt);
		DispersantRate = D->Num("dispersantRate", DispersantRate);
	}
	if (const Json* D = J.Get("drain"))
	{
		SumpFlow = D->Num("sumpFlow", SumpFlow);
		TapFlow = D->Num("tapFlow", TapFlow);
		OilLife = D->Num("oilLife", OilLife);
		CoolantLife = D->Num("coolantLife", CoolantLife);
		DirtyWear = D->Num("dirtyWear", DirtyWear);
		DirtyRings = D->Num("dirtyRings", DirtyRings);
		OilRingsFrom = D->Num("oilRingsFrom", OilRingsFrom);
		CoolantFur = D->Num("coolantFur", CoolantFur);
	}
	return true;
}

bool FixSpec::FromJson(const Json& K, const Json* Tl, const DeadIronSim::VehicleSpec& Spec, const DeadIronSim::VehicleSpec* Ranger, std::string* Error)
{
	if (!K.IsObject())
	{
		if (Error) *Error = "kind file is not an object";
		return false;
	}
	Truck = &Spec;
	if (Tl) Tools.FromJson(*Tl);
	if (const Json* Fl = Path(K, {"electrics", "flat"}))
	{
		FlatHealth = Fl->Num("health", FlatHealth);
		Pair(Fl->Get("charge"), FlatCharge);
	}
	if (const Json* F = K.Get("fuelSystem"))
	{
		Capacity = F->Num("capacity", Capacity);
		AbandonedTank = F->Num("abandonedTank", AbandonedTank);
		StuckSender = F->Num("stuckSender", StuckSender);
		Stroke = F->Num("stroke", Stroke);
		ShutLimit = F->Num("shutLimit", ShutLimit);
		if (const Json* W = F->Get("stopWork"))
		{
			StopWorkOiled = W->Num("oiled", StopWorkOiled);
			StopWorkDry = W->Num("dry", StopWorkDry);
		}
		Pair(Path(*F, {"water", "dealt"}), WaterDealt);
	}
	if (const Json* C = K.Get("cooling"))
	{
		CoolantStart = C->Num("start", CoolantStart);
		Pair(Path(*C, {"leak", "dealt"}), LeakDealt);
	}
	if (const Json* O = K.Get("oil")) OilStart = O->Num("start", OilStart);
	if (const Json* E = K.Get("engine"))
	{
		if (const Json* W = E->Get("worn"))
		{
			Pair(W->Get("dealt"), WornDealt);
			WornSmoke = W->Num("smoke", WornSmoke);
		}
		if (const Json* S = E->Get("oldSmoke"))
		{
			OldSmoke.Clean = S->Num("clean", OldSmoke.Clean);
			OldSmoke.Haze = S->Num("haze", OldSmoke.Haze);
			OldSmoke.Puff = S->Num("puff", OldSmoke.Puff);
			OldSmoke.Step = S->Num("step", OldSmoke.Step);
			OldSmoke.Early = S->Num("early", OldSmoke.Early);
			OldSmoke.Sound = S->Num("sound", OldSmoke.Sound);
			OldSmoke.ColdSound = S->Num("coldSound", OldSmoke.ColdSound);
			OldSmoke.Petrol = S->Num("petrol", OldSmoke.Petrol);
			Pair(S->Get("size"), OldSmoke.Size);
		}
		if (const Json* C = E->Get("compressionBar"))
		{
			CompressionSound = C->Num("sound", CompressionSound);
			CompressionFullAt = C->Num("fullAt", CompressionFullAt);
		}
	}
	Pair(Path(K, {"running", "dealt", "perished"}), PerishedDealt);
	Pair(Path(K, {"brakes", "slack"}), SlackDealt);
	// (Dead Iron exhaustSize: the gas she pumps goes with her engine's size, from her best torque.)
	const double Own = BestTorque(Spec), Ref = Ranger ? BestTorque(*Ranger) : Own;
	ExhaustSize = Ref > 0 ? std::clamp(std::sqrt(Own / Ref), OldSmoke.Size[0], OldSmoke.Size[1]) : 1;
	return true;
}

bool FixSpec::LoadFiles(const std::string& KindPath, const std::string& ToolsPath, const DeadIronSim::VehicleSpec& Spec, FixSpec& Out,
						const DeadIronSim::VehicleSpec* Ranger, std::string* Error)
{
	Json K, Tl;
	if (!Json::ParseFile(KindPath, K, Error)) return false;
	const bool bTools = !ToolsPath.empty() && Json::ParseFile(ToolsPath, Tl, nullptr);
	return Out.FromJson(K, bTools ? &Tl : nullptr, Spec, Ranger, Error);
}
} // namespace DeadIronFix
