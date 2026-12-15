#include "BuildSheet.h"

#include <cmath>
#include <cstdio>
#include <map>

namespace DeadIronVehicleUpgrades
{
namespace
{
// How a tuning number reads. Pct: a Mul as a share more or less ("rear springs 35 % stiffer" / "softer").
// Add: an Add with its unit ("+40 litres of fuel"). Flag: a Set that switches something on (its words
// as they are). Val: a Set to a value (words then the value and unit). Hide: part of a block another
// line already says.
enum class EHow { Pct, Add, Flag, Val, Hide };
struct FWords
{
	EHow How;
	const char* Noun;      // Pct: the thing; Add / Val: the thing; Flag: the whole phrase
	const char* More;      // Pct: more (Mul > 1); Add / Val: the unit
	const char* Less;      // Pct: less (Mul < 1)
	double Scale;          // Add / Val: the value times this (fractions shown as %)
};

const std::map<std::string, FWords>& Table()
{
	static const std::map<std::string, FWords> T = {
		{"air.on", {EHow::Flag, "an air supply on her (for air horns and the tyre pressure kit)", "", "", 1}},
		{"blade.on", {EHow::Flag, "a dozer blade, let down from her cab", "", "", 1}},
		{"blade.ahead", {EHow::Hide, "", "", "", 1}},
		{"blade.drop", {EHow::Hide, "", "", "", 1}},
		{"blade.drag", {EHow::Hide, "", "", "", 1}},
		{"brakes.front", {EHow::Pct, "front brakes", "stronger", "weaker", 1}},
		{"brakes.rear", {EHow::Pct, "rear brakes", "stronger", "weaker", 1}},
		{"cooling.heater", {EHow::Flag, "a cab heater and demister", "", "", 1}},
		{"cooling.radiator", {EHow::Pct, "cooling", "more", "less", 1}},
		{"ctis.deflate", {EHow::Flag, "lets her tyres down and pumps them up from the cab", "", "", 1}},
		{"ctis.floor", {EHow::Hide, "", "", "", 1}},
		{"ctis.inflate", {EHow::Hide, "", "", "", 1}},
		{"ctis.ratedRpm", {EHow::Hide, "", "", "", 1}},
		{"deck.capacity", {EHow::Add, "deck load", "kg", "", 1}},
		{"deck.lashed", {EHow::Flag, "lashing points: a load strapped down stays put", "", "", 1}},
		{"deck.overhang", {EHow::Add, "deck length", "m", "", 1}},
		{"deck.powered", {EHow::Flag, "powered ramps", "", "", 1}},
		{"deck.rampLength", {EHow::Add, "ramp length", "m", "", 1}},
		{"deck.rampTime", {EHow::Hide, "", "", "", 1}},
		{"deck.tilt", {EHow::Flag, "a bed that tilts to the ground", "", "", 1}},
		{"diffLock.front", {EHow::Flag, "a front diff lock", "", "", 1}},
		{"electrics.chargeRate", {EHow::Pct, "charging", "faster", "slower", 1}},
		{"electrics.chargeRpm", {EHow::Pct, "the revs she charges from", "higher", "lower", 1}},
		{"electrics.crankDrain", {EHow::Pct, "battery drain on the starter", "more", "less", 1}},
		{"electrics.internal", {EHow::Pct, "battery losses", "more", "less", 1}},
		{"engine.exhaustBrake", {EHow::Flag, "an exhaust brake: holds her back with her foot off", "", "", 1}},
		{"engine.firstStart.missCold", {EHow::Pct, "misses on a cold start", "more", "fewer", 1}},
		{"engine.friction", {EHow::Add, "engine load", "Nm", "", 1}},
		{"engine.power", {EHow::Pct, "engine power", "more", "less", 1}},
		{"engine.starter.fireRpm", {EHow::Pct, "the cranking speed she fires at", "higher", "lower", 1}},
		{"engine.turbo.gain", {EHow::Flag, "a turbocharger", "", "", 1}},
		{"fuelSystem.bsfc", {EHow::Pct, "fuel used", "more", "less", 1}},
		{"fuelSystem.capacity", {EHow::Pct, "fuel carried", "more", "less", 1}},
		{"fuelSystem.water.reach", {EHow::Flag, "a water trap: water in her fuel is caught before her filter", "", "", 1}},
		{"gearbox.gears.last", {EHow::Pct, "top gear's ratio", "taller", "taller", 1}},
		{"gearbox.lowRange", {EHow::Pct, "low range", "lower", "higher", 1}},
		{"horn.air", {EHow::Flag, "air horns", "", "", 1}},
		{"horn.level", {EHow::Hide, "", "", "", 1}},
		{"horn.pitch", {EHow::Hide, "", "", "", 1}},
		{"lamps.extra", {EHow::Flag, "more light on her lamps switch", "", "", 1}},
		{"lamps.work", {EHow::Flag, "more light on her work lamps switch", "", "", 1}},
		{"lamps.search", {EHow::Flag, "a searchlight on its own switch, turned where you look", "", "", 1}},
		{"lamps.beacons", {EHow::Flag, "amber beacons on their own switch, marked on every screen", "", "", 1}},
		{"loadFloor.high", {EHow::Val, "a load stacks up to", "m", "", 1}},
		{"oil.hotThin", {EHow::Pct, "oil thinning when hot", "more", "less", 1}},
		{"radio.bearing", {EHow::Flag, "a bearing on each call she hears", "", "", 1}},
		{"radio.range", {EHow::Flag, "how far off a call is, roughly", "", "", 1}},
		{"rearWinch.on", {EHow::Flag, "a second winch at her tail, with its own hook", "", "", 1}},
		{"spade.on", {EHow::Flag, "a recovery spade, let down from her cab to anchor her", "", "", 1}},
		{"spade.behind", {EHow::Hide, "", "", "", 1}},
		{"spade.drop", {EHow::Hide, "", "", "", 1}},
		{"spade.hold", {EHow::Hide, "", "", "", 1}},
		{"steering.rear", {EHow::Flag, "a steering dolly: her rear wheels steer", "", "", 1}},
		{"suspension.front.damping", {EHow::Pct, "front dampers", "firmer", "softer", 1}},
		{"suspension.front.second", {EHow::Hide, "", "", "", 1}},
		{"suspension.front.stiffness", {EHow::Pct, "front springs", "stiffer", "softer", 1}},
		{"suspension.lift", {EHow::Add, "ride height", "cm", "", 100}},
		{"suspension.rear.damping", {EHow::Pct, "rear dampers", "firmer", "softer", 1}},
		{"suspension.rear.second", {EHow::Hide, "", "", "", 1}},
		{"suspension.rear.stiffness", {EHow::Pct, "rear springs", "stiffer", "softer", 1}},
		{"track.sideMu", {EHow::Pct, "her tracks' sideways grip", "more", "less", 1}},
		{"track.spread", {EHow::Pct, "her weight spread on soft ground", "wider", "narrower", 1}},
		{"track.width", {EHow::Pct, "her tracks' width", "wider", "narrower", 1}},
		{"tow.rating", {EHow::Add, "what she may tow", "kg", "", 1}},
		{"tow.trailerBrake", {EHow::Flag, "brakes on what she tows", "", "", 1}},
		{"tyre.anglePeak", {EHow::Pct, "grip when sliding", "later", "sooner", 1}},
		{"tyre.hardGrip", {EHow::Pct, "grip on hard ground", "more", "less", 1}},
		{"tyre.rearSpread", {EHow::Pct, "rear footprint", "wider", "narrower", 1}},
		{"tyre.rolling", {EHow::Pct, "rolling drag", "more", "less", 1}},
		{"tyre.softLoss", {EHow::Pct, "grip lost in mud", "more", "less", 1}},
		{"underlift.on", {EHow::Flag, "an underlift: lifts a truck by her wheels to tow", "", "", 1}},
		{"water.exhaust", {EHow::Flag, "a stack exhaust: wades deeper with her engine off", "", "", 1}},
		{"water.vent", {EHow::Flag, "raised breathers: wades deeper without water in her", "", "", 1}},
		{"winch.damping", {EHow::Hide, "", "", "", 1}},
		{"winch.efficiency", {EHow::Pct, "winch pull at low revs", "more", "less", 1}},
		{"winch.electric", {EHow::Flag, "an electric winch: works with her engine off", "", "", 1}},
		{"winch.maxCable", {EHow::Add, "winch line", "m", "", 1}},
		{"winch.pony", {EHow::Flag, "a loading winch on her deck", "", "", 1}},
		{"winch.pull", {EHow::Pct, "winch pull", "more", "less", 1}},
		{"winch.speed", {EHow::Pct, "winch speed", "faster", "slower", 1}},
		{"winch.stiffness", {EHow::Flag, "a synthetic rope: lighter, and it stretches", "", "", 1}},
		{"winchBar.on", {EHow::Flag, "a winch bar to tow a dead truck close behind", "", "", 1}},
	};
	return T;
}

std::string Num(double V)
{
	char B[32];
	if (std::fabs(V - std::round(V)) < 1e-6) std::snprintf(B, sizeof(B), "%.0f", V);
	else std::snprintf(B, sizeof(B), "%.1f", V);
	return B;
}

// A kit or gauge id as a person says it: "kineticRope" -> "kinetic rope", plural when more than one.
std::string Spoken(const std::string& Id, int Count = 1)
{
	static const std::map<std::string, std::string> Say = {
		{"oilTemp", "oil temperature"}, {"tilt", "tilt"}, {"wade", "wading depth"},
	};
	std::string Out;
	const auto It = Say.find(Id);
	if (It != Say.end()) Out = It->second;
	else
		for (char C : Id)
		{
			if (C >= 'A' && C <= 'Z') { Out += ' '; Out += char(C - 'A' + 'a'); }
			else Out += C;
		}
	if (Count > 1 && !Out.empty() && Out.back() != 's') Out += 's';
	return Out;
}

std::string Kilos(double Kg)
{
	return Num(std::round(Kg)) + " kg";
}
} // namespace

bool KnowsPath(const std::string& Path)
{
	return Table().count(Path) > 0;
}

std::string EditWords(const Edit& E)
{
	const auto It = Table().find(E.Path);
	if (It == Table().end()) return std::string();
	const FWords& W = It->second;
	switch (W.How)
	{
	case EHow::Hide:
		return std::string();
	case EHow::Flag:
		return W.Noun;
	case EHow::Val:
		return std::string(W.Noun) + " " + Num(E.Value * W.Scale) + " " + W.More;
	case EHow::Add:
		if (E.Op == Edit::EOp::Mul) break;
		return std::string(W.Noun) + " +" + Num(E.Value * W.Scale) + " " + W.More;
	case EHow::Pct:
		break;
	}
	// The one number edited both ways: a long range tank is a share more, a jerrycan rack litres more.
	if (E.Op == Edit::EOp::Add && E.Path == "fuelSystem.capacity") return "fuel carried +" + Num(E.Value) + " litres";
	if (E.Op != Edit::EOp::Mul) return W.How == EHow::Pct ? std::string(W.Noun) + " changed" : std::string(W.Noun);
	const double Share = (E.Value - 1.0) * 100.0;
	if (std::fabs(Share) < 0.5) return std::string();
	return std::string(W.Noun) + " " + Num(std::round(std::fabs(Share))) + " % " + (Share > 0 ? W.More : W.Less);
}

std::vector<std::string> DoesWords(const Upgrade& U)
{
	std::vector<std::string> Out;
	for (const Edit& E : U.Edits)
	{
		const std::string W = EditWords(E);
		if (W.empty()) continue;
		bool bSeen = false;
		for (const std::string& O : Out) bSeen = bSeen || O == W;
		if (!bSeen) Out.push_back(W);
	}
	if (U.bCrane)
		Out.push_back(U.Crane.Rigs ? "lifts " + Kilos(U.Crane.MaxKg) + " close in, out to " + Num(U.Crane.ReachMax) + " m, and slings a truck by her bumper"
								   : "lifts " + Kilos(U.Crane.MaxKg) + " close in, out to " + Num(U.Crane.ReachMax) + " m");
	if (U.bLegs) Out.push_back("legs that let down for her crane: " + Num(std::round(U.Legs.Share * 100.0)) + " % of its lift at any reach");
	if (U.CraneMoment > 0) Out.push_back("her crane lifts " + Num(std::round((U.CraneMoment - 1.0) * 100.0)) + " % more");
	if (U.GuardShare > 0) Out.push_back("takes " + Num(std::round(U.GuardShare * 100.0)) + " % of a knock " + (U.GuardZone == "roof" ? "on her roof" : U.GuardZone == "under" ? "underneath" : U.GuardZone == "sills" ? "on her sills" : "at her " + U.GuardZone));
	if (!U.Kit.empty())
	{
		std::string K;
		for (const auto& KV : U.Kit) K += (K.empty() ? "" : ", ") + std::to_string(KV.second) + " " + Spoken(KV.first, KV.second);
		Out.push_back("carries " + K);
	}
	if (!U.Gauges.empty())
	{
		std::string G;
		for (const UpgradeGauge& Ga : U.Gauges) G += (G.empty() ? "" : ", ") + Spoken(Ga.Dial);
		Out.push_back("a gauge in her cab: " + G);
	}
	if (U.Press) Out.push_back("a field press for bent parts");
	if (U.Generator) Out.push_back("a generator for the work lights");
	if (U.Use == "morning") Out.push_back("a tea stove: wait in her for the morning");
	if (U.Ballast) Out.push_back("ballast: " + Kilos(U.Mass) + " on her driven wheels");
	if (!U.Beams.empty() && Out.empty()) Out.push_back("lamps");
	return Out;
}

std::string Sheet::Heading() const
{
	if (Lines.empty()) return "Nothing fitted: she is as she came";
	return "Upgrades weigh " + Kilos(UsedKg) + " of the " + Kilos(AllowanceKg) + " her engine can carry";
}

Sheet BuildSheet(const Book& B, const Fitted& F, double AllowanceKg)
{
	Sheet S;
	S.AllowanceKg = AllowanceKg;
	const Fitted Works = Working(B, F);
	for (const Upgrade& U : B.List)
	{
		double Effect = -1, WorkShare = -1;
		for (const auto& E : F)
			if (E.first == U.Id) Effect = E.second;
		if (Effect < 0) continue;
		for (const auto& E : Works)
			if (E.first == U.Id) WorkShare = E.second;
		SheetLine L;
		L.Id = U.Id;
		L.Label = U.Label;
		L.Kg = U.Mass;
		L.Does = DoesWords(U);
		if (!U.Ballast) S.UsedKg += U.Mass;
		const std::string Lack = Lacks(B, U, F);
		if (WorkShare <= 0 && !Lack.empty()) L.State = "does nothing: " + Lack;
		else if (Effect >= 0.999) L.State = "sound";
		else if (Effect <= 0.001) L.State = "worn out: does nothing until it is repaired";
		else L.State = "worn: gives " + Num(std::round(Effect * 100.0)) + " % of it";
		S.Lines.push_back(L);
	}
	return S;
}
} // namespace DeadIronVehicleUpgrades
