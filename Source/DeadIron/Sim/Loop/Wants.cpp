#include "Loop/Wants.h"

#include <algorithm>
#include <cmath>

#include "Loop/Words.h"
#include "Vehicle/SimJson.h"

namespace DeadIronLoop
{
namespace
{
// A number 0 .. 1 from a seed and three numbers: the same answer every time, on every machine.
double Roll(uint32_t Seed, int A, int B, int C)
{
	uint64_t H = 1469598103934665603ull ^ Seed;
	for (const int V : {A, B, C})
		for (int K = 0; K < 4; ++K)
		{
			H ^= (uint64_t(uint32_t(V)) >> (K * 8)) & 0xff;
			H *= 1099511628211ull;
		}
	H ^= H >> 29;
	H *= 0xbf58476d1ce4e5b9ull;
	H ^= H >> 32;
	return double(H >> 11) / double(1ull << 53);
}

std::string Lower1(std::string S)
{
	if (!S.empty() && S[0] >= 'A' && S[0] <= 'Z' && (S.size() < 2 || !(S[1] >= 'A' && S[1] <= 'Z'))) S[0] = char(S[0] - 'A' + 'a');
	return S;
}

const std::string& Pick(const std::vector<std::string>& L, double R)
{
	static const std::string None = "a yard";
	if (L.empty()) return None;
	return L[std::min(L.size() - 1, size_t(R * double(L.size())))];
}
} // namespace

void WantsTuning::Read(const DeadIronSim::Json& J)
{
	const DeadIronSim::Json* W = J.Get("wants");
	if (!W) return;
	Every = std::max(1, int(W->Num("every", Every)));
	Chance = std::clamp(W->Num("chance", Chance), 0.0, 1.0);
	Most = std::max(0, int(W->Num("most", Most)));
	Open = std::max(1, int(W->Num("open", Open)));
	if (const DeadIronSim::Json* P = W->Get("pay"))
		for (size_t I = 0; I < 3 && I < P->Size(); ++I) Pay[I] = std::max(0.0, P->At(I));
	if (const DeadIronSim::Json* F = W->Get("findDays"))
		for (int I = 0; I < int(ERarity::Count); ++I) FindDays[I] = std::max(0, int(F->Num(RarityWord(ERarity(I)), FindDays[I])));
	Offer = std::max(0.0, W->Num("offer", Offer));
	Hold = std::max(1, int(W->Num("hold", Hold)));
	if (const DeadIronSim::Json* C = W->Get("callers"); C && C->IsArray() && C->Size() > 0)
	{
		Callers.clear();
		for (const DeadIronSim::Json& E : C->A)
			if (!E.S.empty()) Callers.push_back(E.S);
	}
}

bool YardWant::operator==(const YardWant& O) const
{
	return Id == O.Id && Kind == O.Kind && Place == O.Place && Caller == O.Caller && AtLeast == O.AtLeast && Pay == O.Pay && From == O.From && Until == O.Until;
}

std::string YardWant::Words() const
{
	std::string C = Caller;
	if (!C.empty() && C[0] >= 'a' && C[0] <= 'z') C[0] = char(C[0] - 'a' + 'A');
	return C + " wants a " + KindTitle + " " + Lower1(Label) + ", " + DeadIronSurvey::GradeName(AtLeast) + " or better: " + DeadIronSurvey::Pounds(Pay) + " pounds.";
}

std::string YardWant::Save() const
{
	LineOut W;
	W.Key("want").D(Id).S(Kind).S(KindTitle).S(Place).S(Label).S(Caller).D(int(AtLeast)).D(Pay).D(From).D(Until);
	return W.Str();
}

bool YardWant::Load(const std::string& Line)
{
	LineIn L(Line);
	if (L.Word() != "want" || L.W.size() < 11) return false;
	Id = int(L.D());
	Kind = L.S();
	KindTitle = L.S();
	Place = L.S();
	Label = L.S();
	Caller = L.S();
	AtLeast = DeadIronSurvey::Grade(std::clamp(int(L.D()), 0, 4));
	Pay = int(L.D());
	From = int(L.D());
	Until = int(L.D());
	return !Kind.empty() && !Place.empty();
}

std::vector<YardWant> YardWants(uint32_t Seed, int Day, const std::vector<WantablePart>& Parts, const std::set<int>& Filled, const WantsTuning& T)
{
	std::vector<YardWant> Out;
	if (Parts.empty() || Day < 0) return Out;
	// Every window whose wants could still be open today.
	const int Last = Day / T.Every;
	const int First = std::max(0, (Day - T.Open + 1) / T.Every - 1);
	for (int W = First; W <= Last; ++W)
		for (int S = 0; S < T.Most; ++S)
		{
			if (Roll(Seed, W, S, 0) >= T.Chance) continue;
			YardWant Y;
			Y.Id = W * 16 + S + 1;
			Y.From = W * T.Every + int(Roll(Seed, W, S, 1) * T.Every);
			Y.Until = Y.From + T.Open;
			if (Day < Y.From || Day >= Y.Until || Filled.count(Y.Id)) continue;
			const WantablePart& P = Parts[std::min(Parts.size() - 1, size_t(Roll(Seed, W, S, 2) * double(Parts.size())))];
			const int G = std::min(2, int(Roll(Seed, W, S, 3) * 3.0));
			Y.Kind = P.Kind;
			Y.KindTitle = P.KindTitle;
			Y.Place = P.Place;
			Y.Label = P.Label;
			Y.AtLeast = DeadIronSurvey::Grade(G);
			Y.Pay = std::max(1, int(std::lround(P.New * T.Pay[G])));
			Y.Caller = Pick(T.Callers, Roll(Seed, W, S, 4));
			Out.push_back(Y);
		}
	return Out;
}

bool Fills(const YardWant& W, const std::string& Kind, const std::string& Place, DeadIronSurvey::Grade G) { return W.Kind == Kind && W.Place == Place && int(G) <= int(W.AtLeast); }

bool Ask::operator==(const Ask& O) const
{
	return Id == O.Id && Kind == O.Kind && KindTitle == O.KindTitle && Place == O.Place && Label == O.Label && AskedDay == O.AskedDay && FoundDay == O.FoundDay && Price == O.Price &&
		Caller == O.Caller && bBought == O.bBought;
}

std::string Ask::Save() const
{
	LineOut W;
	W.Key("ask").D(Id).S(Kind).S(KindTitle).S(Place).S(Label).D(AskedDay).D(FoundDay).D(Price).S(Caller).B(bBought);
	return W.Str();
}

bool Ask::Load(const std::string& Line)
{
	LineIn L(Line);
	if (L.Word() != "ask" || L.W.size() < 11) return false;
	Id = int(L.D());
	Kind = L.S();
	KindTitle = L.S();
	Place = L.S();
	Label = L.S();
	AskedDay = int(L.D());
	FoundDay = int(L.D());
	Price = int(L.D());
	Caller = L.S();
	bBought = L.B();
	return !Kind.empty() && !Place.empty();
}

std::string Ask::FoundWords(const WantsTuning& T) const
{
	std::string C = Caller;
	if (!C.empty() && C[0] >= 'a' && C[0] <= 'z') C[0] = char(C[0] - 'a' + 'A');
	return C + " has a used " + KindTitle + " " + Lower1(Label) + " for you: " + DeadIronSurvey::Pounds(Price) + " pounds, held " + std::to_string(T.Hold) + " days.";
}

Ask MakeAsk(int Id, const WantablePart& P, ERarity R, int Day, uint32_t Seed, const WantsTuning& T)
{
	Ask A;
	A.Id = Id;
	A.Kind = P.Kind;
	A.KindTitle = P.KindTitle;
	A.Place = P.Place;
	A.Label = P.Label;
	A.AskedDay = Day;
	// Its kind's wait, and up to a day more.
	A.FoundDay = Day + T.FindDays[std::clamp(int(R), 0, int(ERarity::Count) - 1)] + (Roll(Seed, Id, Day, 7) < 0.5 ? 0 : 1);
	A.Price = std::max(1, int(std::lround(P.New * T.Offer)));
	A.Caller = Pick(T.Callers, Roll(Seed, Id, Day, 8));
	return A;
}
} // namespace DeadIronLoop
