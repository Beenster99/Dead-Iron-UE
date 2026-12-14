#include "TruckSound/RecordedEngine.h"

#include "Vehicle/SimJson.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
const RecordedKind* RecordedEngines::KindOf(const std::string& Kind) const
{
	const auto It = Kinds.find(Kind);
	return It == Kinds.end() ? nullptr : &It->second;
}

const RecordedSet* RecordedEngines::SetOf(const RecordedKind& K) const
{
	const auto It = Sets.find(K.Set);
	return It == Sets.end() ? nullptr : &It->second;
}

RecordedEngines ReadRecordedEngines(const Json& J, std::vector<std::string>* Errors)
{
	RecordedEngines E;
	auto Say = [&](const std::string& Why) {
		if (Errors) Errors->push_back("engines.json: " + Why);
	};
	E.CrankRpm = J.Num("crank_rpm", E.CrankRpm);
	if (E.CrankRpm <= 0) E.CrankRpm = 165;
	if (const Json* Mech = J.Get("mech"))
	{
		auto Layer = [&](const char* Key, RecordedLayer& L) {
			if (const Json* M = Mech->Get(Key))
			{
				L.Name = M->Str("name", "");
				L.Db = M->Num("db", L.Db);
			}
		};
		Layer("knock", E.Knock);
		Layer("tap", E.Tap);
	}
	if (const Json* Sets = J.Get("sets"))
		for (const auto& [Name, SJ] : Sets->O)
		{
			std::vector<std::string> Bad;
			RecordedSet S;
			S.Bed = DeadIronV3::ReadBed(SJ, &Bad);
			S.IdleRpm = SJ.Num("idle_rpm", 0);
			bool bOk = Bad.empty() && S.Bed.Valid() && S.Bed.Loops.size() <= 4;
			if (!Bad.empty()) Say(Name + ": " + Bad.front());
			else if (S.Bed.Loops.size() > 4) Say(Name + ": more than four loops");
			if (bOk && (S.IdleRpm <= 0 || std::fabs(S.IdleRpm - S.Bed.Loops.front().Rpm) > 1))
			{
				Say(Name + ": its idle_rpm isn't its first loop's");
				bOk = false;
			}
			if (const Json* C = SJ.Get("cranks"))
				for (const Json& CJ : C->A)
				{
					RecordedCrank K{CJ.Str("name", ""), CJ.Num("speed", 0), CJ.Num("seconds", 0)};
					if (K.Name.empty() || K.Speed <= 0 || (!S.Cranks.empty() && K.Speed <= S.Cranks.back().Speed))
					{
						Say(Name + ": a crank has no name, no speed or isn't faster than the one before");
						bOk = false;
						break;
					}
					S.Cranks.push_back(K);
				}
			if (S.Cranks.size() > 5)
			{
				Say(Name + ": more than five cranks");
				bOk = false;
			}
			if (const Json* C = SJ.Get("catches"))
				for (const Json& CJ : C->A)
				{
					RecordedCatch K{CJ.Str("name", ""), CJ.Str("when", "warm"), CJ.Num("seconds", 0)};
					if (K.Name.empty() || K.Seconds <= 0)
					{
						Say(Name + ": a catch has no name or no length");
						bOk = false;
						break;
					}
					S.Catches.push_back(K);
				}
			if (bOk) E.Sets[Name] = S;
		}
	if (const Json* Kinds = J.Get("kinds"))
		for (const auto& [Name, KJ] : Kinds->O)
		{
			RecordedKind K;
			K.Set = KJ.Str("set", "");
			K.Pitch = std::clamp(KJ.Num("pitch", 1), 0.4, 1.5);
			K.Body = std::clamp(KJ.Num("body", 0.4), 0.0, 1.5);
			K.CrankPitch = std::clamp(KJ.Num("crank_pitch", 1), 0.5, 1.5);
			K.Seed = uint32_t(KJ.Num("seed", 1));
			K.Grains = KJ.Str("grains", "");
			K.GrainIdle = KJ.Num("grain_idle", 0);
			K.GrainPitch = std::clamp(KJ.Num("grain_pitch", 1), 0.7, 1.3);
			K.Whine = std::pow(10.0, std::clamp(KJ.Num("whine_db", 0), -20.0, 15.0) / 20);
			if (!E.Sets.count(K.Set))
			{
				Say(Name + ": no set \"" + K.Set + "\"");
				continue;
			}
			E.Kinds[Name] = K;
		}
	return E;
}

