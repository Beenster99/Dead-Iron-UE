#include "Director/Director.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "Vehicle/SimJson.h"

namespace DeadIronDirector
{
const char* SourceName(Source S)
{
	switch (S)
	{
	case Source::Board: return "board";
	case Source::CB: return "cb";
	case Source::Chance: return "chance";
	default: return "?";
	}
}

static bool SourceByName(const std::string& N, Source& Out)
{
	for (int I = 0; I < int(Source::Count); ++I)
		if (N == SourceName(Source(I)))
		{
			Out = Source(I);
			return true;
		}
	return false;
}

Stream::Stream(uint32_t Seed) : S(Seed % 2147483646u + 1u) {}

double Stream::Next()
{
	S = uint32_t((uint64_t(S) * 16807u) % 2147483647u);
	return double(S - 1) / 2147483646.0;
}

uint32_t Mix(uint32_t Seed, uint32_t N)
{
	// (A small integer hash: splitmix's finaliser on the two together.)
	uint64_t Z = (uint64_t(Seed) << 32) ^ (uint64_t(N) * 0x9E3779B97F4A7C15ull);
	Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
	Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
	Z ^= Z >> 31;
	return uint32_t(Z ^ (Z >> 32));
}

bool Director::Read(const DeadIronSim::Json& J, std::string* Error)
{
	if (!J.IsObject())
	{
		if (Error) *Error = "director: not an object";
		return false;
	}
	if (const DeadIronSim::Json* S = J.Get("sites")) SiteTune.Read(*S);
	if (const DeadIronSim::Json* D = J.Get("deal"))
	{
		for (int I = 0; I < int(Source::Count); ++I)
		{
			if (const DeadIronSim::Json* O = D->Get("open")) Tune.Open[I] = int(O->Num(SourceName(Source(I)), Tune.Open[I]));
			if (const DeadIronSim::Json* E = D->Get("every")) Tune.Every[I] = E->Num(SourceName(Source(I)), Tune.Every[I]);
		}
		Tune.FirstCB = D->Num("firstCB", Tune.FirstCB);
		Tune.Apart = D->Num("apart", Tune.Apart);
		Tune.PlayerClear = D->Num("playerClear", Tune.PlayerClear);
		if (const DeadIronSim::Json* P = D->Get("chanceNear"))
			if (P->Size() >= 2)
			{
				Tune.ChanceNear[0] = P->At(0);
				Tune.ChanceNear[1] = P->At(1);
			}
		Tune.ComeUpon = D->Num("comeUpon", Tune.ComeUpon);
		Tune.ChanceGone = D->Num("chanceGone", Tune.ChanceGone);
		Tune.ChanceLife = D->Num("chanceLife", Tune.ChanceLife);
		if (const DeadIronSim::Json* P = D->Get("tierFar"))
			for (size_t I = 0; I < 5 && I < P->Size(); ++I) Tune.TierFar[I] = P->At(I);
		Tune.Recent = int(D->Num("recent", Tune.Recent));
		if (const DeadIronSim::Json* P = D->Get("capShare"))
			if (P->Size() >= 2)
			{
				Tune.CapShare[0] = P->At(0);
				Tune.CapShare[1] = P->At(1);
			}
		Tune.FleetBias = D->Num("fleetBias", Tune.FleetBias);
	}
	BaseTune = Tune;
	Types.clear();
	if (const DeadIronSim::Json* T = J.Get("types"))
		for (const DeadIronSim::Json& Q : T->A)
		{
			TypeRule R;
			R.Type = Q.Str("type");
			R.Tier = int(Q.Num("tier", 1));
			R.Weight = Q.Num("weight", 1);
			R.Job = Q.Str("job");
			auto Strings = [&Q](const char* K, std::vector<std::string>& Out) {
				if (const DeadIronSim::Json* L = Q.Get(K))
					for (const DeadIronSim::Json& V : L->A) Out.push_back(V.S);
			};
			std::vector<std::string> Spots, From;
			Strings("spots", Spots);
			Strings("from", From);
			Strings("conditions", R.Conditions);
			Strings("kinds", R.Kinds);
			Strings("goals", R.Goals);
			Strings("needs", R.Needs);
			R.Words = Q.Str("words");
			for (const std::string& S : Spots)
			{
				Spot K;
				if (SpotByName(S, K)) R.Spots.push_back(K);
				else if (Error) *Error += "director: " + R.Type + ": no spot \"" + S + "\"; ";
			}
			for (const std::string& S : From)
			{
				Source K;
				if (SourceByName(S, K)) R.From[int(K)] = true;
				else if (Error) *Error += "director: " + R.Type + ": no source \"" + S + "\"; ";
			}
			if (const DeadIronSim::Json* L = Q.Get("lies"))
				for (const DeadIronSim::Json& LJ : L->A)
				{
					LieRule Lr;
					Lr.Lie = LJ.Str("lie");
					Lr.Setting = LJ.Str("setting");
					Lr.Weight = LJ.Num("weight", 1);
					Lr.Condition = LJ.Str("condition");
					if (const DeadIronSim::Json* LS = LJ.Get("spots"))
						for (const DeadIronSim::Json& V : LS->A)
						{
							Spot K;
							if (SpotByName(V.S, K)) Lr.Spots.push_back(K);
							else if (Error) *Error += "director: " + R.Type + ": lie " + Lr.Lie + ": no spot \"" + V.S + "\"; ";
						}
					if (!Lr.Lie.empty() && !Lr.Spots.empty()) R.Lies.push_back(std::move(Lr));
				}
			if (const DeadIronSim::Json* L = Q.Get("variants"))
				for (const DeadIronSim::Json& VJ : L->A)
				{
					Variant V;
					V.Id = VJ.Str("id");
					V.Tier = int(VJ.Num("tier", R.Tier));
					V.PayBy = VJ.Num("payBy", 1);
					V.Weight = VJ.Num("weight", 1);
					V.Words = VJ.Str("words");
					V.When = VJ.Str("when");
					auto VStrings = [&VJ](const char* K, std::vector<std::string>& Out) {
						if (const DeadIronSim::Json* VL = VJ.Get(K))
							for (const DeadIronSim::Json& E : VL->A) Out.push_back(E.S);
					};
					VStrings("kinds", V.Kinds);
					VStrings("conditions", V.Conditions);
					VStrings("needs", V.Needs);
					if (V.Id.empty() || V.Needs.empty())
					{
						if (Error) *Error += "director: " + R.Type + ": a variant needs an id and needs; ";
						continue;
					}
					if (!V.When.empty() && V.When != "snow" && Error) *Error += "director: " + R.Type + ": variant " + V.Id + ": no \"when\" \"" + V.When + "\"; ";
					R.Variants.push_back(std::move(V));
				}
			if (R.Kinds.empty()) R.Kinds.push_back("ranger");
			if (R.Type.empty() || R.Spots.empty()) continue;
			Types.push_back(std::move(R));
		}
	return !Types.empty();
}

bool Director::Load(const std::string& Path, std::string* Error)
{
	DeadIronSim::Json J;
	return DeadIronSim::Json::ParseFile(Path, J, Error) && Read(J, Error);
}

void Director::Begin(uint32_t Seed, std::vector<Site> Pool, Point Yard)
{
	GameSeed = Seed;
	Sites = std::move(Pool);
	YardAt = Yard;
	Dealt = 0;
	bStarted = false;
	Deals.clear();
	RecentSites.clear();
	for (double& N : Next) N = 0;
}

const TypeRule* Director::Rule(const std::string& Type) const
{
	for (const TypeRule& R : Types)
		if (R.Type == Type) return &R;
	return nullptr;
}

const Variant* TypeRule::FindVariant(const std::string& Id) const
{
	if (Id.empty()) return nullptr;
	for (const Variant& V : Variants)
		if (V.Id == Id) return &V;
	return nullptr;
}

const Variant* Director::VariantOf(const Deal& D) const
{
	const TypeRule* R = Rule(D.Type);
	return R ? R->FindVariant(D.Variant) : nullptr;
}

std::string Director::PickVariant(const TypeRule& R, int TierOpen, uint32_t Luck) const
{
	// (Its own stream: the deal's place, kind and condition come out as they always did.)
	Stream V(Mix(Luck, 4241u));
	std::vector<const Variant*> Fit;
	bool bAnyCan = false;
	for (const Variant& X : R.Variants)
		if (X.Tier <= TierOpen && (X.When.empty() || (X.When == "snow" && bSnowLying)) && X.Weight > 0)
		{
			Fit.push_back(&X);
			bAnyCan = bAnyCan || Can(X.Needs);
		}
	if (Fit.empty() || V.Next() >= Tune.CapShare[bAnyCan ? 1 : 0]) return std::string();
	double Sum = 0;
	for (const Variant* X : Fit) Sum += X->Weight * (Can(X->Needs) ? Tune.FleetBias : 1.0);
	double Pick = V.Next() * Sum;
	for (const Variant* X : Fit)
	{
		Pick -= X->Weight * (Can(X->Needs) ? Tune.FleetBias : 1.0);
		if (Pick < 0) return X->Id;
	}
	return Fit.back()->Id;
}

const Deal* Director::Find(int N) const
{
	for (const Deal& D : Deals)
		if (D.N == N) return &D;
	return nullptr;
}

const Deal* Director::FindByContract(int Id) const
{
	if (Id == 0) return nullptr;
	for (const Deal& D : Deals)
		if (D.Contract == Id) return &D;
	return nullptr;
}

int Director::Live(Source S) const
{
	int N = 0;
	for (const Deal& D : Deals)
		if (!D.bEnded && D.From == S) ++N;
	return N;
}

void Director::SetExtras(const DealExtras& E)
{
	Tune = BaseTune;
	for (int I = 0; I < int(Source::Count); ++I)
	{
		Tune.Open[I] = BaseTune.Open[I] + std::max(0, E.Open[I]);
		Tune.Every[I] = BaseTune.Every[I] * std::clamp(E.EveryTimes[I], 0.1, 10.0);
	}
	Tune.CBFar = std::max(1.0, E.CBFar);
}

bool Director::Fits(const Site& S, const TypeRule& R, Source From, const std::vector<Point>& Players) const
{
	if (std::find(R.Spots.begin(), R.Spots.end(), S.Kind) == R.Spots.end()) return false;
	// (A tier's reach is from the yard; a chance encounter is wherever the team is.)
	if (From != Source::Chance && S.FromYard > Tune.TierFar[std::clamp(R.Tier, 1, 5) - 1] * (From == Source::CB ? Tune.CBFar : 1.0)) return false;
	if (std::find(RecentSites.begin(), RecentSites.end(), S.Id) != RecentSites.end()) return false;
	for (const Deal& D : Deals)
	{
		if (D.bEnded) continue;
		const Site* O = SiteOf(D);
		if (O && DistanceTo(O->X, O->Z, S.X, S.Z) < Tune.Apart) return false;
	}
	double Nearest = 1e18;
	for (const Point& P : Players) Nearest = std::min(Nearest, DistanceTo(P.X, P.Z, S.X, S.Z));
	if (From == Source::Chance) return !Players.empty() && Nearest >= Tune.ChanceNear[0] && Nearest <= Tune.ChanceNear[1];
	return Nearest >= Tune.PlayerClear;
}

bool Director::PickSite(const TypeRule& R, Source From, const std::vector<Point>& Players, Stream& Luck, int& Out) const
{
	// For a chance deal, near one player (picked by the luck); for the rest, anywhere that fits.
	std::vector<Point> For = Players;
	if (From == Source::Chance && !Players.empty()) For = {Players[size_t(Luck.Pick(int(Players.size())))]};
	std::vector<int> Fit;
	for (const Site& S : Sites)
		if (Fits(S, R, From, For))
		{
			// (Chance: and not too near anyone else either.)
			bool bClear = true;
			if (From == Source::Chance)
				for (const Point& P : Players)
					if (DistanceTo(P.X, P.Z, S.X, S.Z) < Tune.ChanceNear[0]) bClear = false;
			if (bClear) Fit.push_back(S.Id);
		}
	if (Fit.empty()) return false;
	Out = Fit[size_t(Luck.Pick(int(Fit.size())))];
	return true;
}

bool Director::DealNow(Source From, double Now, const std::vector<Point>& Players, int TierOpen, const std::string& Type, Deal& Out,
	const std::string& ForceVariant, const std::string& For)
{
	const uint32_t Luck = Mix(GameSeed, uint32_t(Dealt + 1));
	Stream R(Luck);
	R.Next();
	// The rules this source may deal, weighted, tried in a dealt order until one has a place.
	std::vector<const TypeRule*> Can;
	for (const TypeRule& T : Types)
		if (T.From[int(From)] && T.Tier <= TierOpen && (Type.empty() || T.Type == Type)) Can.push_back(&T);
	for (int Tries = 0; Tries < 8 && !Can.empty(); ++Tries)
	{
		// (Leads: a wreck is likelier while a commission wants a kind the team hasn't got.)
		auto WeightOf = [this](const TypeRule* T) { return std::max(0.0, T->Weight) * (!LeadKinds.empty() && !T->Lies.empty() ? LeadWeight : 1.0); };
		double Sum = 0;
		for (const TypeRule* T : Can) Sum += WeightOf(T);
		double Pick = R.Next() * Sum;
		size_t I = 0;
		for (; I + 1 < Can.size(); ++I)
		{
			Pick -= WeightOf(Can[I]);
			if (Pick < 0) break;
		}
		const TypeRule& T = *Can[I];
		int Site = -1;
		if (!PickSite(T, From, Players, R, Site))
		{
			Can.erase(Can.begin() + long(I));
			continue;
		}
		Deal D;
		D.N = ++Dealt;
		D.Type = T.Type;
		D.From = From;
		D.Site = Site;
		D.Kind = T.Kinds[size_t(R.Pick(int(T.Kinds.size())))];
		D.Condition = T.Conditions.empty() ? std::string() : T.Conditions[size_t(R.Pick(int(T.Conditions.size())))];
		D.Job = T.Job;
		D.For = For;
		// (L1) One of its harder forms, which asks for kit: its own kinds and conditions where it has them.
		D.Variant = ForceVariant == "-" ? std::string() : !ForceVariant.empty() ? (T.FindVariant(ForceVariant) ? ForceVariant : std::string()) : PickVariant(T, TierOpen, Luck);
		if (const Variant* V = T.FindVariant(D.Variant))
		{
			Stream VR(Mix(Luck, 4243u));
			if (!V->Kinds.empty()) D.Kind = V->Kinds[size_t(VR.Pick(int(V->Kinds.size())))];
			if (!V->Conditions.empty()) D.Condition = V->Conditions[size_t(VR.Pick(int(V->Conditions.size())))];
		}
		// A wreck: how she lies, of those that fit her place (none fit: another place or type).
		if (!T.Lies.empty())
		{
			const DeadIronDirector::Site& At = Sites[size_t(Site)];
			std::vector<const LieRule*> Fit;
			double LSum = 0;
			for (const LieRule& L : T.Lies)
				if (std::find(L.Spots.begin(), L.Spots.end(), At.Kind) != L.Spots.end() && (L.Setting.empty() || L.Setting == At.Setting) && L.Weight > 0)
				{
					Fit.push_back(&L);
					LSum += L.Weight;
				}
			if (Fit.empty())
			{
				--Dealt;
				Can.erase(Can.begin() + long(I));
				continue;
			}
			double LPick = R.Next() * LSum;
			const LieRule* Got = Fit.back();
			for (const LieRule* L : Fit)
			{
				LPick -= L->Weight;
				if (LPick < 0)
				{
					Got = L;
					break;
				}
			}
			D.Lie = Got->Lie;
			if (!Got->Condition.empty()) D.Condition = Got->Condition;
			// A lead: the kind a commission is after (its own stream, so a game with no leads deals as before).
			if (!LeadKinds.empty())
			{
				Stream L(Mix(Luck, 104729u));
				if (L.Next() < LeadChance) D.Kind = LeadKinds[size_t(L.Pick(int(LeadKinds.size())))];
			}
		}
		D.Dealt = Now;
		D.Luck = Mix(Luck, 7919u);
		Deals.push_back(D);
		RecentSites.push_back(Site);
		while (int(RecentSites.size()) > Tune.Recent) RecentSites.erase(RecentSites.begin());
		Out = D;
		return true;
	}
	return false;
}

void Director::SetLeads(const std::vector<std::string>& Kinds, double Chance, double Weight)
{
	LeadKinds = Kinds;
	LeadChance = std::clamp(Chance, 0.0, 1.0);
	LeadWeight = std::max(1.0, Weight);
}

std::vector<Deal> Director::Step(double Now, const std::vector<Point>& Players, int TierOpen)
{
	std::vector<Deal> Out;
	if (Sites.empty() || Types.empty()) return Out;
	if (!bStarted)
	{
		bStarted = true;
		Next[int(Source::Board)] = Now;
		Next[int(Source::CB)] = Now + Tune.FirstCB;
		Next[int(Source::Chance)] = Now + Tune.Every[int(Source::Chance)] * 0.5;
	}
	Prune(Now);
	for (int I = 0; I < int(Source::Count); ++I)
	{
		const Source S = Source(I);
		if (S == Source::Chance && Players.empty()) continue;
		// The board fills at once at the start (its first cards are up when the team arrives).
		while (Live(S) < Tune.Open[I] && Now >= Next[I])
		{
			Deal D;
			const bool bOk = DealNow(S, Now, Players, TierOpen, std::string(), D);
			Stream R(Mix(GameSeed, uint32_t(Dealt) * 31u + uint32_t(I)));
			const double Gap = Tune.Every[I] * (0.6 + 0.8 * R.Next());
			if (!bOk)
			{
				// (Nothing fits now: look again in a while.)
				Next[I] = Now + std::min(Gap, 30.0);
				break;
			}
			Out.push_back(D);
			if (!(S == Source::Board && Live(S) < Tune.Open[I] && Dealt <= Tune.Open[I])) Next[I] = Now + Gap;
		}
	}
	return Out;
}

std::vector<int> Director::ComeUpon(const std::vector<Point>& Players) const
{
	std::vector<int> Out;
	for (const Deal& D : Deals)
	{
		if (D.bEnded || D.From != Source::Chance || D.Contract != 0) continue;
		const Site* S = SiteOf(D);
		for (const Point& P : Players)
			if (S && DistanceTo(P.X, P.Z, S->X, S->Z) <= Tune.ComeUpon)
			{
				Out.push_back(D.N);
				break;
			}
	}
	return Out;
}

std::vector<int> Director::Stale(double Now, const std::vector<Point>& Players) const
{
	std::vector<int> Out;
	for (const Deal& D : Deals)
	{
		if (D.bEnded || D.From != Source::Chance || D.Contract != 0 || Now - D.Dealt < Tune.ChanceLife) continue;
		const Site* S = SiteOf(D);
		double Nearest = 1e18;
		for (const Point& P : Players) Nearest = std::min(Nearest, S ? DistanceTo(P.X, P.Z, S->X, S->Z) : 1e18);
		if (Nearest >= Tune.ChanceGone) Out.push_back(D.N);
	}
	return Out;
}

void Director::Posted(int N, int ContractId)
{
	for (Deal& D : Deals)
		if (D.N == N) D.Contract = ContractId;
}

void Director::HeardFrom(int N, Point At)
{
	for (Deal& D : Deals)
		if (D.N == N)
		{
			D.bHeardAway = true;
			D.FromX = At.X;
			D.FromZ = At.Z;
		}
}

void Director::Ended(int N, double Now)
{
	for (Deal& D : Deals)
		if (D.N == N && !D.bEnded)
		{
			D.bEnded = true;
			D.EndedAt = Now;
			// (A new one of its source a while after: not the instant one goes.)
			const int I = int(D.From);
			Stream R(Mix(GameSeed, uint32_t(N) * 131u));
			Next[I] = std::max(Next[I], Now + Tune.Every[I] * (0.3 + 0.4 * R.Next()));
		}
}

void Director::Prune(double Now)
{
	// (Ended deals are kept an hour of play, so their trucks can be cleared, then dropped to keep the save small.)
	Deals.erase(std::remove_if(Deals.begin(), Deals.end(), [Now](const Deal& D) { return D.bEnded && Now - D.EndedAt > 3600.0; }), Deals.end());
}

namespace
{
std::string Quote(const std::string& S)
{
	std::string Out = "\"";
	for (const char C : S)
	{
		if (C == '"' || C == '\\') Out += '\\';
		if (C == '\n') Out += "\\n";
		else Out += C;
	}
	return Out + "\"";
}
std::string Num(double V)
{
	char B[64];
	std::snprintf(B, sizeof(B), "%.17g", V);
	return B;
}
} // namespace

std::string Director::Save() const
{
	std::string S = "{\"v\":1,\"seed\":" + Num(GameSeed) + ",\"dealt\":" + Num(Dealt) + ",\"started\":" + (bStarted ? "true" : "false") + ",\"next\":[";
	for (int I = 0; I < int(Source::Count); ++I) S += (I ? "," : "") + Num(Next[I]);
	S += "],\"recent\":[";
	for (size_t I = 0; I < RecentSites.size(); ++I) S += (I ? "," : "") + Num(RecentSites[I]);
	S += "],\"deals\":[";
	for (size_t I = 0; I < Deals.size(); ++I)
	{
		const Deal& D = Deals[I];
		S += std::string(I ? "," : "") + "{\"n\":" + Num(D.N) + ",\"type\":" + Quote(D.Type) + ",\"from\":" + Quote(SourceName(D.From)) + ",\"site\":" + Num(D.Site) +
			",\"kind\":" + Quote(D.Kind) + ",\"condition\":" + Quote(D.Condition) + ",\"job\":" + Quote(D.Job) + ",\"dealt\":" + Num(D.Dealt) +
			",\"luck\":" + Num(D.Luck) + ",\"contract\":" + Num(D.Contract) + ",\"ended\":" + (D.bEnded ? "true" : "false") + ",\"endedAt\":" + Num(D.EndedAt) +
			",\"lie\":" + Quote(D.Lie) + ",\"away\":" + (D.bHeardAway ? "true" : "false") + ",\"fromX\":" + Num(D.FromX) + ",\"fromZ\":" + Num(D.FromZ) +
			",\"variant\":" + Quote(D.Variant) + ",\"for\":" + Quote(D.For) + "}";
	}
	return S + "]}";
}

bool Director::Restore(const std::string& Text)
{
	DeadIronSim::Json J;
	if (!DeadIronSim::Json::Parse(Text, J) || !J.IsObject() || J.Num("v") != 1) return false;
	if (uint32_t(J.Num("seed")) != GameSeed) return false;
	Dealt = int(J.Num("dealt"));
	bStarted = J.Bool("started");
	if (const DeadIronSim::Json* N = J.Get("next"))
		for (int I = 0; I < int(Source::Count) && I < int(N->Size()); ++I) Next[I] = N->At(size_t(I));
	RecentSites.clear();
	if (const DeadIronSim::Json* R = J.Get("recent"))
		for (size_t I = 0; I < R->Size(); ++I) RecentSites.push_back(int(R->At(I)));
	Deals.clear();
	if (const DeadIronSim::Json* L = J.Get("deals"))
		for (const DeadIronSim::Json& Q : L->A)
		{
			Deal D;
			D.N = int(Q.Num("n"));
			D.Type = Q.Str("type");
			SourceByName(Q.Str("from"), D.From);
			D.Site = int(Q.Num("site", -1));
			if (D.Site >= int(Sites.size())) continue;   // (a pool that changed: the deal is dropped)
			D.Kind = Q.Str("kind");
			D.Condition = Q.Str("condition");
			D.Job = Q.Str("job");
			D.Dealt = Q.Num("dealt");
			D.Luck = uint32_t(Q.Num("luck"));
			D.Contract = int(Q.Num("contract"));
			D.bEnded = Q.Bool("ended");
			D.EndedAt = Q.Num("endedAt");
			D.Lie = Q.Str("lie");
			D.bHeardAway = Q.Bool("away");
			D.FromX = Q.Num("fromX");
			D.FromZ = Q.Num("fromZ");
			D.Variant = Q.Str("variant");
			D.For = Q.Str("for");
			Deals.push_back(D);
		}
	return true;
}
} // namespace DeadIronDirector
