#include "Loop/Commission.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <sstream>

#include "Loop/Words.h"
#include "Vehicle/SimJson.h"

namespace DeadIronLoop
{
namespace
{
const char* const CustomerWords[] = {"working", "collector", "trade"};
const char* const StepWords[] = {"offered", "taken", "called", "arrived", "accepted", "gone"};
const char* const SystemWords[] = {"electrical", "ignition", "fuel", "lubrication", "cooling", "engine", "drivetrain", "brakes", "steering", "tyres"};

// Dead Iron's small random stream (as the director's): the same seed, the same numbers, 0..1.
struct Rand
{
	uint32_t S;
	explicit Rand(uint32_t Seed) : S(Seed ? Seed : 0x9E3779B9u) {}
	double Next()
	{
		S ^= S << 13;
		S ^= S >> 17;
		S ^= S << 5;
		return double(S % 1000003u) / 1000003.0;
	}
	int Pick(int N) { return N <= 0 ? 0 : std::min(N - 1, int(Next() * N)); }
};
uint32_t MixSeed(uint32_t Seed, uint32_t N)
{
	uint32_t H = (Seed * 2654435761u) ^ ((N + 0x7F4A7C15u) * 40503u);
	H ^= H >> 15;
	H *= 2246822519u;
	H ^= H >> 13;
	return H ? H : 1u;
}

bool Has(const std::vector<std::string>& L, const std::string& S) { return std::find(L.begin(), L.end(), S) != L.end(); }

std::string Cap(std::string S)
{
	if (!S.empty() && S[0] >= 'a' && S[0] <= 'z') S[0] = char(S[0] - 'a' + 'A');
	return S;
}

std::string Join(const std::vector<std::string>& L, const char* Last = " and ")
{
	std::string O;
	const bool bSemi = std::string(Last) == "; ";
	for (size_t I = 0; I < L.size(); ++I)
	{
		if (I > 0) O += I + 1 == L.size() || bSemi ? Last : ", ";
		O += L[I];
	}
	return O;
}

std::string Lower(std::string S)
{
	if (!S.empty() && S[0] >= 'A' && S[0] <= 'Z') S[0] = char(S[0] - 'A' + 'a');
	return S;
}

// A noun with "a" or "an".
std::string An(const std::string& Noun)
{
	if (Noun.empty()) return Noun;
	const char C = char(std::tolower((unsigned char)Noun[0]));
	return (C == 'a' || C == 'e' || C == 'i' || C == 'o' || C == 'u' ? "an " : "a ") + Noun;
}

bool InSystems(const TruckLook& L, std::initializer_list<const char*> Systems, std::string* First = nullptr)
{
	for (const std::string& F : L.FaultSystems)
		for (const char* S : Systems)
			if (F == S)
			{
				if (First) *First = F;
				return true;
			}
	return false;
}

void ReadItems(const DeadIronSim::Json* A, bool bMust, std::vector<BriefItem>& Out)
{
	if (!A || !A->IsArray()) return;
	for (const DeadIronSim::Json& E : A->A)
	{
		BriefItem I;
		I.Id = E.Str("id");
		I.Arg = E.Str("arg");
		I.bMust = bMust;
		if (Has(ItemIds(), I.Id)) Out.push_back(I);
	}
}

std::vector<std::string> Strings(const DeadIronSim::Json* A)
{
	std::vector<std::string> Out;
	if (A && A->IsArray())
		for (const DeadIronSim::Json& E : A->A)
			if (E.T == DeadIronSim::Json::Type::String) Out.push_back(E.S);
	return Out;
}
} // namespace

const char* CustomerWord(ECustomer C) { return CustomerWords[size_t(C) < 3 ? size_t(C) : 0]; }
bool CustomerOf(const std::string& Word, ECustomer& Out)
{
	for (size_t I = 0; I < 3; ++I)
		if (Word == CustomerWords[I])
		{
			Out = ECustomer(I);
			return true;
		}
	return false;
}
const char* StepWord(Commission::EStep S) { return StepWords[size_t(S) < 6 ? size_t(S) : 0]; }
const char* FaultSystemWord(int System) { return System >= 0 && System < 10 ? SystemWords[System] : "other"; }

const std::vector<std::string>& ItemIds()
{
	static const std::vector<std::string> Ids = {"yours", "runs", "drives", "brakes", "can", "colour", "sound", "complete", "body", "restored", "original", "clean"};
	return Ids;
}

std::string BriefItem::Words() const
{
	if (Id == "yours") return "One you've done up, not a dealer's";
	if (Id == "runs") return "Starts and runs";
	if (Id == "drives") return "Drives, on all its wheels";
	if (Id == "brakes") return "Sound brakes";
	if (Id == "can")
	{
		Need N;
		if (!Need::Parse(Arg, N)) return "Fitted with " + Arg;
		if (N.Id == "winch") return "A working winch";
		if (N.Id == "rearWinch") return "A working rear winch";
		if (N.Id == "snow") return N.Least >= 3 ? "Chains or tracks for the snow" : "Good in snow (mud tyres or chains)";
		if (N.Id == "wade")
		{
			char B[64];
			std::snprintf(B, sizeof B, "Wades %.1f m (a snorkel)", N.Least);
			return B;
		}
		return Cap(N.Words().substr(N.Words().rfind("needs ", 0) == 0 ? 6 : 0));
	}
	if (Id == "colour") return "Painted " + Arg + " all over";
	if (Id == "sound") return "No rust holes";
	if (Id == "complete") return "Nothing missing";
	if (Id == "body") return "Body " + Arg + " or better";
	if (Id == "restored") return "Restored by you";
	if (Id == "original") return "No modern kit";
	if (Id == "clean") return "Washed clean";
	return Id;
}

bool CommissionTuning::Load(const DeadIronSim::Json& J)
{
	if (!J.IsObject()) return false;
	if (const DeadIronSim::Json* D = J.Get("deal"))
	{
		First = D->Num("first", First);
		Every = D->Num("every", Every);
		Open = int(D->Num("open", Open));
		BoardMinutes = D->Num("boardMinutes", BoardMinutes);
	}
	if (const DeadIronSim::Json* C = J.Get("check"))
	{
		ColourShare = C->Num("colourShare", ColourShare);
		HoleMost = C->Num("holeMost", HoleMost);
		CleanMost = C->Num("cleanMost", CleanMost);
		RanWithin = C->Num("ranWithin", RanWithin);
		YoursLeast = C->Num("yoursLeast", YoursLeast);
		RestoredLeast = C->Num("restoredLeast", RestoredLeast);
		ExtraShare = C->Num("extraShare", ExtraShare);
		if (const DeadIronSim::Json* B = C->Get("bodyCuts"))
			for (const auto& E : B->O)
				if (E.second.IsNumber()) BodyCuts[E.first] = E.second.N;
	}
	if (const DeadIronSim::Json* C = J.Get("colours"))
		for (const auto& E : C->O)
			if (E.second.IsNumber()) Colours[E.first] = int(E.second.N);
	if (const DeadIronSim::Json* M = J.Get("modern")) Modern = Strings(M->Get("upgrades"));
	if (const DeadIronSim::Json* Ti = J.Get("tiers"))
		for (const auto& E : Ti->O)
			if (E.second.IsNumber()) Tiers[E.first] = int(E.second.N);
	if (const DeadIronSim::Json* Co = J.Get("collect"))
		for (const auto& E : Co->O)
			if (E.second.T == DeadIronSim::Json::Type::String && E.first != "about") Collect[E.first] = E.second.S;
	if (const DeadIronSim::Json* Le = J.Get("leads"))
	{
		LeadKinds = Strings(Le->Get("kinds"));
		LeadChance = Le->Num("chance", LeadChance);
		LeadWeight = Le->Num("weight", LeadWeight);
	}
	if (const DeadIronSim::Json* R = J.Get("rigs"))
		for (const auto& E : R->O)
			if (E.second.IsObject()) Rigs[E.first] = {E.second.Str("tow"), E.second.Str("trailer")};
	const DeadIronSim::Json* Cs = J.Get("customers");
	if (!Cs) return false;
	bool bAll = true;
	for (int I = 0; I < int(ECustomer::Count); ++I)
	{
		const DeadIronSim::Json* E = Cs->Get(CustomerWords[I]);
		if (!E)
		{
			bAll = false;
			continue;
		}
		Customer& C = Customers[I];
		C.Share = E->Num("share", C.Share);
		C.LateFloor = E->Num("lateFloor", C.LateFloor);
		C.Collect = E->Num("collect", C.Collect);
		if (const DeadIronSim::Json* H = E->Get("hours"))
		{
			C.Hours[0] = H->At(0, C.Hours[0]);
			C.Hours[1] = H->At(1, C.Hours[1]);
		}
		if (const DeadIronSim::Json* X = E->Get("extrasCount"))
		{
			C.ExtrasCount[0] = int(X->At(0, C.ExtrasCount[0]));
			C.ExtrasCount[1] = int(X->At(1, C.ExtrasCount[1]));
		}
		C.Kinds = Strings(E->Get("kinds"));
		C.Reasons = Strings(E->Get("reasons"));
		C.People.clear();
		if (const DeadIronSim::Json* P = E->Get("people"))
			for (const DeadIronSim::Json& Pe : P->A) C.People.push_back({Pe.Str("name"), Pe.Str("what"), Pe.Str("at")});
		C.Must.clear();
		C.MustOneOf.clear();
		C.Extras.clear();
		ReadItems(E->Get("must"), true, C.Must);
		ReadItems(E->Get("mustOneOf"), true, C.MustOneOf);
		ReadItems(E->Get("extras"), false, C.Extras);
		if (C.Kinds.empty() || C.People.empty()) bAll = false;
	}
	return bAll;
}

// ----- checking -----

std::vector<CheckLine> Check(const std::vector<BriefItem>& Items, const TruckLook& L, const CommissionTuning& T)
{
	std::vector<CheckLine> Out;
	for (const BriefItem& I : Items)
	{
		CheckLine C;
		C.Item = I;
		std::string Sys;
		if (I.Id == "yours")
		{
			if (L.bDealer) C.Why = "that's a dealer's truck: I could have bought that myself";
			else if (L.Restored < T.YoursLeast) C.Why = "it's just as you got it: I want one you've done up";
		}
		else if (I.Id == "runs")
		{
			if (InSystems(L, {"electrical", "ignition", "fuel", "engine"}, &Sys)) C.Why = "it has " + An(Sys) + " fault to put right";
			else if (!L.bRuns) C.Why = "I haven't seen it run: start it up for me";
		}
		else if (I.Id == "drives")
		{
			if (L.WheelsOff > 0) C.Why = L.WheelsOff == 1 ? "a wheel is off it" : "wheels are off it";
			else if (InSystems(L, {"drivetrain", "tyres", "steering"}, &Sys)) C.Why = Sys == "tyres" ? "a tyre wants seeing to" : "its " + Sys + " has a fault";
		}
		else if (I.Id == "brakes")
		{
			if (InSystems(L, {"brakes"})) C.Why = "the brakes need seeing to";
		}
		else if (I.Id == "can")
		{
			Need N;
			if (!Need::Parse(I.Arg, N)) C.Why = "I can't tell what it has";
			else if (!Meets(L.Can, N)) C.Why = "it " + N.Words();
			if (!C.Why.empty() && N.Id == "winch") C.Why = "there's no working winch on it";
		}
		else if (I.Id == "colour")
		{
			const auto It = T.Colours.find(I.Arg);
			const int Want = It == T.Colours.end() ? -2 : It->second;
			int Paintable = 0, Right = 0;
			std::string Wrong;
			for (const LookedPart& P : L.Parts)
			{
				if (!P.bPaintable) continue;
				++Paintable;
				if (P.bRepainted && P.Colour == Want) ++Right;
				else if (Wrong.empty()) Wrong = P.Label.empty() ? P.Id : P.Label;
			}
			if (Paintable == 0 || double(Right) < T.ColourShare * Paintable)
				C.Why = Right == 0 ? "it isn't " + I.Arg : "it's only part " + I.Arg + " (the " + Lower(Wrong) + " for one)";
		}
		else if (I.Id == "sound")
		{
			for (const LookedPart& P : L.Parts)
				if (P.Holes > T.HoleMost)
				{
					C.Why = "there's rust right through the " + Lower(P.Label.empty() ? P.Id : P.Label);
					break;
				}
		}
		else if (I.Id == "complete")
		{
			if (L.Missing > 0) C.Why = L.Missing == 1 ? "a part is missing" : std::to_string(L.Missing) + " parts are missing";
		}
		else if (I.Id == "body")
		{
			const auto It = T.BodyCuts.find(I.Arg);
			const double Most = It == T.BodyCuts.end() ? 0.15 : It->second;
			if (L.BodyScore > Most) C.Why = "the body isn't " + I.Arg + " enough yet";
		}
		else if (I.Id == "restored")
		{
			if (L.Restored < T.RestoredLeast) C.Why = "it hasn't been restored: I want one you've put back yourselves";
		}
		else if (I.Id == "original")
		{
			std::vector<std::string> On;
			for (const std::string& U : L.Upgrades)
				if (Has(T.Modern, U)) On.push_back(U);
			if (!On.empty()) C.Why = "it has modern kit on it (" + Join(On) + ")";
		}
		else if (I.Id == "clean")
		{
			double Sum = 0;
			for (const LookedPart& P : L.Parts) Sum += P.Grime;
			if (!L.Parts.empty() && Sum / double(L.Parts.size()) > T.CleanMost) C.Why = "it wants a wash";
		}
		C.bMet = C.Why.empty();
		Out.push_back(C);
	}
	return Out;
}

bool MustsMet(const std::vector<CheckLine>& Lines)
{
	for (const CheckLine& C : Lines)
		if (C.Item.bMust && !C.bMet) return false;
	return true;
}

int ExtrasMet(const std::vector<CheckLine>& Lines)
{
	int N = 0;
	for (const CheckLine& C : Lines)
		if (!C.Item.bMust && C.bMet) ++N;
	return N;
}

std::string Shortfall(const std::vector<CheckLine>& Lines)
{
	std::vector<std::string> W;
	for (const CheckLine& C : Lines)
		if (C.Item.bMust && !C.bMet) W.push_back(C.Why);
	if (W.empty()) return std::string();
	return Cap(Join(W, ", and ")) + ".";
}

std::string Sheet(const std::vector<CheckLine>& Lines)
{
	std::string O;
	bool bExtras = false;
	for (int Pass = 0; Pass < 2; ++Pass)
		for (const CheckLine& C : Lines)
		{
			if (C.Item.bMust != (Pass == 0)) continue;
			if (Pass == 1 && !bExtras)
			{
				O += "Extras:\n";
				bExtras = true;
			}
			O += C.bMet ? "[x] " : "[ ] ";
			O += C.Item.Words();
			if (!C.bMet && !C.Why.empty()) O += ": " + C.Why;
			O += "\n";
		}
	return O;
}

// ----- a commission -----

bool Commission::operator==(const Commission& O) const
{
	return Contract == O.Contract && N == O.N && Who == O.Who && How == O.How && Kind == O.Kind && Person == O.Person && What == O.What && At == O.At &&
		   Reason == O.Reason && PlaceName == O.PlaceName && X == O.X && Z == O.Z && Rig == O.Rig && Items == O.Items && Base == O.Base && Step == O.Step &&
		   StepAt == O.StepAt && Truck == O.Truck && Price == O.Price && Told == O.Told;
}

std::string Commission::Customer() const { return What.empty() ? Person : Person + ", " + What; }

std::string Commission::Title(const std::string& KindName) const { return "Commission: " + An(KindName) + " for " + Person; }

std::string Commission::Brief(const std::string& KindName) const
{
	std::vector<std::string> Musts, Nice;
	for (const BriefItem& I : Items) (I.bMust ? Musts : Nice).push_back(Lower(I.Words()));
	std::string S = Cap(Customer()) + " wants " + An(KindName) + (Reason.empty() ? "" : " " + Reason) + ". Must-haves: " + Join(Musts, "; ") + ".";
	if (!Nice.empty()) S += " Extras that pay more: " + Join(Nice, "; ") + ".";
	if (How == EHandover::Collect)
		S += Rig == "carrier" ? " They'll come to the yard for it with their own lorry: winch it up the deck and chain it home." : " They'll come to the yard for it with a car trailer: load it on and strap it down.";
	else S += " Deliver it to " + (At.empty() ? Person : At) + (PlaceName.empty() ? "" : " (" + PlaceName + ")") + ".";
	return S;
}

int Commission::Most(const CommissionTuning& T) const
{
	int Count = 0;
	for (const BriefItem& I : Items)
		if (!I.bMust) ++Count;
	return int(std::lround(Base * (1.0 + T.ExtraShare * Count) / 5.0)) * 5;
}

int Commission::PriceFor(const std::vector<CheckLine>& Lines, const CommissionTuning& T) const
{
	return int(std::lround(Base * (1.0 + T.ExtraShare * ExtrasMet(Lines)) / 5.0)) * 5;
}

std::string Commission::Save() const
{
	LineOut W;
	W.Key("commission").D(Contract).D(N).S(CustomerWord(Who)).S(How == EHandover::Collect ? "collect" : "deliver").S(Kind).S(Person).S(What).S(At).S(Reason);
	W.S(PlaceName).D(X).D(Z).S(Rig).D(Base).S(StepWord(Step)).D(StepAt).S(Truck).D(Price).S(Told);
	W.D(double(Items.size()));
	for (const BriefItem& I : Items) W.S(I.Id).S(I.Arg).B(I.bMust);
	return W.Str();
}

bool Commission::Load(const std::string& Line)
{
	LineIn R(Line);
	if (R.Word() != "commission") return false;
	Commission C;
	C.Contract = int(R.D());
	C.N = int(R.D());
	if (!CustomerOf(R.S(), C.Who)) return false;
	C.How = R.S() == "collect" ? EHandover::Collect : EHandover::Deliver;
	C.Kind = R.S();
	C.Person = R.S();
	C.What = R.S();
	C.At = R.S();
	C.Reason = R.S();
	C.PlaceName = R.S();
	C.X = R.D();
	C.Z = R.D();
	C.Rig = R.S();
	C.Base = int(R.D());
	const std::string St = R.S();
	bool bStep = false;
	for (size_t I = 0; I < 6; ++I)
		if (St == StepWords[I])
		{
			C.Step = Commission::EStep(I);
			bStep = true;
		}
	if (!bStep) return false;
	C.StepAt = R.D();
	C.Truck = R.S();
	C.Price = int(R.D());
	C.Told = R.S();
	const int Count = int(R.D());
	for (int I = 0; I < Count && R.More(); ++I)
	{
		BriefItem B;
		B.Id = R.S();
		B.Arg = R.S();
		B.bMust = R.B();
		C.Items.push_back(B);
	}
	if (C.Kind.empty() || int(C.Items.size()) != Count) return false;
	*this = C;
	return true;
}

// ----- dealing -----

int TierOf(const CommissionTuning& T, const Commission& C)
{
	const auto It = T.Tiers.find(C.Kind);
	int Tier = It == T.Tiers.end() ? 3 : It->second;
	if (C.Who == ECustomer::Collector) ++Tier;
	return std::clamp(Tier, 1, 5);
}

bool DealCommission(const CommissionTuning& T, uint32_t Seed, int N, int TierOpen, const std::map<std::string, int>& ListPrice,
	const std::vector<std::string>& CanCollect, Commission& Out)
{
	Rand R(MixSeed(Seed, uint32_t(N) * 7919u + 17u));
	R.Next();
	// Each customer kind in turn from a dealt start, each of its kinds that is open and priced.
	const int Start = R.Pick(int(ECustomer::Count));
	for (int K = 0; K < int(ECustomer::Count); ++K)
	{
		const ECustomer Who = ECustomer((Start + K) % int(ECustomer::Count));
		const CommissionTuning::Customer& Cu = T.Of(Who);
		std::vector<std::string> Kinds;
		for (const std::string& Kind : Cu.Kinds)
		{
			Commission Probe;
			Probe.Kind = Kind;
			Probe.Who = Who;
			if (TierOf(T, Probe) <= TierOpen && ListPrice.count(Kind) && ListPrice.at(Kind) > 0) Kinds.push_back(Kind);
		}
		if (Kinds.empty() || Cu.People.empty()) continue;
		Commission C;
		C.N = N;
		C.Who = Who;
		C.Kind = Kinds[size_t(R.Pick(int(Kinds.size())))];
		const CommissionTuning::Person& P = Cu.People[size_t(R.Pick(int(Cu.People.size())))];
		C.Person = P.Name;
		C.What = P.What;
		C.At = P.At;
		if (!Cu.Reasons.empty()) C.Reason = Cu.Reasons[size_t(R.Pick(int(Cu.Reasons.size())))];
		C.Items = Cu.Must;
		if (!Cu.MustOneOf.empty())
		{
			// (A need the kind can't have as it comes isn't a problem: the team fits the kit. But a crane on a
			// Scout or a snorkel on a Thane would be: the data lists only needs every kind of theirs can meet.)
			C.Items.push_back(Cu.MustOneOf[size_t(R.Pick(int(Cu.MustOneOf.size())))]);
		}
		std::vector<BriefItem> Pool;
		for (const BriefItem& E : Cu.Extras)
		{
			bool bDup = false;
			for (const BriefItem& I : C.Items) bDup = bDup || (I.Id == E.Id && I.Arg == E.Arg);
			if (!bDup) Pool.push_back(E);
		}
		const int Lo = std::max(0, Cu.ExtrasCount[0]), Hi = std::max(Lo, Cu.ExtrasCount[1]);
		int Extras = std::min(int(Pool.size()), Lo + R.Pick(Hi - Lo + 1));
		for (; Extras > 0 && !Pool.empty(); --Extras)
		{
			const size_t I = size_t(R.Pick(int(Pool.size())));
			C.Items.push_back(Pool[I]);
			Pool.erase(Pool.begin() + long(I));
		}
		const auto Co = T.Collect.find(C.Kind);
		const bool bCan = Co != T.Collect.end() && Has(CanCollect, Co->second);
		const double CollectRoll = R.Next();
		if (bCan && CollectRoll < Cu.Collect)
		{
			C.How = EHandover::Collect;
			C.Rig = Co->second;
		}
		C.Base = std::max(5, int(std::lround(ListPrice.at(C.Kind) * Cu.Share / 5.0)) * 5);
		Out = C;
		return true;
	}
	return false;
}

std::vector<std::string> Wanted(const std::vector<Commission>& All, const std::vector<std::string>& Owned, const CommissionTuning& T)
{
	std::vector<std::string> Out;
	for (const Commission& C : All)
		if (C.Step == Commission::EStep::Taken && !Has(Owned, C.Kind) && Has(T.LeadKinds, C.Kind) && !Has(Out, C.Kind)) Out.push_back(C.Kind);
	return Out;
}

// ----- the rig's driver -----

std::vector<P2> PathOut(const std::vector<std::vector<P2>>& Ways, P2 From, double Length, double Step)
{
	std::vector<P2> Out;
	double Best = 1e18;
	size_t BestWay = 0, BestSeg = 0;
	double BestT = 0;
	for (size_t W = 0; W < Ways.size(); ++W)
		for (size_t I = 0; I + 1 < Ways[W].size(); ++I)
		{
			const P2 A = Ways[W][I], B = Ways[W][I + 1];
			const double Dx = B.X - A.X, Dz = B.Z - A.Z, L2 = Dx * Dx + Dz * Dz;
			const double U = L2 > 0 ? std::clamp(((From.X - A.X) * Dx + (From.Z - A.Z) * Dz) / L2, 0.0, 1.0) : 0.0;
			const double Px = A.X + Dx * U, Pz = A.Z + Dz * U, D = (Px - From.X) * (Px - From.X) + (Pz - From.Z) * (Pz - From.Z);
			if (D < Best)
			{
				Best = D;
				BestWay = W;
				BestSeg = I;
				BestT = U;
			}
		}
	if (Best >= 1e17) return Out;
	const std::vector<P2>& W = Ways[BestWay];
	auto LenTo = [&](size_t Seg, double U, bool bUp) {
		double L = 0;
		auto D = [](P2 A, P2 B) { return std::hypot(B.X - A.X, B.Z - A.Z); };
		const P2 At = {W[Seg].X + (W[Seg + 1].X - W[Seg].X) * U, W[Seg].Z + (W[Seg + 1].Z - W[Seg].Z) * U};
		if (bUp)
		{
			L += D(At, W[Seg + 1]);
			for (size_t I = Seg + 1; I + 1 < W.size(); ++I) L += D(W[I], W[I + 1]);
		}
		else
		{
			L += D(At, W[Seg]);
			for (size_t I = Seg; I > 0; --I) L += D(W[I], W[I - 1]);
		}
		return L;
	};
	const bool bUp = LenTo(BestSeg, BestT, true) >= LenTo(BestSeg, BestT, false);
	// Walk the way from the nearest point, laying a point every Step m.
	std::vector<P2> Line;
	Line.push_back({W[BestSeg].X + (W[BestSeg + 1].X - W[BestSeg].X) * BestT, W[BestSeg].Z + (W[BestSeg + 1].Z - W[BestSeg].Z) * BestT});
	if (bUp)
		for (size_t I = BestSeg + 1; I < W.size(); ++I) Line.push_back(W[I]);
	else
		for (size_t I = BestSeg + 1; I-- > 0;) Line.push_back(W[I]);
	Out.push_back(Line.front());
	double Left = Length, Carry = 0;
	for (size_t I = 0; I + 1 < Line.size() && Left > 0; ++I)
	{
		const P2 A = Line[I], B = Line[I + 1];
		const double Seg = std::hypot(B.X - A.X, B.Z - A.Z);
		if (Seg <= 0) continue;
		double S = Step - Carry;
		while (S <= Seg && Left > 0)
		{
			Out.push_back({A.X + (B.X - A.X) * S / Seg, A.Z + (B.Z - A.Z) * S / Seg});
			Left -= Step;
			S += Step;
		}
		Carry = Seg - (S - Step);
	}
	return Out;
}

DriveCmd Follow(const std::vector<P2>& Path, P2 At, P2 Fwd, P2 Right, double Speed, double& Along, const FollowTuning& T)
{
	DriveCmd C;
	if (Path.empty())
	{
		C.bDone = true;
		C.Brake = 1;
		return C;
	}
	// Along never goes back: the nearest point at or past where it had got, looking a little ahead.
	size_t Near = size_t(std::max(0.0, std::floor(Along)));
	if (Near >= Path.size()) Near = Path.size() - 1;
	double BestD = 1e18;
	for (size_t I = Near; I < Path.size() && I < Near + 8; ++I)
	{
		const double D = std::hypot(Path[I].X - At.X, Path[I].Z - At.Z);
		if (D < BestD)
		{
			BestD = D;
			Along = double(I);
		}
	}
	const P2 End = Path.back();
	if (std::hypot(End.X - At.X, End.Z - At.Z) <= T.End)
	{
		C.bDone = true;
		C.Brake = 1;
		return C;
	}
	// The point Look m ahead along the path.
	size_t Aim = size_t(Along);
	double Got = 0;
	while (Aim + 1 < Path.size() && Got < T.Look)
	{
		Got += std::hypot(Path[Aim + 1].X - Path[Aim].X, Path[Aim + 1].Z - Path[Aim].Z);
		++Aim;
	}
	const double Dx = Path[Aim].X - At.X, Dz = Path[Aim].Z - At.Z;
	const double F = Dx * Fwd.X + Dz * Fwd.Z, Rt = Dx * Right.X + Dz * Right.Z;
	const double Off = std::atan2(Rt, F);   // + to its right
	C.Steer = std::clamp(Off * T.SteerGain, -1.0, 1.0);
	const double Want = std::abs(Off) > 0.5 ? T.TurnSpeed : T.Speed;
	if (Speed < Want - 0.5) C.Throttle = std::clamp((Want - Speed) / Want + 0.2, 0.2, 0.8);
	else if (Speed > Want + 1.0) C.Brake = std::clamp((Speed - Want) * 0.15, 0.0, 0.6);
	return C;
}
} // namespace DeadIronLoop
