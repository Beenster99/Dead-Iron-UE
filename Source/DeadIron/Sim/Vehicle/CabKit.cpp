// Docs/CabLightsWipers.md. A truck's cab light, wipers and screen rain (CabKit.h).
#include "Vehicle/CabKit.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronSim
{
namespace CabKitDetail
{
constexpr double KPi = 3.14159265358979323846;

V3 CabVec(const Json* J)
{
	if (!J || !J->IsArray() || J->Size() < 3) return V3();
	return V3(J->At(0), J->At(1), J->At(2));
}

// v turned by Rad about the unit axis a (Rodrigues).
V3 CabTurn(const V3& v, const V3& a, double Rad)
{
	const double c = std::cos(Rad), s = std::sin(Rad);
	return v * c + a.Cross(v) * s + a * (a.Dot(v) * (1.0 - c));
}
} // namespace CabKitDetail
using namespace CabKitDetail;

V3 WiperDef::At(double Deg) const { return CabTurn(Park, Axis, Deg * KPi / 180.0); }

bool ReadWipers(const Json& File, std::map<std::string, std::vector<WiperDef>>& Out)
{
	if (!File.IsObject()) return false;
	for (const auto& [Name, W] : File.O)
	{
		if (!W.IsObject()) continue;
		WiperDef D;
		D.Part = W.Str("part");
		D.Pane = W.Str("pane");
		D.Pivot = CabVec(W.Get("pivot"));
		D.Axis = CabVec(W.Get("axis")).Normalized();
		D.Park = CabVec(W.Get("park")).Normalized();
		D.Reach = W.Num("reach");
		D.BladeFrom = W.Num("bladeFrom");
		D.SweepDeg = W.Num("sweepDeg");
		D.Cycle = W.Num("cycle", D.Cycle);
		const std::string Kind = W.Str("kind");
		if (!Kind.empty() && !D.Part.empty()) Out[Kind].push_back(D);
	}
	for (auto& [Kind, List] : Out)
		std::sort(List.begin(), List.end(), [](const WiperDef& A, const WiperDef& B) { return A.Part < B.Part; });
	return !Out.empty();
}

bool ReadWipersFile(const std::string& Path, std::map<std::string, std::vector<WiperDef>>& Out, std::string* Error)
{
	Json J;
	if (!Json::ParseFile(Path, J, Error)) return false;
	return ReadWipers(J, Out);
}

bool ReadCabLightsFile(const std::string& Path, std::map<std::string, V3>& Today, std::map<std::string, V3>& Rebuild, std::string* Error)
{
	Json J;
	if (!Json::ParseFile(Path, J, Error) || !J.IsObject()) return false;
	for (const auto& [Kind, K] : J.O)
	{
		if (!K.IsObject()) continue;
		if (const Json* T = K.Get("today")) Today[Kind] = CabVec(T->Get("at"));
		if (const Json* R = K.Get("rebuild")) Rebuild[Kind] = CabVec(R->Get("at"));
	}
	return !Today.empty();
}

namespace CabKit
{
double Swing(double Phase, double Period)
{
	if (Period <= 0.0) return 0.0;
	return 0.5 * (1.0 - std::cos(2.0 * KPi * Phase / Period));
}

double SinceWiped(double F, double Phase, double Period)
{
	if (Period <= 0.0) return 1e5;
	F = std::clamp(F, 0.0, 1.0);
	// (Swing(t) = F going up at t1, and coming back at Period - t1.)
	const double T1 = std::acos(1.0 - 2.0 * F) / (2.0 * KPi) * Period;
	const double T2 = Period - T1;
	if (Phase >= T2) return Phase - T2;
	if (Phase >= T1) return Phase - T1;
	return Phase + T1;   // (last stroke's way back: Period - T1 before this stroke began)
}

void Motor::Step(bool bOn, double Dt, double Period)
{
	if (Dt <= 0.0 || Period <= 0.0) return;
	if (bOn || bRunning)
	{
		bRunning = true;
		Phase += Dt;
		if (Phase >= Period)
		{
			if (!bOn)
			{
				// (Switched off: the stroke finished, the blades parked.)
				Phase = 0.0;
				bRunning = false;
				SinceStop = 0.0;
				return;
			}
			Phase = std::fmod(Phase, Period);
		}
		return;
	}
	SinceStop += Dt;
}

double StepScreenWet(double Wet, double Rain, bool bCovered, double Dt)
{
	const double Want = bCovered ? 0.0 : std::clamp(Rain, 0.0, 1.0);
	// (Wetting in about 8 s; drying off in about two minutes.)
	const double Rate = Want > Wet ? 1.0 / 8.0 : 1.0 / 120.0;
	if (Want > Wet) return std::min(Want, Wet + Rate * Dt);
	return std::max(Want, Wet - Rate * Dt);
}

double RefillSeconds(double Rain, double SpeedMs)
{
	const double R = std::clamp(Rain, 0.0, 1.0);
	return std::clamp(6.0 / (0.15 + R) / (1.0 + std::fabs(SpeedMs) / 8.0), 1.5, 60.0);
}
} // namespace CabKit
} // namespace DeadIronSim