double SetRpm(const RecordedSet& S, double Rpm, double KindIdle, double KindMax)
{
	const double Idle = S.IdleRpm, Top = S.TopRpm() * 1.1;
	if (Rpm <= 0 || KindIdle <= 0 || Idle <= 0) return 0;
	if (Rpm <= KindIdle || KindMax <= KindIdle * 1.01) return Idle * Rpm / KindIdle;
	const double K = std::log(Top / Idle) / std::log(KindMax / KindIdle);
	return Idle * std::pow(Rpm / KindIdle, K);
}

double LoopRate(const RecordedSet& S, const RecordedKind& K, size_t I, double SetRpmNow, double Lo, double Hi)
{
	if (I >= S.Bed.Loops.size() || S.Bed.Loops[I].Rpm <= 0) return 1;
	return std::clamp(K.Pitch * SetRpmNow / S.Bed.Loops[I].Rpm, Lo, Hi);
}

void CrankWeights(const RecordedSet& S, double Speed, std::vector<double>& Out)
{
	const size_t N = S.Cranks.size();
	Out.assign(N, 0.0);
	if (N == 0) return;
	if (Speed <= S.Cranks[0].Speed)
	{
		Out[0] = 1;
		return;
	}
	if (Speed >= S.Cranks[N - 1].Speed)
	{
		Out[N - 1] = 1;
		return;
	}
	size_t I = 0;
	while (Speed > S.Cranks[I + 1].Speed) ++I;
	const double U = (Speed - S.Cranks[I].Speed) / (S.Cranks[I + 1].Speed - S.Cranks[I].Speed);
	Out[I] = std::cos(U * 1.5707963267948966);
	Out[I + 1] = std::sin(U * 1.5707963267948966);
}

double CrankRate(const RecordedCrank& C, double Speed, double CrankPitch)
{
	// (Spinning up from rest the model passes through every speed under the slowest baked: that one, slowed, down to
	// three quarters; past the fastest, sped up a quarter at most.)
	const double R = C.Speed > 0 ? std::clamp(Speed / C.Speed, 0.75, 1.25) : 1.0;
	return R * CrankPitch;
}

int PickCatch(const RecordedSet& S, double TempC, double Roll)
{
	const char* Want = TempC < 30 ? "cold" : TempC > 65 ? "hot" : "warm";
	for (const char* Try : {Want, "warm"})
	{
		std::vector<int> Of;
		for (size_t I = 0; I < S.Catches.size(); ++I)
			if (S.Catches[I].When == Try) Of.push_back(int(I));
		if (!Of.empty()) return Of[std::min(Of.size() - 1, size_t(std::clamp(Roll, 0.0, 0.999999) * Of.size()))];
	}
	return S.Catches.empty() ? -1 : 0;
}

StartJitter RollStart(const RecordedKind& K, DeadIronV3::Rand& R)
{
	// The kind's lean: fixed by her seed (a small offset of her own), then this start's roll about it.
	DeadIronV3::Rand Own(K.Seed * 2654435761u + 7u);
	const double LeanPitch = 0.01 * (2 * Own.Next() - 1), LeanCrank = 0.015 * (2 * Own.Next() - 1);
	StartJitter J;
	J.Pitch = 1 + LeanPitch + 0.015 * (2 * R.Next() - 1);
	J.CrankPitch = 1 + LeanCrank + 0.015 * (2 * R.Next() - 1);
	J.Gain = std::pow(10.0, (2 * R.Next() - 1) / 20.0);
	return J;
}
} // namespace DeadIronSim
