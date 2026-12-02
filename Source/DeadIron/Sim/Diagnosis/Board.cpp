#include "Diagnosis/Board.h"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <sstream>

namespace DeadIronDiagnosis
{
namespace BoardDetail
{
std::string BoardClean(const std::string& S)
{
	std::string O = S;
	for (char& c : O)
		if (c == '\t' || c == '\n' || c == '\r') c = ' ';
	return O;
}

int BoardInt(const std::string& S, int Default)
{
	if (S.empty()) return Default;
	char* End = nullptr;
	const long V = std::strtol(S.c_str(), &End, 10);
	return End && *End == 0 ? int(V) : Default;
}

double BoardNum(const std::string& S)
{
	return S.empty() ? 0.0 : std::strtod(S.c_str(), nullptr);
}

std::string BoardNumText(double V)
{
	std::ostringstream O;
	O.precision(10);
	O << V;
	return O.str();
}

bool BoardFail(std::string* Err, const std::string& Why)
{
	if (Err) *Err = Why;
	return false;
}
} // namespace BoardDetail
using namespace BoardDetail;

std::string Command(const std::vector<std::string>& W)
{
	std::string Out;
	for (size_t i = 0; i < W.size(); i++)
	{
		if (i) Out += '\t';
		Out += BoardClean(W[i]);
	}
	return Out;
}

std::vector<std::string> Words(const std::string& Line)
{
	std::vector<std::string> Out;
	std::string Cur;
	for (char c : Line)
	{
		if (c == '\t')
		{
			Out.push_back(Cur);
			Cur.clear();
		}
		else if (c != '\r' && c != '\n') Cur += c;
	}
	Out.push_back(Cur);
	return Out;
}

BoardCard* Board::CardOf(const std::string& Truck)
{
	for (BoardCard& B : Cards)
		if (B.Truck == Truck) return &B;
	return nullptr;
}

const BoardCard* Board::CardOf(const std::string& Truck) const
{
	for (const BoardCard& B : Cards)
		if (B.Truck == Truck) return &B;
	return nullptr;
}

bool Board::Apply(const std::string& Line, const Charts* C, std::string* Err)
{
	const std::vector<std::string> W = Words(Line);
	const std::string Op = Lower(W[0]);
	auto Arg = [&](size_t i) { return i < W.size() ? W[i] : std::string(); };
	if (Op == "bay")
	{
		const int B = BoardInt(Arg(1), 0);
		if (B < 1 || B > Bays) return BoardFail(Err, "no bay " + Arg(1));
		Bay = B;
		return true;
	}
	if (Op == "mode")
	{
		const std::string M = Lower(Arg(1));
		if (M != "guided" && M != "whole") return BoardFail(Err, "no mode " + Arg(1));
		bWhole = M == "whole";
		return true;
	}
	const std::string Truck = Arg(1);
	if (Truck.empty()) return BoardFail(Err, Op + ": which truck?");
	if (Op == "symptom")
	{
		const std::string Kind = Arg(2), Sy = Arg(3);
		if (C && !C->SymptomById(Sy)) return BoardFail(Err, "no symptom " + Sy);
		BoardCard* B = CardOf(Truck);
		if (!B)
		{
			Cards.push_back(BoardCard());
			B = &Cards.back();
			B->Truck = Truck;
		}
		B->Kind = Kind;
		B->K = Card();
		B->K.Symptom = C ? C->SymptomById(Sy)->Id : Sy;
		return true;
	}
	if (Op == "drop")
	{
		Cards.erase(std::remove_if(Cards.begin(), Cards.end(), [&](const BoardCard& B) { return B.Truck == Truck; }), Cards.end());
		return true;
	}
	BoardCard* B = CardOf(Truck);
	if (!B || B->K.Symptom.empty()) return BoardFail(Err, "no card on " + Truck);
	if (Op == "answer" || Op == "clear" || Op == "skip")
	{
		const Check* Ch = C ? C->CheckById(Arg(2)) : nullptr;
		if (C && !Ch) return BoardFail(Err, "no check " + Arg(2));
		const std::string CheckId = Ch ? Ch->Id : Arg(2);
		if (Op == "clear")
		{
			B->K.Clear(CheckId);
			return true;
		}
		if (Op == "skip")
		{
			B->K.Skip(CheckId);
			return true;
		}
		const Answer* A = Ch ? Ch->AnswerById(Arg(3)) : nullptr;
		if (Ch && !A) return BoardFail(Err, "no answer " + Arg(3) + " to " + CheckId);
		Given G;
		G.Check = CheckId;
		G.Answer = A ? A->Id : Arg(3);
		G.Who = Arg(4);
		G.bByTest = Arg(5) == "1";
		G.At = BoardNum(Arg(6));
		B->K.Give(G);
		return true;
	}
	if (Op == "fixed")
	{
		const std::string Fault = Arg(2);
		if (C && !C->SuspectOf(Fault)) return BoardFail(Err, "no suspect " + Fault);
		CaseEntry E;
		E.Kind = B->Kind;
		E.Truck = B->Truck;
		E.Symptom = B->K.Symptom;
		E.Fault = C ? C->SuspectOf(Fault)->Fault : Fault;
		std::vector<std::string> Who;
		auto AddWho = [&](const std::string& N) {
			if (!N.empty() && std::find(Who.begin(), Who.end(), N) == Who.end()) Who.push_back(N);
		};
		for (const Given& G : B->K.Answers)
		{
			AddWho(G.Who);
			E.Asked++;
			if (G.bByTest) E.ByTest++;
		}
		AddWho(Arg(3));
		for (size_t i = 0; i < Who.size(); i++) E.Who += (i ? ", " : "") + Who[i];
		E.At = BoardNum(Arg(4));
		Casebook.push_back(E);
		if (Casebook.size() > CasebookMax) Casebook.erase(Casebook.begin(), Casebook.begin() + (Casebook.size() - CasebookMax));
		B->K.FixedAndAgain(E.Fault);
		return true;
	}
	return BoardFail(Err, "no command " + W[0]);
}

std::string Board::Save() const
{
	std::string O = Command({"board", std::to_string(Bay), bWhole ? "whole" : "guided"}) + "\n";
	for (const BoardCard& B : Cards)
	{
		O += Command({"card", B.Truck, B.Kind, B.K.Symptom, std::to_string(B.K.Round)}) + "\n";
		for (const Given& G : B.K.Answers)
			O += Command({"given", G.Check, G.Answer, G.Who, G.bByTest ? "1" : "0", BoardNumText(G.At)}) + "\n";
		for (const std::string& F : B.K.Fixed) O += Command({"fixedfault", F}) + "\n";
		for (const std::string& S : B.K.Skipped) O += Command({"skipped", S}) + "\n";
	}
	for (const CaseEntry& E : Casebook)
		O += Command({"case", E.Kind, E.Truck, E.Symptom, E.Fault, E.Who, std::to_string(E.Asked), std::to_string(E.ByTest), BoardNumText(E.At)}) + "\n";
	return O;
}

bool Board::Load(const std::string& Text)
{
	Board N;
	std::istringstream In(Text);
	std::string Line;
	BoardCard* Cur = nullptr;
	bool bAny = false;
	while (std::getline(In, Line))
	{
		if (Line.empty() || Line == "\r") continue;
		const std::vector<std::string> W = Words(Line);
		auto Arg = [&](size_t i) { return i < W.size() ? W[i] : std::string(); };
		const std::string& Op = W[0];
		if (Op == "board")
		{
			N.Bay = std::clamp(BoardInt(Arg(1), 3), 1, Bays);
			N.bWhole = Arg(2) == "whole";
			bAny = true;
		}
		else if (Op == "card")
		{
			N.Cards.push_back(BoardCard());
			Cur = &N.Cards.back();
			Cur->Truck = Arg(1);
			Cur->Kind = Arg(2);
			Cur->K.Symptom = Arg(3);
			Cur->K.Round = BoardInt(Arg(4), 0);
		}
		else if (Op == "given" && Cur)
		{
			Given G;
			G.Check = Arg(1);
			G.Answer = Arg(2);
			G.Who = Arg(3);
			G.bByTest = Arg(4) == "1";
			G.At = BoardNum(Arg(5));
			Cur->K.Answers.push_back(G);
		}
		else if (Op == "fixedfault" && Cur) Cur->K.Fixed.push_back(Arg(1));
		else if (Op == "skipped" && Cur) Cur->K.Skipped.push_back(Arg(1));
		else if (Op == "case")
		{
			CaseEntry E;
			E.Kind = Arg(1);
			E.Truck = Arg(2);
			E.Symptom = Arg(3);
			E.Fault = Arg(4);
			E.Who = Arg(5);
			E.Asked = BoardInt(Arg(6), 0);
			E.ByTest = BoardInt(Arg(7), 0);
			E.At = BoardNum(Arg(8));
			N.Casebook.push_back(E);
		}
	}
	if (!bAny) return false;
	*this = std::move(N);
	return true;
}
} // namespace DeadIronDiagnosis
