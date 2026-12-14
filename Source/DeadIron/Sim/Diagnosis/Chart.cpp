#include "Diagnosis/Chart.h"

#include <algorithm>
#include <set>

#include "Fix/Diagnosis.h"
#include "Fix/Faults.h"
#include "Vehicle/EngineModel.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/VehicleSpec.h"

namespace DeadIronDiagnosis
{
using DeadIronSim::Json;

std::string Lower(const std::string& S)
{
	std::string L = S;
	for (char& c : L)
		if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
	return L;
}

namespace ChartDetail
{
bool Same(const std::string& A, const std::string& B) { return Lower(A) == Lower(B); }

std::vector<std::string> Strings(const Json* J)
{
	std::vector<std::string> Out;
	if (J && J->IsArray())
		for (const Json& E : J->A)
			if (E.T == Json::Type::String) Out.push_back(E.S);
	return Out;
}

bool Has(const std::vector<std::string>& L, const std::string& S)
{
	for (const std::string& E : L)
		if (Same(E, S)) return true;
	return false;
}
} // namespace ChartDetail
using namespace ChartDetail;

const Answer* Check::AnswerById(const std::string& Want) const
{
	for (const Answer& A : Answers)
		if (Same(A.Id, Want)) return &A;
	return nullptr;
}

const Answer* Check::Ok() const
{
	for (const Answer& A : Answers)
		if (A.bOk) return &A;
	return nullptr;
}

bool Suspect::CanGive(const Check& C, const std::string& Ans) const
{
	auto It = Expect.find(Lower(C.Id));
	if (It == Expect.end())
	{
		const Answer* Ok = C.Ok();
		return Ok && Same(Ok->Id, Ans);
	}
	return Has(It->second, "*") || Has(It->second, Ans);
}

bool Suspect::ShowsAt(const Check& C) const
{
	const Answer* Ok = C.Ok();
	if (!Ok) return false;
	if (!CanGive(C, Ok->Id)) return true;
	// A fault that comes and goes can read sound anywhere: it shows where it can read otherwise (D6).
	if (!bComesAndGoes) return false;
	auto It = Expect.find(Lower(C.Id));
	if (It == Expect.end()) return false;
	for (const std::string& A : It->second)
		if (A != "*" && !Same(A, Ok->Id)) return true;
	return false;
}

bool NeedsHold(const std::vector<std::string>& Needs, const Vehicle& V)
{
	const DeadIronSim::VehicleSpec* S = V.Spec;
	const bool bEngine = S && !S->Trailer && S->HasSlot("engine");
	for (const std::string& N0 : Needs)
	{
		const std::string N = Lower(N0);
		bool bOk = false;
		if (N == "engine") bOk = bEngine;
		else if (N == "trailer") bOk = !bEngine;
		else if (N == "diesel") bOk = bEngine && !DeadIronSim::IsPetrol(*S);
		else if (N == "petrol") bOk = bEngine && DeadIronSim::IsPetrol(*S);
		else if (N == "tracks") bOk = S && S->Tracked;
		else if (N == "wheels") bOk = S && !S->Tracked && S->HasSlot("wheel");
		else if (N == "airbrakes") bOk = V.bAirBrakes && S && S->HasSlot("airTank");
		else if (N.rfind("slot:", 0) == 0) bOk = S && S->HasSlot(N0.substr(5));
		else if (N.rfind("kind:", 0) == 0) bOk = Same(V.Kind, N.substr(5));
		else if (N.rfind("upgrade:", 0) == 0)
		{
			// "upgrade:a|b|c": any one of them fitted.
			const std::string L = N.substr(8);
			size_t From = 0;
			while (!bOk && From <= L.size())
			{
				const size_t Bar = L.find('|', From);
				const std::string One = L.substr(From, Bar == std::string::npos ? std::string::npos : Bar - From);
				bOk = !One.empty() && Has(V.Upgrades, One);
				if (Bar == std::string::npos) break;
				From = Bar + 1;
			}
		}
		if (!bOk) return false;
	}
	return true;
}

namespace ChartDetail
{
bool KnownNeed(const std::string& N0)
{
	const std::string N = Lower(N0);
	return N == "engine" || N == "trailer" || N == "diesel" || N == "petrol" || N == "tracks" || N == "wheels" || N == "airbrakes"
		|| (N.rfind("slot:", 0) == 0 && N.size() > 5) || (N.rfind("kind:", 0) == 0 && N.size() > 5)
		|| (N.rfind("upgrade:", 0) == 0 && N.size() > 8);
}

bool KebabId(const std::string& S)
{
	if (S.empty()) return false;
	for (char c : S)
		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
	return true;
}
} // namespace ChartDetail
using namespace ChartDetail;

bool Charts::AddText(const std::string& FileName, const std::string& Text, std::vector<std::string>& Errors)
{
	Json Root;
	std::string E;
	if (!Json::Parse(Text, Root, &E) || !Root.IsObject())
	{
		Errors.push_back(FileName + ": not a JSON object: " + E);
		return false;
	}
	const size_t Before = Errors.size();
	auto Err = [&](const std::string& M) { Errors.push_back(FileName + ": " + M); };
	for (const auto& KV : Root.O)
		if (KV.first != "symptoms" && KV.first != "checks" && KV.first != "suspects" && KV.first != "about")
			Err("unknown key '" + KV.first + "'");

	if (const Json* L = Root.Get("symptoms"))
		for (const Json& J : L->A)
		{
			Symptom S;
			S.Id = J.Str("id");
			S.Title = J.Str("title");
			S.Say = J.Str("say");
			S.Order = int(J.Num("order"));
			S.Needs = Strings(J.Get("needs"));
			S.File = FileName;
			if (!KebabId(S.Id)) Err("symptom '" + S.Id + "': id must be kebab-case");
			if (S.Title.empty()) Err("symptom " + S.Id + ": no title");
			for (const std::string& N : S.Needs)
				if (!KnownNeed(N)) Err("symptom " + S.Id + ": unknown need '" + N + "'");
			Symptoms.push_back(S);
		}
	if (const Json* L = Root.Get("checks"))
		for (const Json& J : L->A)
		{
			Check C;
			C.Id = J.Str("id");
			C.Ask = J.Str("ask");
			C.Why = J.Str("why");
			C.Tool = J.Str("tool");
			C.Where = J.Str("where");
			C.Short = J.Str("short");
			C.Order = int(J.Num("order"));
			C.Needs = Strings(J.Get("needs"));
			C.File = FileName;
			if (const Json* A = J.Get("answers"))
				for (const Json& AJ : A->A)
				{
					Answer An;
					An.Id = AJ.Str("id");
					An.Say = AJ.Str("say");
					An.Short = AJ.Str("short");
					An.bOk = AJ.Bool("ok");
					C.Answers.push_back(An);
				}
			if (!KebabId(C.Id)) Err("check '" + C.Id + "': id must be kebab-case");
			if (C.Ask.empty() || C.Why.empty()) Err("check " + C.Id + ": needs ask and why");
			if (C.Short.size() > 26) Err("check " + C.Id + ": short is longer than 26 letters");
			if (C.Where.empty()) Err("check " + C.Id + ": needs where (the slot or place the board points at)");
			if (C.Answers.size() < 2 || C.Answers.size() > 6) Err("check " + C.Id + ": wants 2 to 6 answers");
			int Oks = 0;
			std::set<std::string> Ids;
			for (const Answer& An : C.Answers)
			{
				Oks += An.bOk;
				if (!KebabId(An.Id) || An.Say.empty()) Err("check " + C.Id + ": answer '" + An.Id + "' needs a kebab-case id and say");
				if (!Ids.insert(Lower(An.Id)).second) Err("check " + C.Id + ": answer " + An.Id + " twice");
			}
			if (Oks != 1) Err("check " + C.Id + ": exactly one answer must be ok (a sound truck's)");
			for (const std::string& N : C.Needs)
				if (!KnownNeed(N)) Err("check " + C.Id + ": unknown need '" + N + "'");
			Checks.push_back(C);
		}
	if (const Json* L = Root.Get("suspects"))
		for (const Json& J : L->A)
		{
			Suspect S;
			S.Fault = J.Str("fault");
			S.Part = J.Str("part");
			S.Symptoms = Strings(J.Get("symptoms"));
			S.Needs = Strings(J.Get("needs"));
			S.bComesAndGoes = J.Bool("comesAndGoes");
			S.File = FileName;
			if (const Json* X = J.Get("expect"))
				for (const auto& KV : X->O) S.Expect[Lower(KV.first)] = Strings(&KV.second);
			if (S.Fault.empty()) Err("a suspect with no fault");
			if (S.Part.empty()) Err("suspect " + S.Fault + ": no part line");
			if (S.Symptoms.empty()) Err("suspect " + S.Fault + ": no symptoms");
			for (const std::string& N : S.Needs)
				if (!KnownNeed(N)) Err("suspect " + S.Fault + ": unknown need '" + N + "'");
			Suspects.push_back(S);
		}
	return Errors.size() == Before;
}

bool Charts::Finish(std::vector<std::string>& Errors)
{
	const size_t Before = Errors.size();
	std::stable_sort(Symptoms.begin(), Symptoms.end(), [](const Symptom& A, const Symptom& B) { return A.Order < B.Order; });
	std::stable_sort(Checks.begin(), Checks.end(), [](const Check& A, const Check& B) { return A.Order != B.Order ? A.Order < B.Order : Lower(A.Id) < Lower(B.Id); });
	std::set<std::string> Ids;
	for (const Symptom& S : Symptoms)
		if (!Ids.insert("s:" + Lower(S.Id)).second) Errors.push_back(S.File + ": symptom " + S.Id + " defined twice");
	for (const Check& C : Checks)
		if (!Ids.insert("c:" + Lower(C.Id)).second) Errors.push_back(C.File + ": check " + C.Id + " defined twice");
	for (Suspect& S : Suspects)
	{
		if (!Ids.insert("f:" + Lower(S.Fault)).second) Errors.push_back(S.File + ": suspect " + S.Fault + " defined twice");
		if (!DeadIronFix::FaultById(S.Fault)) Errors.push_back(S.File + ": suspect " + S.Fault + ": no such fault (Sim/Fix)");
		if (const DeadIronFix::Diagnosis* D = DeadIronFix::DiagnosisOf(S.Fault)) S.Name = D->Name;
		else if (const DeadIronFix::FaultDef* F = DeadIronFix::FaultById(S.Fault); F && F->bModelled)
			Errors.push_back(S.File + ": suspect " + S.Fault + ": no Fix/Diagnosis row (its name and help heading)");
		if (S.Name.empty()) S.Name = S.Fault;
		for (const std::string& Sy : S.Symptoms)
			if (!SymptomById(Sy)) Errors.push_back(S.File + ": suspect " + S.Fault + ": no such symptom " + Sy);
		for (const auto& KV : S.Expect)
		{
			const Check* C = CheckById(KV.first);
			if (!C) { Errors.push_back(S.File + ": suspect " + S.Fault + ": no such check " + KV.first); continue; }
			if (KV.second.empty()) Errors.push_back(S.File + ": suspect " + S.Fault + ": expect " + KV.first + " is empty");
			for (const std::string& A : KV.second)
				if (A != "*" && !C->AnswerById(A)) Errors.push_back(S.File + ": suspect " + S.Fault + ": check " + KV.first + " has no answer " + A);
		}
		bool bShows = false;
		for (const Check& C : Checks) bShows = bShows || S.ShowsAt(C);
		if (!bShows) Errors.push_back(S.File + ": suspect " + S.Fault + ": a sound truck can't be told from it (no check where it reads differently)");
	}
	return Errors.size() == Before;
}

const Symptom* Charts::SymptomById(const std::string& Id) const
{
	for (const Symptom& S : Symptoms)
		if (Same(S.Id, Id)) return &S;
	return nullptr;
}

const Check* Charts::CheckById(const std::string& Id) const
{
	for (const Check& C : Checks)
		if (Same(C.Id, Id)) return &C;
	return nullptr;
}

const Suspect* Charts::SuspectOf(const std::string& Fault) const
{
	for (const Suspect& S : Suspects)
		if (Same(S.Fault, Fault)) return &S;
	return nullptr;
}

bool Charts::SuspectApplies(const Suspect& S, const Vehicle& V) const
{
	const DeadIronFix::FaultDef* F = DeadIronFix::FaultById(S.Fault);
	return F && V.Spec && DeadIronFix::FaultApplies(*F, *V.Spec) && NeedsHold(S.Needs, V);
}

std::vector<const Symptom*> Charts::SymptomsFor(const Vehicle& V) const
{
	std::vector<const Symptom*> Out;
	for (const Symptom& S : Symptoms)
		if (NeedsHold(S.Needs, V) && !SuspectsFor(S.Id, V).empty()) Out.push_back(&S);
	return Out;
}

std::vector<const Suspect*> Charts::SuspectsFor(const std::string& Sy, const Vehicle& V) const
{
	std::vector<const Suspect*> Out;
	for (const Suspect& S : Suspects)
		if (Has(S.Symptoms, Sy) && SuspectApplies(S, V)) Out.push_back(&S);
	return Out;
}

const Given* Card::AnswerTo(const std::string& Check) const
{
	for (auto It = Answers.rbegin(); It != Answers.rend(); ++It)
		if (Same(It->Check, Check)) return &*It;
	return nullptr;
}

void Card::Give(const Given& G)
{
	Clear(G.Check);
	Answers.push_back(G);
}

void Card::Clear(const std::string& Check)
{
	Answers.erase(std::remove_if(Answers.begin(), Answers.end(), [&](const Given& G) { return Same(G.Check, Check); }), Answers.end());
	Skipped.erase(std::remove_if(Skipped.begin(), Skipped.end(), [&](const std::string& S) { return Same(S, Check); }), Skipped.end());
}

void Card::Skip(const std::string& Check)
{
	Clear(Check);
	Skipped.push_back(Check);
}

void Card::FixedAndAgain(const std::string& Fault)
{
	if (!Fault.empty() && !Has(Fixed, Fault)) Fixed.push_back(Fault);
	Answers.clear();
	Skipped.clear();
	Round++;
}

CardView Evaluate(const Charts& C, const Card& K, const Vehicle& V)
{
	CardView Out;
	if (K.Symptom.empty() || !C.SymptomById(K.Symptom)) return Out;
	for (const Suspect* S : C.SuspectsFor(K.Symptom, V))
	{
		if (Has(K.Fixed, S->Fault)) continue;
		std::string By;
		for (const Given& G : K.Answers)
		{
			const Check* Ch = C.CheckById(G.Check);
			if (Ch && !S->CanGive(*Ch, G.Answer)) { By = Ch->Id; break; }
		}
		if (By.empty()) Out.In.push_back(S);
		else
		{
			Out.Out.push_back(S);
			Out.OutBy.push_back(By);
		}
	}
	// Every applicable, unanswered check that could still rule a suspect out: among the answers some suspect
	// still in can give, one that some other suspect can't. Scored by the most suspects any of those answers
	// leaves in, then by the total they leave (fewer is better).
	struct Score
	{
		size_t Worst, Total;
		const Check* C;
	};
	std::vector<Score> Scored;
	for (const Check& Ch : C.Checks)
	{
		if (K.AnswerTo(Ch.Id) || Has(K.Skipped, Ch.Id) || !NeedsHold(Ch.Needs, V)) continue;
		size_t Worst = 0, Total = 0;
		bool bSplits = false;
		const Answer* Ok = Ch.Ok();
		for (const Answer& A : Ch.Answers)
		{
			size_t Left = 0;
			for (const Suspect* S : Out.In) Left += S->CanGive(Ch, A.Id);
			// (A sound truck's answer splits too when it would rule a suspect out: that is how a card ends "nothing".)
			if (Left == 0 && &A != Ok) continue;
			Worst = std::max(Worst, Left);
			Total += Left;
			if (Left < Out.In.size()) bSplits = true;
		}
		if (bSplits) Scored.push_back({Worst, Total, &Ch});
	}
	std::stable_sort(Scored.begin(), Scored.end(), [](const Score& A, const Score& B) { return A.Worst != B.Worst ? A.Worst < B.Worst : A.Total < B.Total; });
	for (const Score& P : Scored) Out.Useful.push_back(P.C);
	for (const Suspect* S : Out.In) Out.bComesAndGoes = Out.bComesAndGoes || S->bComesAndGoes;
	if (Out.In.empty())
	{
		Out.State = ECardState::Nothing;
		// More than one thing wrong: the best fit among those ruled out.
		for (const Suspect* S : Out.Out)
		{
			int Explains = 0, Against = 0;
			for (const Given& G : K.Answers)
			{
				const Check* Ch = C.CheckById(G.Check);
				const Answer* Ok = Ch ? Ch->Ok() : nullptr;
				if (!Ch || !Ok) continue;
				if (!S->CanGive(*Ch, G.Answer)) Against++;
				else if (!Same(Ok->Id, G.Answer)) Explains++;
			}
			if (Explains == 0) continue;
			if (!Out.Likely || Explains > Out.LikelyExplains || (Explains == Out.LikelyExplains && Against < Out.LikelyAgainst))
			{
				Out.Likely = S;
				Out.LikelyExplains = Explains;
				Out.LikelyAgainst = Against;
			}
		}
		return Out;
	}
	if (Out.In.size() == 1)
	{
		// Confirmed once something it shows (an answer a sound truck wouldn't give) was found.
		const Suspect* S = Out.In.front();
		bool bConfirmed = false;
		for (const Given& G : K.Answers)
			if (const Check* Ch = C.CheckById(G.Check))
				if (const Answer* Ok = Ch->Ok(); Ok && !Same(Ok->Id, G.Answer) && S->CanGive(*Ch, G.Answer)) bConfirmed = true;
		if (bConfirmed)
		{
			Out.State = ECardState::Found;
			Out.Found = S;
			Out.Next = nullptr;
			return Out;
		}
		// Ask what would show it (a check where a sound truck's answer would rule it out).
		for (const Score& P : Scored)
			if (S->ShowsAt(*P.C)) { Out.Next = P.C; break; }
		// (One that comes and goes: no answer rules it out, so ask where it could show, while any is left.)
		if (!Out.Next && S->bComesAndGoes)
			for (const Check& Ch : C.Checks)
				if (!K.AnswerTo(Ch.Id) && !Has(K.Skipped, Ch.Id) && NeedsHold(Ch.Needs, V) && S->ShowsAt(Ch)) { Out.Next = &Ch; break; }
		Out.State = Out.Next ? ECardState::Asking : ECardState::Found;
		if (!Out.Next) Out.Found = S;
		return Out;
	}
	// Guided: the best scored (ties keep the chart's order: Checks are sorted).
	const Check* Best = Scored.empty() ? nullptr : Scored.front().C;
	Out.Next = Best;
	// (No check left to tell them apart: the board shows them all as suspects; the solver fails it.)
	Out.State = Best ? ECardState::Asking : ECardState::Several;
	return Out;
}
namespace ChartDetail
{
// Cut at a word boundary to at most Most letters, with "..." if anything went.
std::string ChartCut(const std::string& S, size_t Most)
{
	if (S.size() <= Most) return S;
	size_t At = S.rfind(' ', Most - 3);
	if (At == std::string::npos || At < Most / 2) At = Most - 3;
	return S.substr(0, At) + "...";
}
} // namespace ChartDetail

std::string ShortAsk(const Check& C) { return C.Short.empty() ? ChartDetail::ChartCut(C.Ask, 26) : C.Short; }

std::string ShortSay(const Answer& A)
{
	if (!A.Short.empty()) return A.Short;
	std::string S = A.Say;
	const size_t Stop = S.find_first_of(":,(");
	if (Stop != std::string::npos && Stop > 0) S = S.substr(0, Stop);
	while (!S.empty() && (S.back() == ' ' || S.back() == '.')) S.pop_back();
	return ChartDetail::ChartCut(S, 22);
}
} // namespace DeadIronDiagnosis
