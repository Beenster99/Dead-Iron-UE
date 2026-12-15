#include "Loop/Capability.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "Loop/Words.h"
#include "Vehicle/SimJson.h"
#include "VehicleUpgrades/TruckCrane.h"
#include "VehicleUpgrades/VehicleUpgrades.h"

namespace DeadIronLoop
{
namespace
{
constexpr double G = 9.81;

bool IsGone(const std::vector<std::string>& Gone, const char* Id)
{
	return std::find(Gone.begin(), Gone.end(), Id) != Gone.end();
}

// "8.2 t" for 8200 kg; "750 kg" under a tonne.
std::string Weight(double Kg)
{
	char B[40];
	if (Kg >= 1000) std::snprintf(B, sizeof B, Kg >= 10000 ? "%.0f t" : "%.1f t", Kg / 1000.0);
	else std::snprintf(B, sizeof B, "%.0f kg", Kg);
	std::string S = B;
	// (2.0 t reads 2 t)
	const size_t P = S.find(".0 t");
	if (P != std::string::npos) S.erase(P, 2);
	return S;
}

std::string Metres(double M)
{
	char B[40];
	std::snprintf(B, sizeof B, "%.1f m", M);
	return B;
}

const char* SnowWords[] = {"poor in snow", "fair in snow", "good in snow", "made for snow"};
} // namespace

// ----- the list -----

bool Capabilities::operator==(const Capabilities& O) const
{
	return Save() == O.Save();
}

double Capabilities::Of(const std::string& Id) const
{
	if (Id == "winch") return WinchKg;
	if (Id == "winchLine") return WinchLine;
	if (Id == "rearWinch") return RearWinchKg;
	if (Id == "crane") return CraneKg;
	if (Id == "craneReach") return CraneReach;
	if (Id == "deck") return DeckKg;
	if (Id == "underlift") return UnderliftKg;
	if (Id == "tow") return TowKg;
	if (Id == "payload") return PayloadKg;
	if (Id == "wade") return WadeM;
	if (Id == "snow") return Snow;
	if (Id == "tracks") return Tracked ? 1 : 0;
	if (Id == "blade") return Blade ? 1 : 0;
	if (Id == "spade") return Spade ? 1 : 0;
	return -1;
}

const std::vector<std::string>& NeedIds()
{
	static const std::vector<std::string> Ids = {"winch", "winchLine", "rearWinch", "crane", "craneReach", "deck", "underlift",
		"tow", "payload", "wade", "snow", "tracks", "blade", "spade"};
	return Ids;
}

std::string Capabilities::Save() const
{
	LineOut W;
	W.D(WinchKg).D(WinchLine).D(RearWinchKg).D(CraneKg).D(CraneReach).D(DeckKg).D(UnderliftKg).D(TowKg).D(PayloadKg).D(WadeM).D(Snow);
	W.B(Tracked).B(Blade).B(Spade);
	return W.Str();
}

bool Capabilities::Load(const std::string& Text)
{
	LineIn L(Text);
	if (!L.More()) return false;
	WinchKg = L.D();
	WinchLine = L.D();
	RearWinchKg = L.D();
	CraneKg = L.D();
	CraneReach = L.D();
	DeckKg = L.D();
	UnderliftKg = L.D();
	TowKg = L.D();
	PayloadKg = L.D();
	WadeM = L.D();
	Snow = int(L.D());
	Tracked = L.B();
	Blade = L.B();
	Spade = L.B();
	return true;
}

std::string Capabilities::Words() const
{
	std::vector<std::string> W;
	if (WinchKg > 0) W.push_back("winch " + Weight(WinchKg) + (WinchLine > 0 ? " with " + std::to_string(int(std::lround(WinchLine))) + " m of line" : std::string()));
	if (RearWinchKg > 0) W.push_back("second winch " + Weight(RearWinchKg));
	if (CraneKg > 0) W.push_back("crane " + Weight(CraneKg) + (CraneReach > 0 ? ", reaches " + Metres(CraneReach) : std::string()));
	if (DeckKg > 0) W.push_back("carries a truck of " + Weight(DeckKg) + " on its deck");
	if (UnderliftKg > 0) W.push_back("underlift " + Weight(UnderliftKg));
	if (TowKg > 0) W.push_back("tows " + Weight(TowKg));
	if (PayloadKg > 0) W.push_back("carries " + Weight(PayloadKg));
	if (WadeM > 0) W.push_back("wades " + Metres(WadeM));
	if (Tracked) W.push_back("on tracks");
	if (Blade) W.push_back("dozer blade");
	if (Spade) W.push_back("recovery spade");
	W.push_back(SnowWords[std::min(3, std::max(0, Snow))]);
	std::string O;
	for (size_t I = 0; I < W.size(); ++I) O += (I ? ", " : "") + W[I];
	return O;
}

// ----- needs -----

bool Need::Parse(const std::string& Text, Need& Out)
{
	Out = Need();
	const size_t C = Text.find(':');
	Out.Id = Text.substr(0, C);
	if (C != std::string::npos) Out.Least = std::strtod(Text.c_str() + C + 1, nullptr);
	const auto& Ids = NeedIds();
	if (std::find(Ids.begin(), Ids.end(), Out.Id) == Ids.end()) return false;
	// (A bare id asks for any of it: more than none.)
	return true;
}

std::string Need::Words() const
{
	const bool bAny = Least <= 0;
	if (Id == "winch") return bAny ? "needs a winch" : "needs a " + Weight(Least) + " winch";
	if (Id == "winchLine") return "needs " + Metres(Least) + " of winch line";
	if (Id == "rearWinch") return bAny ? "needs a second winch" : "needs a second winch of " + Weight(Least);
	if (Id == "crane") return bAny ? "needs a crane" : "needs a crane (" + Weight(Least) + ")";
	if (Id == "craneReach") return "needs a crane reaching " + Metres(Least);
	if (Id == "deck") return bAny ? "needs a carrier deck" : "needs a carrier deck for " + Weight(Least);
	if (Id == "underlift") return bAny ? "needs an underlift" : "needs an underlift for " + Weight(Least);
	if (Id == "tow") return bAny ? "needs a tow hitch" : "needs " + Weight(Least) + " towing";
	if (Id == "payload") return bAny ? "needs a load bed" : "needs " + Weight(Least) + " payload";
	if (Id == "wade") return "needs to wade " + Metres(Least);
	if (Id == "snow") return Least >= 3 ? "needs chains or tracks" : Least >= 2 ? "needs to be good in snow" : "needs to manage snow";
	if (Id == "tracks") return "needs tracks";
	if (Id == "blade") return "needs a dozer blade";
	if (Id == "spade") return "needs a recovery spade";
	return "needs " + Id;
}

bool Meets(const Capabilities& C, const Need& N)
{
	const double V = C.Of(N.Id);
	if (V < 0) return false;
	return N.Least <= 0 ? V > 0 : V + 1e-9 >= N.Least;
}

bool MeetsAll(const Capabilities& C, const std::vector<Need>& Ns)
{
	for (const Need& N : Ns)
		if (!Meets(C, N)) return false;
	return true;
}

std::string Missing(const Capabilities& C, const std::vector<Need>& Ns)
{
	std::string O;
	for (const Need& N : Ns)
		if (!Meets(C, N)) O += (O.empty() ? "" : ", ") + N.Words();
	return O;
}

// ----- tuning -----

bool CapabilityTuning::Load(const DeadIronSim::Json& J)
{
	if (const DeadIronSim::Json* K = J.Get("kinds"); K && K->IsObject())
		for (const auto& KV : K->O)
		{
			Kind Ki;
			Ki.PayloadKg = KV.second.Num("payloadKg", 0);
			Ki.TowKg = KV.second.Num("towKg", 0);
			Kinds[KV.first] = Ki;
		}
	if (const DeadIronSim::Json* P = J.Get("payloadBy"); P && P->IsObject())
		for (const auto& KV : P->O)
			if (KV.second.IsNumber()) PayloadBy[KV.first] = KV.second.N;
	if (const DeadIronSim::Json* S = J.Get("snowBy"); S && S->IsObject())
		for (const auto& KV : S->O)
			if (KV.second.IsNumber()) SnowBy[KV.first] = int(KV.second.N);
	SnowOwn = int(J.Num("snowOwn", SnowOwn));
	WadeMargin = J.Num("wadeMargin", WadeMargin);
	return true;
}

// ----- worked out -----

Capabilities CapabilitiesOf(const CapabilityTuning& T, const CapabilityInputs& In)
{
	using DeadIronSim::Json;
	Capabilities C;
	const auto KindIt = T.Kinds.find(In.Kind);
	const CapabilityTuning::Kind Base = KindIt == T.Kinds.end() ? CapabilityTuning::Kind() : KindIt->second;
	// What works of what is on her (an upgrade lacking what it works through does nothing: V4).
	DeadIronVehicleUpgrades::Fitted Working = In.Upgrades ? DeadIronVehicleUpgrades::Working(*In.Upgrades, In.On) : In.On;
	auto Effect = [&](const std::string& Id) {
		for (const auto& E : Working)
			if (E.first == Id) return E.second;
		return 0.0;
	};

	if (const Json* J = In.Tuned)
	{
		// Her front winch (Sim/Recovery: a "winch" block, not a kind with `noWinch`), there while its part is.
		const Json* W = J->Get("winch");
		if (W && W->IsObject() && !J->Bool("noWinch") && !IsGone(In.Gone, "winch"))
		{
			C.WinchKg = W->Num("pull", 80000) / G;
			C.WinchLine = W->Num("maxCable", 30);
		}
		// Her second winch: the rear winch upgrade's edits turn it on (or her own, the Surveyor's bumper).
		const Json* R = J->Get("rearWinch");
		if (R && R->IsObject() && R->Num("on", 0) > 0.5 && !J->Bool("noWinch")) C.RearWinchKg = R->Num("pull", 80000) / G;
		// Her deck (Sim/Haul): the carrier's, a hauling kit's.
		if (const Json* D = J->Get("deck"); D && D->IsObject()) C.DeckKg = D->Num("capacity", 8000);
		// Her drawbar (Sim/Vehicle/Hitch): her tow hook, rated by her tuning's "tow" block, else her kind's.
		const Json* Tp = J->Get("towPoints");
		const bool bHook = Tp && Tp->Get("rear") && Tp->Get("rear")->IsArray();
		const bool bTrailer = J->Get("trailer") && J->Get("trailer")->IsObject();
		if (bHook && !bTrailer)
		{
			const Json* Tw = J->Get("tow");
			C.TowKg = Tw && Tw->IsObject() ? Tw->Num("rating", Base.TowKg) : Base.TowKg;
			if (const Json* U = J->Get("underlift"); U && U->IsObject() && U->Num("on") > 0.5) C.UnderliftKg = U->Num("capacity", 0);
		}
		// Her blade and spade (GroundKit).
		if (const Json* B = J->Get("blade"); B && B->IsObject() && B->Num("on") > 0) C.Blade = true;
		if (const Json* S = J->Get("spade"); S && S->IsObject() && S->Num("on") > 0) C.Spade = true;
		C.Tracked = J->Get("track") && J->Get("track")->IsObject();
		// How deep she wades: her engine's air, from her snorkel's head while it is on her, else her intake
		// (both m up her design frame from her own ground line), less a margin for spray and her bow wave.
		const Json* Ik = J->Get("intake");
		if (Ik && Ik->IsArray())
		{
			double Air = Ik->At(1);
			const Json* Sn = J->Get("snorkel");
			const Json* Head = Sn && Sn->IsObject() ? Sn->Get("head") : nullptr;
			if (Head && Head->IsArray() && !IsGone(In.Gone, "snorkel")) Air = std::max(Air, Head->At(1));
			C.WadeM = std::max(0.0, Air - T.WadeMargin);
		}
		// What she carries: her kind's rated load where she has a load floor, more with heavier springs.
		if (J->Get("loadFloor") && J->Get("loadFloor")->IsObject())
		{
			double P = Base.PayloadKg;
			for (const auto& KV : T.PayloadBy)
				if (const double E = Effect(KV.first); E >= 0.5) P *= 1 + (KV.second - 1) * E;
			C.PayloadKg = P;
		}
	}
	// Her crane: an upgrade's, rated close in with its legs down, or her own.
	if (In.Upgrades)
	{
		const DeadIronVehicleUpgrades::CraneRig Rig = DeadIronVehicleUpgrades::RigOf(*In.Upgrades, Working);
		if (Rig && Rig.Effect >= 0.5)
		{
			C.CraneKg = DeadIronVehicleUpgrades::Rated(Rig, Rig.Crane->Crane.ReachMin, true);
			C.CraneReach = Rig.Crane->Crane.ReachMax;
		}
	}
	if (In.OwnCraneKg > C.CraneKg)
	{
		C.CraneKg = In.OwnCraneKg;
		C.CraneReach = In.OwnCraneReach;
	}
	// Snow: tracks are made for it; else the best tyres on her.
	C.Snow = C.Tracked ? 3 : T.SnowOwn;
	if (!C.Tracked)
	{
		bool bTyres = false;
		int Best = -1;
		for (const auto& KV : T.SnowBy)
			if (Effect(KV.first) >= 0.5)
			{
				bTyres = true;
				Best = std::max(Best, KV.second);
			}
		if (bTyres) C.Snow = Best;
	}
	return C;
}
} // namespace DeadIronLoop
