#include "Loop/Standing.h"

#include "Contracts/Contracts.h"
#include "Loop/Words.h"
#include "Vehicle/SimJson.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace DeadIronLoop
{
namespace
{
const char* const OfferPrefix = "offer:";
const char* const RunPrefix = "standing:";
// Ended arrangements kept for the record (the truck sheet's "held" lines, a saved game).
constexpr size_t KeepEnded = 8;
// 0..1 from a seed and a number (splitmix's finaliser, as the director's Mix).
double Roll(uint32_t Seed, uint32_t N)
{
	uint64_t Z = (uint64_t(Seed) << 32) ^ (uint64_t(N) * 0x9E3779B97F4A7C15ull);
	Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
	Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
	Z ^= Z >> 31;
	return double(uint32_t(Z ^ (Z >> 32))) / 4294967296.0;
}
} // namespace

bool StandingTuning::Load(const DeadIronSim::Json& J)
{
	OfferEveryMinutes = std::max(1.0, J.Num("offerEveryMinutes", OfferEveryMinutes));
	FirstOfferMinutes = std::max(0.0, J.Num("firstOfferMinutes", FirstOfferMinutes));
	BoardMinutes = std::max(1.0, J.Num("boardMinutes", BoardMinutes));
	MostHeld = std::max(0, int(J.Num("mostHeld", MostHeld)));
	Misses = std::max(1, int(J.Num("misses", Misses)));
	RetryMinutes = std::max(0.05, J.Num("retryMinutes", RetryMinutes));
	FleetBias = std::max(1.0, J.Num("fleetBias", FleetBias));
	Kinds.clear();
	if (const DeadIronSim::Json* L = J.Get("kinds"))
		for (const DeadIronSim::Json& Q : L->A)
		{
			StandingKind K;
			K.Id = Q.Str("id");
			K.Name = Q.Str("name");
			K.Caller = Q.Str("caller");
			K.About = Q.Str("about");
			K.Tier = std::clamp(int(Q.Num("tier", 1)), 1, 5);
			K.Type = Q.Str("type");
			K.Variant = Q.Str("variant");
			K.RunPay = std::max(0, int(Q.Num("runPay", 0)));
			K.EveryMinutes = std::max(1.0, Q.Num("everyMinutes", 60));
			K.SnowEveryMinutes = std::max(0.0, Q.Num("snowEveryMinutes", 0));
			K.Weight = std::max(0.0, Q.Num("weight", 1));
			if (const DeadIronSim::Json* N = Q.Get("needs"))
				for (const DeadIronSim::Json& E : N->A) K.Needs.push_back(E.S);
			if (K.Id.empty() || K.Type.empty() || K.RunPay <= 0) return false;
			Kinds.push_back(std::move(K));
		}
	return !Kinds.empty();
}

const StandingKind* StandingTuning::Find(const std::string& Id) const
{
	for (const StandingKind& K : Kinds)
		if (K.Id == Id) return &K;
	return nullptr;
}

bool Arrangement::operator==(const Arrangement& O) const
{
	return Id == O.Id && Kind == O.Kind && Truck == O.Truck && TruckTitle == O.TruckTitle && Since == O.Since && NextRun == O.NextRun && Run == O.Run &&
		Runs == O.Runs && Missed == O.Missed && Earned == O.Earned && bEnded == O.bEnded && EndedAt == O.EndedAt && EndedWhy == O.EndedWhy;
}

std::string Standing::OfferDue(double Now, int Open, int TierOpen, const std::function<bool(const std::vector<std::string>&)>& Can, uint32_t Seed) const
{
	const double At = OfferAt < 0 ? Tune.FirstOfferMinutes * 60.0 : OfferAt;
	if (Now < At || Open > 0 || Held() >= Tune.MostHeld) return std::string();
	// (Kinds the team holds already aren't offered again; one the fleet could hold leans in.)
	std::vector<const StandingKind*> Fit;
	std::vector<double> W;
	double Sum = 0;
	for (const StandingKind& K : Tune.Kinds)
	{
		if (K.Tier > TierOpen || K.Weight <= 0) continue;
		bool bHeld = false;
		for (const Arrangement& A : List)
			if (!A.bEnded && A.Kind == K.Id) bHeld = true;
		if (bHeld) continue;
		const double X = K.Weight * (Can && Can(K.Needs) ? Tune.FleetBias : 1.0);
		Fit.push_back(&K);
		W.push_back(X);
		Sum += X;
	}
	if (Fit.empty()) return std::string();
	double Pick = Roll(Seed, uint32_t(NextId) * 977u + uint32_t(Now / 60.0)) * Sum;
	for (size_t I = 0; I < Fit.size(); ++I)
	{
		Pick -= W[I];
		if (Pick < 0) return Fit[I]->Id;
	}
	return Fit.back()->Id;
}

void Standing::Offered(double Now, uint32_t Seed)
{
	OfferAt = Now + Tune.OfferEveryMinutes * 60.0 * (0.75 + 0.5 * Roll(Seed, uint32_t(Now) + 17u));
}

DeadIronContracts::Offer Standing::CardFor(const StandingKind& K, double BoardMinutes)
{
	DeadIronContracts::Offer O;
	O.Type = "standing";
	O.From = DeadIronContracts::Source::Board;
	O.Tier = K.Tier;
	O.Title = "Standing work: " + K.Name;
	O.Caller = K.Caller;
	O.Pay = K.RunPay;
	O.BoardSeconds = BoardMinutes * 60.0;
	O.WorkSeconds = 0;
	O.Needs = K.Needs;
	O.Standing = OfferPrefix + K.Id;
	O.Seed = "standing-offer:" + K.Id;
	std::ostringstream B;
	B << K.About << " " << DeadIronContracts::Pounds(K.RunPay) << " a run, about every " << int(K.EveryMinutes) << " minutes";
	if (K.SnowEveryMinutes > 0 && K.SnowEveryMinutes < K.EveryMinutes) B << " (every " << int(K.SnowEveryMinutes) << " while snow lies)";
	B << ". One of your trucks holds it while you keep it; you drive every run.";
	O.Brief = B.str();
	return O;
}

std::string Standing::OfferedKind(const std::string& S)
{
	const std::string P(OfferPrefix);
	return S.rfind(P, 0) == 0 ? S.substr(P.size()) : std::string();
}

std::string Standing::RunKey(int Id) { return RunPrefix + std::to_string(Id); }

int Standing::RunId(const std::string& Key)
{
	const std::string P(RunPrefix);
	if (Key.rfind(P, 0) != 0) return 0;
	return std::atoi(Key.c_str() + P.size());
}

int Standing::Agree(const std::string& Kind, const std::string& Truck, const std::string& TruckTitle, double Now)
{
	const StandingKind* K = Tune.Find(Kind);
	if (!K || Truck.empty() || HeldBy(Truck) || Held() >= Tune.MostHeld) return 0;
	Arrangement A;
	A.Id = NextId++;
	A.Kind = Kind;
	A.Truck = Truck;
	A.TruckTitle = TruckTitle;
	A.Since = Now;
	// (The first run comes round soon: the caller has work waiting.)
	A.NextRun = Now + std::min(K->EveryMinutes, 10.0) * 60.0;
	List.push_back(A);
	return A.Id;
}

Arrangement* Standing::Mutable(int Id)
{
	for (Arrangement& A : List)
		if (A.Id == Id) return &A;
	return nullptr;
}

const Arrangement* Standing::Find(int Id) const
{
	for (const Arrangement& A : List)
		if (A.Id == Id) return &A;
	return nullptr;
}

const Arrangement* Standing::HeldBy(const std::string& Truck) const
{
	for (const Arrangement& A : List)
		if (!A.bEnded && A.Truck == Truck) return &A;
	return nullptr;
}

int Standing::Held() const
{
	int N = 0;
	for (const Arrangement& A : List)
		if (!A.bEnded) ++N;
	return N;
}

std::vector<int> Standing::RunsDue(double Now) const
{
	std::vector<int> Out;
	for (const Arrangement& A : List)
		if (!A.bEnded && A.Run == 0 && Now >= A.NextRun) Out.push_back(A.Id);
	return Out;
}

void Standing::RunPosted(int Id, int ContractId, double Now)
{
	Arrangement* A = Mutable(Id);
	if (!A || A->bEnded) return;
	if (ContractId > 0) A->Run = ContractId;
	else A->NextRun = Now + Tune.RetryMinutes * 60.0;
}

void Standing::RunEnded(int Id, bool bDone, int Paid, double Now, bool bSnow)
{
	Arrangement* A = Mutable(Id);
	if (!A || A->bEnded) return;
	const StandingKind* K = Tune.Find(A->Kind);
	A->Run = 0;
	if (bDone)
	{
		++A->Runs;
		A->Missed = 0;
		A->Earned += std::max(0, Paid);
	}
	else if (++A->Missed >= Tune.Misses)
	{
		A->bEnded = true;
		A->EndedAt = Now;
		A->EndedWhy = (K && !K->Caller.empty() ? K->Caller : std::string("The caller")) + " found someone else after " + std::to_string(A->Missed) + " missed runs";
	}
	const double Every = K ? (bSnow && K->SnowEveryMinutes > 0 ? K->SnowEveryMinutes : K->EveryMinutes) : 60.0;
	A->NextRun = Now + Every * 60.0;
	// (Only the last few ended are kept.)
	size_t Ended = 0;
	for (const Arrangement& X : List) Ended += X.bEnded ? 1 : 0;
	while (Ended > KeepEnded)
		for (auto It = List.begin(); It != List.end(); ++It)
			if (It->bEnded)
			{
				List.erase(It);
				--Ended;
				break;
			}
}

void Standing::TruckGone(const std::string& Truck, double Now, const std::string& Why)
{
	for (Arrangement& A : List)
		if (!A.bEnded && A.Truck == Truck)
		{
			A.bEnded = true;
			A.EndedAt = Now;
			A.EndedWhy = Why.empty() ? std::string("its truck has gone") : Why;
		}
}

std::string Standing::RunWords(const Arrangement& A) const
{
	const StandingKind* K = Tune.Find(A.Kind);
	std::string O = "Standing work";
	if (K && !K->Caller.empty()) O += " for " + K->Caller;
	O += ", as agreed: the " + (A.TruckTitle.empty() ? std::string("truck") : A.TruckTitle) + "'s arrangement, run " + std::to_string(A.Runs + 1) + ".";
	return O;
}

std::string Standing::HoldWords(const Arrangement& A) const
{
	const StandingKind* K = Tune.Find(A.Kind);
	std::string O = (A.bEnded ? "Held " : "Holds ") + (K ? K->Name : A.Kind);
	if (K && !K->Caller.empty()) O += " for " + K->Caller;
	if (K) O += ": " + DeadIronContracts::Pounds(K->RunPay) + " a run";
	O += std::string(K ? ", " : ": ") + std::to_string(A.Runs) + (A.Runs == 1 ? " run" : " runs") + ", " + DeadIronContracts::Pounds(A.Earned) + " so far";
	if (A.bEnded) O += " (ended: " + A.EndedWhy + ")";
	return O + ".";
}

std::string Standing::Save() const
{
	LineOut W;
	W.Key("standing").D(NextId).D(OfferAt).End();
	for (const Arrangement& A : List)
		W.Key("arrangement").D(A.Id).S(A.Kind).S(A.Truck).S(A.TruckTitle).D(A.Since).D(A.NextRun).D(A.Run).D(A.Runs).D(A.Missed).D(A.Earned).B(A.bEnded).D(A.EndedAt)
			.S(A.EndedWhy).End();
	return W.Str();
}

bool Standing::Load(const std::string& Text)
{
	std::istringstream In(Text);
	std::string Row;
	bool bAny = false;
	std::vector<Arrangement> L;
	int Next = 1;
	double At = -1;
	while (std::getline(In, Row))
	{
		LineIn R(Row);
		const std::string K = R.Word();
		if (K == "standing")
		{
			Next = std::max(1, int(R.D()));
			At = R.D();
			bAny = true;
		}
		else if (K == "arrangement")
		{
			Arrangement A;
			A.Id = int(R.D());
			A.Kind = R.S();
			A.Truck = R.S();
			A.TruckTitle = R.S();
			A.Since = R.D();
			A.NextRun = R.D();
			A.Run = int(R.D());
			A.Runs = int(R.D());
			A.Missed = int(R.D());
			A.Earned = int(R.D());
			A.bEnded = R.B();
			A.EndedAt = R.D();
			A.EndedWhy = R.S();
			if (A.Id <= 0) continue;
			Next = std::max(Next, A.Id + 1);
			L.push_back(A);
			bAny = true;
		}
	}
	if (!bAny) return false;
	List = std::move(L);
	NextId = Next;
	OfferAt = At;
	return true;
}
} // namespace DeadIronLoop
