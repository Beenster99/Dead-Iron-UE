#include "Exhaust/Exhaust.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"

namespace DeadIronExhaust
{
namespace ExhaustDetail
{
inline double Clamp01(double V) { return std::clamp(V, 0.0, 1.0); }
inline double Smooth(double V)
{
	V = Clamp01(V);
	return V * V * (3 - 2 * V);
}
inline void ReadRgb(const DeadIronSim::Json& J, const char* Key, Rgb& Out)
{
	if (const DeadIronSim::Json* A = J.Get(Key))
		if (A->IsArray() && A->Size() >= 3) Out = {A->At(0), A->At(1), A->At(2)};
}
} // namespace ExhaustDetail

bool LookSpec::FromJson(const DeadIronSim::Json& J)
{
	using namespace ExhaustDetail;
	if (!J.IsObject()) return false;
	if (const DeadIronSim::Json* C = J.Get("colours"))
	{
		ReadRgb(*C, "soot", Soot);
		ReadRgb(*C, "charcoal", Charcoal);
		ReadRgb(*C, "grey", Grey);
		ReadRgb(*C, "mist", Mist);
		ReadRgb(*C, "oil", Oil);
		ReadRgb(*C, "steam", Steam);
	}
	OldYear = J.Num("oldYear", OldYear);
	NewYear = J.Num("newYear", NewYear);
	SmallMass = J.Num("smallMass", SmallMass);
	BigMass = J.Num("bigMass", BigMass);
	SootLoad = J.Num("sootLoad", SootLoad);
	SootIdle = J.Num("sootIdle", SootIdle);
	OilShow = J.Num("oilShow", OilShow);
	if (const DeadIronSim::Json* P = J.Get("puffs"))
	{
		RateIdle = P->Num("rateIdle", RateIdle);
		RatePerK = P->Num("ratePerK", RatePerK);
		PushIdle = P->Num("pushIdle", PushIdle);
		PushPerK = P->Num("pushPerK", PushPerK);
		Radius = P->Num("radius", Radius);
		Grow = P->Num("grow", Grow);
		LifeBlack = P->Num("lifeBlack", LifeBlack);
		LifeGrey = P->Num("lifeGrey", LifeGrey);
		LifeOil = P->Num("lifeOil", LifeOil);
		LifeMist = P->Num("lifeMist", LifeMist);
	}
	if (const DeadIronSim::Json* M = J.Get("mist"))
	{
		MistBelow = M->Num("below", MistBelow);
		MistAir = M->Num("air", MistAir);
	}
	if (const DeadIronSim::Json* H = J.Get("haze"))
	{
		HazeFrom = H->Num("from", HazeFrom);
		HazeFull = H->Num("full", HazeFull);
		StackLoadHaze = H->Num("stackLoad", StackLoadHaze);
		SteamOver = H->Num("steamOver", SteamOver);
	}
	if (const DeadIronSim::Json* C = J.Get("cough"))
	{
		Cough.Gap = C->Num("gap", Cough.Gap);
		Cough.Puffs = C->Num("puffs", Cough.Puffs);
		Cough.Thick = C->Num("thick", Cough.Thick);
		Cough.Size = C->Num("size", Cough.Size);
		Cough.Push = C->Num("push", Cough.Push);
		Cough.Grey = C->Num("grey", Cough.Grey);
		Cough.Every = C->Num("every", Cough.Every);
	}
	if (const DeadIronSim::Json* K = J.Get("kinds"))
		for (const auto& It : K->O)
		{
			KindLook L;
			L.Year = It.second.Num("year", L.Year);
			L.Soot = It.second.Num("soot", L.Soot);
			Kinds[It.first] = L;
		}
	return NewYear > OldYear && BigMass > SmallMass;
}

bool LookSpec::LoadFile(const std::string& Path, LookSpec& Out, std::string* Error)
{
	DeadIronSim::Json J;
	if (!DeadIronSim::Json::ParseFile(Path, J, Error)) return false;
	if (!Out.FromJson(J))
	{
		if (Error) *Error = Path + ": not an exhaust look file (or its years or masses are the wrong way round)";
		return false;
	}
	return true;
}

KindLook LookSpec::Kind(const std::string& Id) const
{
	const auto It = Kinds.find(Id);
	return It == Kinds.end() ? KindLook() : It->second;
}

double Sootiness(const LookSpec& L, double Year, double Mass, double Trim)
{
	using namespace ExhaustDetail;
	const double Old = Clamp01((L.NewYear - Year) / (L.NewYear - L.OldYear));
	const double Big = Clamp01((Mass - L.SmallMass) / (L.BigMass - L.SmallMass));
	// Either is enough to make her smoke black; both together more so.
	const double Either = 1 - (1 - 0.75 * Old) * (1 - 0.7 * Big);
	return Clamp01(Either + 0.5 * Trim);
}

double OilBurn(const DeadIronSim::VehicleSpec& K, const DeadIronSim::TruckState& T)
{
	using namespace ExhaustDetail;
	const auto& e = T.Engine;
	if (!e.Running || T.IsGone("engine") || T.Systems.OilLevel <= 0.02) return 0;
	// Worn rings (the low-compression fault) pass the most; a tired old engine some past her guides.
	const double Rings = T.FaultIn("engine", "compression");
	// (Every truck is found well worn, Dead Iron ownWear 0.8: only an engine worse than that burns oil for it.)
	const double Tired = Clamp01((T.PartWear("engine") - 0.85) / 0.15);
	const double Worn = Clamp01(1.1 * Rings + 0.45 * Tired);
	if (Worn <= 0) return 0;
	const double Rev = Clamp01(std::fabs(e.Rpm) / std::max(1.0, K.Engine.MaxRpm));
	// Over the overrun (revving with the rack shut) the vacuum pulls oil up past the guides: a blue puff.
	const double Overrun = Rev > 0.35 && e.Fuel < 0.1 ? 0.35 : 0;
	// A full sump splashes more oil up the bores than one near empty.
	const double Level = 0.6 + 0.4 * Clamp01(T.Systems.OilLevel);
	return Clamp01(Worn * (0.55 + 0.45 * Rev + Overrun) * Level);
}

ExhaustLook Look(const LookSpec& L, const ExhaustIn& In)
{
	using namespace ExhaustDetail;
	ExhaustLook O;
	const double Rpm = std::fabs(In.Rpm);
	const double K = Rpm / 1000;
	const double Rev = Clamp01(Rpm / std::max(1.0, In.MaxRpm));
	const double Load = Clamp01(In.Rack) * (0.4 + 0.6 * Rev);
	O.Sooty = Sootiness(L, In.Year, In.Mass, In.SootTrim);

	// ---- the smoke's three parts ----
	// Black: what the engine model says, darker and more of it in a sooty kind, and the soot a sooty kind
	// always puts out when she pulls.
	const double SootBase = In.Running ? O.Sooty * (L.SootIdle + (L.SootLoad - L.SootIdle) * Load) : 0;
	const double Black = Clamp01(In.Black * (0.55 + 0.9 * O.Sooty) + SootBase);
	// Grey: unburnt fuel (cranking, cold, rough). A sooty kind turns some of it darker.
	const double Grey = Clamp01(In.White);
	// Mist: a cold engine's exhaust condensing in cold or wet air (pale, short lived).
	double Mist = 0;
	if (In.Running && In.Coolant < L.MistBelow)
	{
		const double Cold = Clamp01((L.MistBelow - In.Coolant) / std::max(1.0, L.MistBelow - In.Air));
		const double Damp = Clamp01((L.MistAir + 8 - In.Air) / 16) * 0.7 + 0.3 * Clamp01(In.Rain);
		Mist = Clamp01(Cold * (0.2 + 0.6 * Damp));
	}
	const double Oil = Clamp01(In.Oil);

	// Weights for the colour (oil shows strongly: a little blue is easy to see in grey).
	const double wB = Black, wG = Grey, wM = Mist, wO = Oil * L.OilShow;
	const double W = wB + wG + wM + wO;
	O.Share = Clamp01(Black + Grey + 0.6 * Mist + Oil);
	if (W > 1e-6)
	{
		// The grey of unburnt fuel goes darker in a sooty kind and when there is black in it too.
		const double Dirty = Clamp01(0.45 * O.Sooty + 0.5 * Black);
		const Rgb G{L.Grey.R * (1 - 0.55 * Dirty), L.Grey.G * (1 - 0.55 * Dirty), L.Grey.B * (1 - 0.55 * Dirty)};
		// Her black: true soot from a sooty kind, a charcoal grey from a clean newer one.
		const double Sy = O.Sooty;
		const Rgb Bk{L.Charcoal.R + (L.Soot.R - L.Charcoal.R) * Sy, L.Charcoal.G + (L.Soot.G - L.Charcoal.G) * Sy, L.Charcoal.B + (L.Soot.B - L.Charcoal.B) * Sy};
		O.Colour.R = (wB * Bk.R + wG * G.R + wM * L.Mist.R + wO * L.Oil.R) / W;
		O.Colour.G = (wB * Bk.G + wG * G.G + wM * L.Mist.G + wO * L.Oil.G) / W;
		O.Colour.B = (wB * Bk.B + wG * G.B + wM * L.Mist.B + wO * L.Oil.B) / W;
		O.Life = (wB * L.LifeBlack + wG * L.LifeGrey + wM * L.LifeMist + wO * L.LifeOil) / W;
	}
	else
	{
		O.Colour = L.Grey;
		O.Life = L.LifeGrey;
	}
	// Soot is dense: a little black is thick (a clean engine's charcoal less so). Oil and fuel greys are thinner; mist the thinnest.
	O.Opacity = Clamp01(1 - (1 - (0.6 + 0.35 * O.Sooty) * Black) * (1 - 0.7 * Grey) * (1 - 0.65 * Oil) * (1 - 0.45 * Mist));

	// ---- how it comes out and moves ----
	const bool Turning = In.Running || In.Cranking;
	O.Rate = Turning && O.Share > 0.01 ? Clamp01(0.25 + O.Share) * (L.RateIdle + L.RatePerK * K) : 0;
	O.Push = L.PushIdle + L.PushPerK * K;
	O.Radius = L.Radius * In.Size;
	O.Grow = L.Grow * In.Size * (0.7 + 0.6 * O.Share);
	O.Heat = In.Running ? Clamp01(0.35 + 0.65 * Load) : 0.1;

	// ---- heat haze and steam ----
	const double From = In.Thermostat + L.HazeFrom, Full = In.BoilAt + L.HazeFull;
	O.Hot = Smooth((In.Coolant - From) / std::max(1.0, Full - From));
	// Her radiator stays hot after she stops; the stack only while gas goes through it.
	O.HazeRadiator = O.Hot * (In.Running ? 1.0 : 0.6);
	O.HazeStack = In.Running ? Clamp01(0.8 * O.Hot + 0.3 * Load * O.Hot + L.StackLoadHaze * Load * Load) : 0;
	O.Steam = Smooth((In.Coolant - In.BoilAt) / std::max(0.5, L.SteamOver));
	return O;
}
} // namespace DeadIronExhaust
