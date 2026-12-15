#include "Contracts/Contracts.h"

#include "Vehicle/SimJson.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace DeadIronContracts
{
namespace
{
const char* const SourceNames[] = {"board", "cb", "chance"};
const char* const StageNames[] = {"offered", "taken", "done", "late", "lost", "expired", "withdrawn"};

// JSON text out (the reader is Vehicle/SimJson).
std::string Quote(const std::string& S)
{
	std::string Out = "\"";
	for (const char Ch : S)
	{
		const unsigned char U = static_cast<unsigned char>(Ch);
		if (Ch == '"') Out += "\\\"";
		else if (Ch == '\\') Out += "\\\\";
		else if (Ch == '\n') Out += "\\n";
		else if (Ch == '\t') Out += "\\t";
		else if (Ch == '\r') Out += "\\r";
		else if (U < 0x20)
		{
			char Buf[8];
			std::snprintf(Buf, sizeof(Buf), "\\u%04x", U);
			Out += Buf;
		}
		else Out += Ch;
	}
	return Out + "\"";
}
std::string Num(double V)
{
	char Buf[40];
	std::snprintf(Buf, sizeof(Buf), "%.10g", V);
	return Buf;
}
std::string Key(const char* K) { return std::string("\"") + K + "\":"; }

std::vector<int> Ints(const DeadIronSim::Json* A, const std::vector<int>& Fallback)
{
	if (!A || !A->IsArray() || A->A.empty()) return Fallback;
	std::vector<int> Out;
	for (size_t I = 0; I < A->A.size(); ++I) Out.push_back(static_cast<int>(std::lround(A->At(I))));
	return Out;
}

bool Ended(Stage S) { return S != Stage::Offered && S != Stage::Taken; }
} // namespace

const char* Name(Source S) { return SourceNames[static_cast<int>(S)]; }
const char* Name(Stage S) { return StageNames[static_cast<int>(S)]; }
bool Parse(const std::string& S, Source& Out)
{
	for (int I = 0; I < 3; ++I)
		if (S == SourceNames[I])
		{
			Out = static_cast<Source>(I);
			return true;
		}
	return false;
}
bool Parse(const std::string& S, Stage& Out)
{
	for (int I = 0; I < 7; ++I)
		if (S == StageNames[I])
		{
			Out = static_cast<Stage>(I);
			return true;
		}
	return false;
}

Tuning Tuning::Read(const DeadIronSim::Json& J)
{
	Tuning T;
	T.StartPurse = static_cast<int>(std::lround(J.Num("startPurse", T.StartPurse)));
	T.EarlyBonus = J.Num("earlyBonus", T.EarlyBonus);
	T.LateFloor = J.Num("lateFloor", T.LateFloor);
	T.LostAfter = std::max(1.0, J.Num("lostAfter", T.LostAfter));
	T.RepLost = static_cast<int>(std::lround(J.Num("repLost", T.RepLost)));
	T.RepPerTier = Ints(J.Get("repPerTier"), T.RepPerTier);
	T.TierAt = Ints(J.Get("tierAt"), T.TierAt);
	T.MostTaken = std::max(1, static_cast<int>(std::lround(J.Num("mostTaken", T.MostTaken))));
	return T;
}

std::vector<TypeDef> ReadTypes(const DeadIronSim::Json& J)
{
	std::vector<TypeDef> Out;
	const DeadIronSim::Json* A = J.Get("types");
	if (!A || !A->IsArray()) return Out;
	for (const DeadIronSim::Json& R : A->A)
	{
		TypeDef T;
		T.Id = R.Str("id");
		if (T.Id.empty()) continue;
		T.Name = R.Str("name", T.Id);
		T.About = R.Str("about");
		T.Tier = std::clamp(static_cast<int>(std::lround(R.Num("tier", 1))), 1, 5);
		T.Pay = static_cast<int>(std::lround(R.Num("pay", 0)));
		T.BoardMinutes = R.Num("boardMinutes", 0.0);
		T.WorkMinutes = R.Num("workMinutes", 0.0);
		if (const DeadIronSim::Json* P = R.Get("partsAtBook"); P && P->IsObject())
		{
			T.PartsKind = P->Str("kind");
			if (const DeadIronSim::Json* Pl = P->Get("places"); Pl && Pl->IsArray())
				for (const DeadIronSim::Json& E : Pl->A)
					if (!E.S.empty()) T.PartsPlaces.push_back(E.S);
		}
		Out.push_back(T);
	}
	return Out;
}

const TypeDef* FindType(const std::vector<TypeDef>& Types, const std::string& Id)
{
	for (const TypeDef& T : Types)
		if (T.Id == Id) return &T;
	return nullptr;
}

Offer FromType(const TypeDef& T, Source From)
{
	Offer O;
	O.Type = T.Id;
	O.From = From;
	O.Tier = T.Tier;
	O.Title = T.Name;
	O.Brief = T.About;
	O.Pay = T.Pay;
	O.BoardSeconds = T.BoardMinutes * 60.0;
	O.WorkSeconds = T.WorkMinutes * 60.0;
	return O;
}

int PartsDue(const Offer& O, const Tuning& T)
{
	if (O.Parts <= 0) return 0;
	return std::max(1, static_cast<int>(std::lround(O.Parts * (T.PartsShare > 0.0 ? T.PartsShare : 1.0))));
}

bool IsLate(const Offer& O, double Worked) { return O.WorkSeconds > 0.0 && Worked > O.WorkSeconds; }
bool IsLost(const Offer& O, double Worked, const Tuning& T) { return !O.bNeverLost && O.WorkSeconds > 0.0 && Worked > O.WorkSeconds * T.LostAfter; }

int PayFor(const Offer& O, double Worked, const Tuning& T)
{
	if (O.WorkSeconds <= 0.0) return O.Pay;
	if (IsLost(O, Worked, T)) return 0;
	double Share = 1.0;
	if (Worked <= O.WorkSeconds) Share = 1.0 + T.EarlyBonus * (1.0 - std::max(0.0, Worked) / O.WorkSeconds);
	else
	{
		const double Span = O.WorkSeconds * (T.LostAfter - 1.0);
		const double Over = Span > 0.0 ? (Worked - O.WorkSeconds) / Span : 1.0;
		const double Floor = O.LateFloor >= 0.0 ? O.LateFloor : T.LateFloor;
		Share = 1.0 - (1.0 - Floor) * std::clamp(Over, 0.0, 1.0);
	}
	// (To the nearest £5, as a yard would pay.)
	return static_cast<int>(std::lround(O.Pay * Share / 5.0)) * 5;
}

Book::Book(const Tuning& T) : Tune(T), Money(T.StartPurse) {}

bool Book::Begin(const Tuning& T, const std::string& EconomyId)
{
	// (The board's own cards are posted as the level comes up, before the game's level is known: still
	// offered, they are repriced; anything taken, done or bought means the game has begun already.)
	for (const Contract& C : List)
		if (C.At != Stage::Offered) return false;
	for (const LedgerLine& L : Lines)
		if (L.Amount < 0) return false;
	const double Was = Tune.PayShare > 0.0 ? Tune.PayShare : 1.0;
	Tune = T;
	Money = T.StartPurse;
	for (Contract& C : List)
		if (C.What.Pay > 0 && T.PayShare != Was) C.What.Pay = std::max(5, static_cast<int>(std::lround(C.What.Pay / Was * T.PayShare / 5.0)) * 5);
	Got.erase(std::remove_if(Got.begin(), Got.end(), [](const std::string& G) { return G.rfind("economy:", 0) == 0; }), Got.end());
	if (!EconomyId.empty()) Got.push_back("economy:" + EconomyId);
	++Changes;
	return true;
}

Contract* Book::Mutable(int Id)
{
	for (Contract& C : List)
		if (C.Id == Id) return &C;
	return nullptr;
}
const Contract* Book::Find(int Id) const
{
	for (const Contract& C : List)
		if (C.Id == Id) return &C;
	return nullptr;
}
int Book::CountAt(Stage S) const
{
	return static_cast<int>(std::count_if(List.begin(), List.end(), [S](const Contract& C) { return C.At == S; }));
}

int Book::TierOpen() const
{
	int Open = 1;
	for (size_t I = 0; I < Tune.TierAt.size() && I < 5; ++I)
		if (Rep >= Tune.TierAt[I]) Open = static_cast<int>(I) + 1;
	return Open;
}
int Book::NextTierAt() const
{
	const int Open = TierOpen();
	return Open < 5 && static_cast<size_t>(Open) < Tune.TierAt.size() ? Tune.TierAt[Open] : 0;
}

int Book::Post(const Offer& O, double Now, bool bEvenIfLocked)
{
	if (!bEvenIfLocked && O.Tier > TierOpen()) return 0;
	Contract C;
	C.Id = NextId++;
	C.What = O;
	C.What.Tier = std::clamp(O.Tier, 1, 5);
	// (The Economy setting's pay, to the nearest £5 as a yard would pay; the card shows what it pays.)
	if (Tune.PayShare != 1.0 && O.Pay > 0) C.What.Pay = std::max(5, static_cast<int>(std::lround(O.Pay * Tune.PayShare / 5.0)) * 5);
	C.Posted = Now;
	List.push_back(C);
	++Changes;
	return C.Id;
}

bool Book::Take(int Id, const std::string& By, double Now, std::string* Why)
{
	auto Say = [Why](const char* S) {
		if (Why) *Why = S;
		return false;
	};
	Contract* C = Mutable(Id);
	if (!C) return Say("That card has gone from the board");
	if (C->At == Stage::Taken) return Say("The team already has that one");
	if (C->At != Stage::Offered) return Say("That card has gone from the board");
	if (C->What.BoardSeconds > 0.0 && Now - C->Posted > C->What.BoardSeconds) return Say("Too late: somebody else has taken that work");
	if (CountAt(Stage::Taken) >= Tune.MostTaken) return Say("The team has as much on as it can do. Finish one first");
	// (L1: a job that needs kit the team has no truck with.)
	if (const std::string M = MissingFor(C->What); !M.empty())
	{
		if (Why)
		{
			*Why = "No truck of the team's can do that yet: " + M;
		}
		return false;
	}
	C->At = Stage::Taken;
	C->Taken = Now;
	C->TakenBy = By;
	++Changes;
	return true;
}

void Book::End(Contract& C, Stage S, double Now)
{
	C.At = S;
	C.Ended = Now;
	++Changes;
}

bool Book::Amend(int Id, const Wedge& Where, int NewPay)
{
	Contract* C = Mutable(Id);
	if (!C || (C->At != Stage::Offered && C->At != Stage::Taken)) return false;
	C->What.bHasWedge = true;
	C->What.Where = Where;
	C->What.Pay = std::max(0, NewPay);
	++Changes;
	return true;
}

bool Book::Reprice(int Id, int NewPay)
{
	Contract* C = Mutable(Id);
	if (!C || (C->At != Stage::Offered && C->At != Stage::Taken)) return false;
	C->What.Pay = std::max(0, NewPay);
	++Changes;
	return true;
}

bool Book::Rebrief(int Id, const std::string& Brief)
{
	Contract* C = Mutable(Id);
	if (!C || (C->At != Stage::Offered && C->At != Stage::Taken) || C->What.Brief == Brief) return false;
	C->What.Brief = Brief;
	++Changes;
	return true;
}

bool Book::Hold(int Id, double Seconds)
{
	Contract* C = Mutable(Id);
	if (!C || C->At != Stage::Offered || !(C->What.BoardSeconds > 0.0) || !(Seconds > 0.0)) return false;
	C->What.BoardSeconds += Seconds;
	++Changes;
	return true;
}

bool Book::Withdraw(int Id, double Now)
{
	Contract* C = Mutable(Id);
	if (!C || C->At != Stage::Offered) return false;
	End(*C, Stage::Withdrawn, Now);
	return true;
}

bool Book::Close(int Id, double Now)
{
	Contract* C = Mutable(Id);
	if (!C || C->At != Stage::Taken) return false;
	C->Paid = 0;
	End(*C, Stage::Done, Now);
	return true;
}

bool Book::GiveUp(int Id, double Now)
{
	Contract* C = Mutable(Id);
	if (!C || C->At != Stage::Taken) return false;
	End(*C, Stage::Lost, Now);
	Rep = std::max(0, Rep - Tune.RepLost);
	return true;
}

int Book::Step(double Now, const IFacts& Facts)
{
	const int Before = Changes;
	// The yard's rent (the Economy setting's hardest level): each time the clock passes another
	// RentSeconds. What the purse can't cover is let go: the landlord waits, and the team isn't in debt.
	if (Tune.Rent > 0 && Tune.RentSeconds > 0.0)
		while (Now >= (Rents + 1) * Tune.RentSeconds)
		{
			++Rents;
			const int Take = std::min(Money, Tune.Rent);
			Money -= Take;
			Lines.push_back({"rent:" + std::to_string(Rents), Take < Tune.Rent ? "The yard's rent (part: the purse was short)" : "The yard's rent", -Take, Now});
			++Changes;
		}
	for (Contract& C : List)
	{
		if (C.At == Stage::Offered)
		{
			if (C.What.BoardSeconds > 0.0 && Now - C.Posted > C.What.BoardSeconds) End(C, Stage::Expired, Now);
			continue;
		}
		if (C.At != Stage::Taken) continue;
		const double Worked = Now - C.Taken;
		bool bAll = !C.What.Goals.empty();
		for (const Goal& G : C.What.Goals)
			if (!Facts.Holds(C, G))
			{
				bAll = false;
				break;
			}
		if (bAll)
		{
			// (A job finished, however late, is paid at least the late floor: the work was done.)
			const bool bLate = IsLate(C.What, Worked);
			C.Paid = IsLost(C.What, Worked, Tune) ? static_cast<int>(std::lround(C.What.Pay * Tune.LateFloor / 5.0)) * 5 : PayFor(C.What, Worked, Tune);
			// (L1) The truck it was done with, and what it adds (the own-restoration bonus), on its own line.
			const Credit Cr = Facts.CreditFor(C);
			C.WorkedWith = Cr.Truck;
			C.Bonus = Cr.PayShare > 0.0 && C.Paid > 0 ? std::max(5, static_cast<int>(std::lround(C.Paid * Cr.PayShare / 5.0)) * 5) : 0;
			End(C, bLate ? Stage::Late : Stage::Done, Now);
			Money += C.Paid;
			Lines.push_back({"contract:" + std::to_string(C.Id), C.What.Title, C.Paid, Now});
			if (C.Bonus > 0)
			{
				Money += C.Bonus;
				Lines.push_back({"bonus:" + std::to_string(C.Id), (Cr.Why.empty() ? std::string("Done with your own restoration") : Cr.Why) + ": " + C.What.Title, C.Bonus, Now});
			}
			// (The parts at book price: the customer's bill for them, in full however late; its own line.)
			if (const int Parts = PartsDue(C.What, Tune); Parts > 0)
			{
				C.Paid += Parts;
				Money += Parts;
				Lines.push_back({"contract:" + std::to_string(C.Id) + ":parts", C.What.Title + ": parts at book price", Parts, Now});
			}
			const size_t T = static_cast<size_t>(C.What.Tier - 1);
			Rep += (T < Tune.RepPerTier.size() ? Tune.RepPerTier[T] : 1) + std::max(0, Cr.Rep);
			continue;
		}
		if (IsLost(C.What, Worked, Tune))
		{
			End(C, Stage::Lost, Now);
			Rep = std::max(0, Rep - Tune.RepLost);
		}
	}
	return Changes - Before;
}

bool Book::Charge(const std::string& Label, int Amount, double Now, std::string* Why)
{
	if (Amount < 0) return false;
	if (Amount > Money)
	{
		if (Why) *Why = "Not enough in the purse: " + Pounds(Amount) + " wanted, " + Pounds(Money) + " there";
		return false;
	}
	Money -= Amount;
	if (Amount > 0) Lines.push_back({"charge:" + std::to_string(Lines.size()), Label, -Amount, Now});
	++Changes;
	return true;
}

void Book::MaxPurse(int Amount, double Now)
{
	if (Amount <= Money) return;
	Lines.push_back({"debug:" + std::to_string(Lines.size()), "Debug: max my money", Amount - Money, Now});
	Money = Amount;
	++Changes;
}

void Book::MaxReputation()
{
	const int Top = Tune.TierAt.empty() ? 0 : Tune.TierAt[std::min<size_t>(Tune.TierAt.size(), 5) - 1];
	if (Rep >= Top) return;
	Rep = Top;
	++Changes;
}

void Book::Refund(const std::string& Label, int Amount, double Now)
{
	if (Amount <= 0) return;
	Money += Amount;
	Lines.push_back({"refund:" + std::to_string(Lines.size()), Label, Amount, Now});
	++Changes;
}

bool Book::WasAwarded(const std::string& Id) const { return std::find(Got.begin(), Got.end(), Id) != Got.end(); }

bool Book::Award(const std::string& Id, const std::string& Label, int Amount, double Now)
{
	if (WasAwarded(Id)) return false;
	Got.push_back(Id);
	Money += Amount;
	// (A marker with no money, as the free first truck is, leaves no line.)
	if (Amount != 0) Lines.push_back({Id, Label, Amount, Now});
	++Changes;
	return true;
}

void Book::Forget(int KeepEnded)
{
	int N = 0;
	for (const Contract& C : List)
		if (Ended(C.At)) ++N;
	if (N <= KeepEnded) return;
	int Drop = N - KeepEnded;
	// (The oldest ended ones go first: the list is in the order posted.)
	List.erase(std::remove_if(List.begin(), List.end(), [&Drop](const Contract& C) { return Drop > 0 && Ended(C.At) && Drop-- > 0; }), List.end());
	if (Lines.size() > 200) Lines.erase(Lines.begin(), Lines.end() - 200);
	++Changes;
}

std::string Book::Save() const
{
	std::string S = "{" + Key("version") + "1," + Key("purse") + std::to_string(Money) + "," + Key("reputation") + std::to_string(Rep) + "," +
		Key("nextId") + std::to_string(NextId) + "," + Key("clock") + Num(Time) + "," + Key("rents") + std::to_string(Rents) + "," + Key("got") + "[";
	for (size_t I = 0; I < Got.size(); ++I) S += (I ? "," : "") + Quote(Got[I]);
	S += "]," + Key("ledger") + "[";
	for (size_t I = 0; I < Lines.size(); ++I)
	{
		const LedgerLine& L = Lines[I];
		S += std::string(I ? "," : "") + "{" + Key("id") + Quote(L.Id) + "," + Key("label") + Quote(L.Label) + "," + Key("amount") + std::to_string(L.Amount) + "," +
			Key("time") + Num(L.Time) + "}";
	}
	S += "]," + Key("contracts") + "[";
	for (size_t I = 0; I < List.size(); ++I)
	{
		const Contract& C = List[I];
		const Offer& O = C.What;
		S += std::string(I ? "," : "") + "{" + Key("id") + std::to_string(C.Id) + "," + Key("stage") + Quote(Name(C.At)) + "," + Key("posted") + Num(C.Posted) + "," +
			Key("taken") + Num(C.Taken) + "," + Key("ended") + Num(C.Ended) + "," + Key("paid") + std::to_string(C.Paid) + "," + Key("takenBy") + Quote(C.TakenBy) + "," +
			Key("type") + Quote(O.Type) + "," + Key("from") + Quote(Name(O.From)) + "," + Key("tier") + std::to_string(O.Tier) + "," + Key("title") + Quote(O.Title) + "," +
			Key("brief") + Quote(O.Brief) + "," + Key("caller") + Quote(O.Caller) + "," + Key("place") + Quote(O.PlaceName) + "," + Key("x") + Num(O.X) + "," +
			Key("z") + Num(O.Z) + "," + Key("pay") + std::to_string(O.Pay) + "," + Key("parts") + std::to_string(O.Parts) + "," + Key("board") + Num(O.BoardSeconds) + "," + Key("work") + Num(O.WorkSeconds) + "," +
			Key("seed") + Quote(O.Seed);
		if (O.bNeverLost) S += "," + Key("neverLost") + "true";
		if (O.LateFloor >= 0.0) S += "," + Key("lateFloor") + Num(O.LateFloor);
		if (!C.WorkedWith.empty()) S += "," + Key("workedWith") + Quote(C.WorkedWith);
		if (C.Bonus) S += "," + Key("bonus") + std::to_string(C.Bonus);
		if (!O.Standing.empty()) S += "," + Key("standing") + Quote(O.Standing);
		if (!O.Needs.empty())
		{
			S += "," + Key("needs") + "[";
			for (size_t N = 0; N < O.Needs.size(); ++N) S += (N ? "," : "") + Quote(O.Needs[N]);
			S += "]";
		}
		if (O.bHasWedge)
			S += "," + Key("wedge") + "[" + Num(O.Where.FromX) + "," + Num(O.Where.FromZ) + "," + Num(O.Where.BearingMin) + "," + Num(O.Where.BearingMax) + "," +
				Num(O.Where.DistMin) + "," + Num(O.Where.DistMax) + "]";
		S += "," + Key("goals") + "[";
		for (size_t G = 0; G < O.Goals.size(); ++G)
		{
			const Goal& Gl = O.Goals[G];
			S += std::string(G ? "," : "") + "{" + Key("kind") + Quote(Gl.Kind) + "," + Key("who") + Quote(Gl.Who) + "," + Key("x") + Num(Gl.X) + "," + Key("z") + Num(Gl.Z) +
				"," + Key("r") + Num(Gl.R) + "," + Key("arg") + Quote(Gl.Arg) + "}";
		}
		S += "]}";
	}
	return S + "]}";
}

bool Book::Load(const std::string& Text, std::string* Why)
{
	DeadIronSim::Json J;
	std::string Err;
	if (!DeadIronSim::Json::Parse(Text, J, &Err) || !J.IsObject())
	{
		if (Why) *Why = Err.empty() ? "not a contracts book" : Err;
		return false;
	}
	Book B(Tune);
	B.Money = static_cast<int>(std::lround(J.Num("purse", 0)));
	B.Rep = std::max(0, static_cast<int>(std::lround(J.Num("reputation", 0))));
	B.NextId = std::max(1, static_cast<int>(std::lround(J.Num("nextId", 1))));
	B.Time = std::max(0.0, J.Num("clock", 0.0));
	B.Rents = std::max(0, static_cast<int>(std::lround(J.Num("rents", 0))));
	if (const DeadIronSim::Json* G = J.Get("got"); G && G->IsArray())
		for (const DeadIronSim::Json& E : G->A) B.Got.push_back(E.S);
	if (const DeadIronSim::Json* L = J.Get("ledger"); L && L->IsArray())
		for (const DeadIronSim::Json& E : L->A) B.Lines.push_back({E.Str("id"), E.Str("label"), static_cast<int>(std::lround(E.Num("amount"))), E.Num("time")});
	if (const DeadIronSim::Json* Cs = J.Get("contracts"); Cs && Cs->IsArray())
		for (const DeadIronSim::Json& E : Cs->A)
		{
			Contract C;
			C.Id = static_cast<int>(std::lround(E.Num("id")));
			if (C.Id <= 0 || !Parse(E.Str("stage"), C.At)) continue;
			C.Posted = E.Num("posted");
			C.Taken = E.Num("taken");
			C.Ended = E.Num("ended");
			C.Paid = static_cast<int>(std::lround(E.Num("paid")));
			C.TakenBy = E.Str("takenBy");
			Offer& O = C.What;
			O.Type = E.Str("type");
			Parse(E.Str("from", "board"), O.From);
			O.Tier = std::clamp(static_cast<int>(std::lround(E.Num("tier", 1))), 1, 5);
			O.Title = E.Str("title");
			O.Brief = E.Str("brief");
			O.Caller = E.Str("caller");
			O.PlaceName = E.Str("place");
			O.X = E.Num("x");
			O.Z = E.Num("z");
			O.Pay = static_cast<int>(std::lround(E.Num("pay")));
			O.Parts = std::max(0, static_cast<int>(std::lround(E.Num("parts", 0))));
			O.BoardSeconds = E.Num("board");
			O.WorkSeconds = E.Num("work");
			O.Seed = E.Str("seed");
			O.bNeverLost = E.Bool("neverLost", false);
			O.LateFloor = E.Num("lateFloor", -1.0);
			C.WorkedWith = E.Str("workedWith");
			C.Bonus = static_cast<int>(std::lround(E.Num("bonus", 0)));
			O.Standing = E.Str("standing");
			if (const DeadIronSim::Json* Ns = E.Get("needs"); Ns && Ns->IsArray())
				for (const DeadIronSim::Json& N : Ns->A) O.Needs.push_back(N.S);
			if (const DeadIronSim::Json* W = E.Get("wedge"); W && W->IsArray() && W->A.size() == 6)
			{
				O.bHasWedge = true;
				O.Where = {W->At(0), W->At(1), W->At(2), W->At(3), W->At(4), W->At(5)};
			}
			if (const DeadIronSim::Json* Gs = E.Get("goals"); Gs && Gs->IsArray())
				for (const DeadIronSim::Json& G : Gs->A)
				{
					Goal Gl;
					Gl.Kind = G.Str("kind");
					Gl.Who = G.Str("who");
					Gl.X = G.Num("x");
					Gl.Z = G.Num("z");
					Gl.R = G.Num("r");
					Gl.Arg = G.Str("arg");
					O.Goals.push_back(Gl);
				}
			B.NextId = std::max(B.NextId, C.Id + 1);
			B.List.push_back(C);
		}
	B.Changes = Changes + 1;
	B.CanDo = CanDo;
	*this = B;
	return true;
}

std::string TimeLeft(double Seconds)
{
	if (Seconds < 60.0) return "under a minute";
	const long Min = std::lround(std::floor(Seconds / 60.0));
	char Buf[48];
	if (Min >= 24 * 60)
	{
		const long H = (Min % (24 * 60)) / 60;
		if (H) std::snprintf(Buf, sizeof(Buf), "%ld d %ld h", Min / (24 * 60), H);
		else std::snprintf(Buf, sizeof(Buf), "%ld d", Min / (24 * 60));
	}
	else if (Min >= 60)
	{
		if (Min % 60) std::snprintf(Buf, sizeof(Buf), "%ld h %ld min", Min / 60, Min % 60);
		else std::snprintf(Buf, sizeof(Buf), "%ld h", Min / 60);
	}
	else std::snprintf(Buf, sizeof(Buf), "%ld min", Min);
	return Buf;
}

std::string Pounds(int Amount)
{
	// (The pound sign as UTF-8.)
	return std::string(Amount < 0 ? "-" : "") + "\xC2\xA3" + std::to_string(Amount < 0 ? -Amount : Amount);
}

std::string Compass(double Degrees)
{
	static const char* const Points[] = {"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"};
	const double D = std::fmod(std::fmod(Degrees, 360.0) + 360.0, 360.0);
	return Points[static_cast<int>(std::lround(D / 45.0)) % 8];
}

std::string Roughly(double Metres)
{
	char Buf[48];
	if (Metres < 950.0)
	{
		std::snprintf(Buf, sizeof(Buf), "about %ld m", std::max(1L, std::lround(Metres / 100.0)) * 100);
		return Buf;
	}
	const double Km = std::lround(Metres / 250.0) / 4.0;
	const long Quarters = std::lround(Km * 4.0);
	if (Quarters % 4 == 0) std::snprintf(Buf, sizeof(Buf), "about %ld km", Quarters / 4);
	else if (Quarters % 2 == 0) std::snprintf(Buf, sizeof(Buf), "about %.1f km", Km);
	else std::snprintf(Buf, sizeof(Buf), "about %.2f km", Km);
	return Buf;
}

void BearingTo(double FromX, double FromZ, double X, double Z, double& Degrees, double& Metres)
{
	const double Dx = X - FromX, Dz = Z - FromZ;
	Metres = std::sqrt(Dx * Dx + Dz * Dz);
	// (North is -z, east is +x.)
	Degrees = std::fmod(std::atan2(Dx, -Dz) * 180.0 / 3.14159265358979323846 + 360.0, 360.0);
}

bool Inside(const Wedge& W, double X, double Z)
{
	double Deg = 0.0, M = 0.0;
	BearingTo(W.FromX, W.FromZ, X, Z, Deg, M);
	if (M < W.DistMin || M > W.DistMax) return false;
	const double Span = std::fmod(std::fmod(W.BearingMax - W.BearingMin, 360.0) + 360.0, 360.0);
	const double Off = std::fmod(std::fmod(Deg - W.BearingMin, 360.0) + 360.0, 360.0);
	return Off <= Span;
}

std::string Describe(const Wedge& W, const std::string& From)
{
	const double Span = std::fmod(std::fmod(W.BearingMax - W.BearingMin, 360.0) + 360.0, 360.0);
	const std::string Far = Roughly(W.DistMax);
	std::string Near = Roughly(W.DistMin);
	std::string Out = Compass(W.BearingMin + Span * 0.5) + " of " + From + ", ";
	if (Near == Far) return Out + Far;
	// "about 1.5 km to about 2 km" -> "about 1.5 to 2 km" when the units match.
	const auto Unit = [](const std::string& S) { return S.substr(S.rfind(' ') + 1); };
	if (Unit(Near) == Unit(Far)) Near = Near.substr(0, Near.rfind(' '));
	return Out + Near + " to " + Far.substr(6);
}
} // namespace DeadIronContracts
