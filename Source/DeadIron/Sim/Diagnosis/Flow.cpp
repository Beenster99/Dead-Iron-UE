#include "Diagnosis/Flow.h"

#include <algorithm>

#include "Vehicle/SimJson.h"

namespace DeadIronDiagnosis
{
namespace FlowDetail
{
// The most answered questions drawn one by one; earlier ones fold into one box.
const size_t FlowMostAsked = 6;

std::string FlowNames(const std::vector<const Suspect*>& L, size_t Most)
{
	std::string Out;
	for (size_t i = 0; i < L.size() && i < Most; i++) Out += (i ? ", " : "") + L[i]->Name;
	if (L.size() > Most) Out += ", +" + std::to_string(L.size() - Most) + " more";
	return Out;
}

std::string FlowLower(std::string S)
{
	if (!S.empty() && S[0] >= 'A' && S[0] <= 'Z' && !(S.size() > 1 && S[1] >= 'A' && S[1] <= 'Z')) S[0] = char(S[0] - 'A' + 'a');
	return S;
}
} // namespace FlowDetail

std::string WhereSay(const std::string& Where)
{
	if (Where.empty()) return std::string();
	if (Where == "under") return "under her";
	if (Where == "cab") return "in her cab";
	// A part's id in words: "fuelFilter" is "fuel filter", "lampL" "left lamp".
	std::string Id = Where, Side;
	if (Id.size() > 1 && (Id.back() == 'L' || Id.back() == 'R') && Id[Id.size() - 2] >= 'a' && Id[Id.size() - 2] <= 'z')
	{
		Side = Id.back() == 'L' ? "left " : "right ";
		Id.pop_back();
	}
	std::string Words;
	for (char c : Id)
	{
		if (c >= 'A' && c <= 'Z')
		{
			Words += ' ';
			c = char(c - 'A' + 'a');
		}
		Words += c;
	}
	return "at her " + Side + Words;
}
using namespace FlowDetail;

const FlowNode* Flow::Lit() const
{
	for (const FlowNode& N : Nodes)
		if (N.bLit) return &N;
	return nullptr;
}

ManualRef ManualFor(const std::string& PagesJsonPath, const std::string& FaultId)
{
	ManualRef M;
	DeadIronSim::Json J;
	if (FaultId.empty() || !DeadIronSim::Json::ParseFile(PagesJsonPath, J)) return M;
	const DeadIronSim::Json* Faults = J.Get("faults");
	const DeadIronSim::Json* Pages = J.Get("pages");
	if (!Faults || !Pages || !Pages->IsArray()) return M;
	const int N = int(Faults->Num(FaultId, -1.0));
	if (N <= 0 || N >= int(Pages->A.size())) return M;
	M.Page = N;
	M.Book = J.Str("name");
	if (const DeadIronSim::Json* H = Pages->A[size_t(N)].Get("heads"))
		if (H->IsArray() && !H->A.empty()) M.Heading = H->A.back().S;
	return M;
}

std::vector<std::string> FixSteps(const Suspect& S, const ManualRef* Manual)
{
	std::vector<std::string> Out;
	if (Manual && Manual->Page > 0)
		Out.push_back("Turn to page " + std::to_string(Manual->Page) + " of her workshop manual" + (Manual->Heading.empty() ? std::string() : " (" + Manual->Heading + ")") +
			": the shelf on the west wall");
	else Out.push_back("Look it up in her workshop manual, on the shelf on the west wall");
	Out.push_back("Put right the " + FlowLower(S.Name));
	Out.push_back("On the board: Fixed it, try her again");
	Out.push_back("Try her: if she's still not right, the card carries on with the rest");
	return Out;
}

Flow BuildFlow(const Charts& C, const Card& K, const Vehicle& V, const ManualRef* Manual)
{
	Flow F;
	const Symptom* Sy = C.SymptomById(K.Symptom);
	if (!Sy) return F;
	const CardView View = Evaluate(C, K, V);
	F.State = View.State;
	auto Add = [&F](EFlowNode Kind, const std::string& Title, const std::string& Text, int Col, int Row) {
		FlowNode N;
		N.Kind = Kind;
		N.Title = Title;
		N.Text = Text;
		N.Col = Col;
		N.Row = Row;
		F.Nodes.push_back(N);
		F.Cols = std::max(F.Cols, Col + 1);
		F.Rows = std::max(F.Rows, Row + 1);
		return int(F.Nodes.size()) - 1;
	};
	auto Link = [&F](int From, int To, const std::string& Label, bool bTaken) {
		FlowEdge E;
		E.From = From;
		E.To = To;
		E.Label = Label;
		E.bTaken = bTaken;
		F.Edges.push_back(E);
	};

	// The suspects at the start: the symptom's, less those already put right on this card.
	std::vector<const Suspect*> In;
	for (const Suspect* S : C.SuspectsFor(K.Symptom, V))
		if (std::find(K.Fixed.begin(), K.Fixed.end(), S->Fault) == K.Fixed.end()) In.push_back(S);
	int Row = 0;
	std::string StartText = std::to_string(In.size()) + " suspect" + (In.size() == 1 ? "" : "s");
	if (K.Round > 0) StartText += ", " + std::to_string(K.Fixed.size()) + " put right so far";
	int Prev = Add(EFlowNode::Start, Sy->Title, StartText, 0, Row++);

	// Each answer in turn, and what it struck off.
	std::vector<const Given*> Asked;
	for (const Given& G : K.Answers)
		if (C.CheckById(G.Check)) Asked.push_back(&G);
	size_t First = Asked.size() > FlowMostAsked ? Asked.size() - FlowMostAsked : 0;
	std::string PrevLabel;
	for (size_t i = 0; i < Asked.size(); i++)
	{
		const Given& G = *Asked[i];
		const Check& Ch = *C.CheckById(G.Check);
		const Answer* A = Ch.AnswerById(G.Answer);
		std::vector<const Suspect*> Struck, Left;
		for (const Suspect* S : In) (S->CanGive(Ch, G.Answer) ? Left : Struck).push_back(S);
		In = Left;
		if (i < First)
		{
			if (i + 1 == First)
			{
				const int N = Add(EFlowNode::Asked, std::to_string(First) + " earlier answer" + (First == 1 ? "" : "s"), std::to_string(In.size()) + " still in after them", 0, Row++);
				Link(Prev, N, PrevLabel, true);
				Prev = N;
				PrevLabel.clear();
			}
			continue;
		}
		const int N = Add(EFlowNode::Asked, ShortAsk(Ch), std::string(), 0, Row);
		F.Nodes[size_t(N)].Check = Ch.Id;
		if (G.bByTest) F.Nodes[size_t(N)].Text = "tested by " + G.Who;
		else if (!G.Who.empty()) F.Nodes[size_t(N)].Text = G.Who;
		Link(Prev, N, PrevLabel, true);
		if (!Struck.empty())
		{
			const int X = Add(EFlowNode::Struck, "Rules out", FlowNames(Struck, 3), 1, Row);
			Link(N, X, std::string(), false);
		}
		Row++;
		Prev = N;
		PrevLabel = A ? ShortSay(*A) : G.Answer;
	}

	// Where the card is now.
	auto FoundAndSteps = [&](const Suspect& S, bool bLikely) {
		const int N = Add(EFlowNode::Found, (bLikely ? "Likeliest first: " : "Found: ") + S.Name, S.Part, 0, Row++);
		F.Nodes[size_t(N)].Fault = S.Fault;
		F.Nodes[size_t(N)].bLit = true;
		Link(Prev, N, PrevLabel, true);
		Prev = N;
		if (Manual && Manual->Page > 0)
		{
			const int M = Add(EFlowNode::Manual, Manual->Book.empty() ? "Workshop manual" : Manual->Book,
				"Page " + std::to_string(Manual->Page) + (Manual->Heading.empty() ? std::string() : ": " + Manual->Heading), 1, Row - 1);
			Link(N, M, std::string(), false);
		}
		int Num = 1;
		for (const std::string& St : FixSteps(S, Manual))
		{
			const int P = Add(EFlowNode::Step, St, std::string(), 0, Row++);
			F.Nodes[size_t(P)].Number = Num++;
			Link(Prev, P, std::string(), false);
			Prev = P;
		}
	};
	switch (View.State)
	{
	case ECardState::Asking:
	{
		if (!View.Next) break;
		const Check& Ch = *View.Next;
		const int N = Add(EFlowNode::Ask, ShortAsk(Ch), WhereSay(Ch.Where), 0, Row++);
		F.Nodes[size_t(N)].Check = Ch.Id;
		F.Nodes[size_t(N)].bLit = true;
		Link(Prev, N, PrevLabel, true);
		int Col = 0;
		for (const Answer& A : Ch.Answers)
		{
			std::vector<const Suspect*> Left;
			for (const Suspect* S : View.In)
				if (S->CanGive(Ch, A.Id)) Left.push_back(S);
			std::string Title, Text, Fault;
			const Answer* Ok = Ch.Ok();
			if (Left.empty())
			{
				Title = "Nothing fits";
				Text = "none of these gives that";
			}
			else if (Left.size() == 1 && Ok && A.Id != Ok->Id)
			{
				Title = "Found: " + Left[0]->Name;
				Fault = Left[0]->Fault;
			}
			else if (Left.size() == 1)
			{
				Title = "Only one left";
				Text = Left[0]->Name + ": one more test to see it";
			}
			else
			{
				Title = std::to_string(Left.size()) + " left";
				Text = FlowNames(Left, 3);
			}
			const int O = Add(EFlowNode::Outcome, Title, Text, Col++, Row);
			F.Nodes[size_t(O)].Fault = Fault;
			Link(N, O, ShortSay(A), false);
		}
		Row++;
		break;
	}
	case ECardState::Found:
		if (View.Found) FoundAndSteps(*View.Found, false);
		break;
	case ECardState::Nothing:
		if (View.Likely) FoundAndSteps(*View.Likely, true);
		else
		{
			const int N = Add(EFlowNode::Stuck, "Nothing on this chart fits", "Take back an answer that was a guess, or start a card for something else she does", 0, Row++);
			F.Nodes[size_t(N)].bLit = true;
			Link(Prev, N, PrevLabel, true);
		}
		break;
	case ECardState::Several:
	{
		const int N = Add(EFlowNode::Stuck, "The tests can't tell these apart", FlowNames(View.In, 4), 0, Row++);
		F.Nodes[size_t(N)].bLit = true;
		Link(Prev, N, PrevLabel, true);
		break;
	}
	default:
		break;
	}
	return F;
}
} // namespace DeadIronDiagnosis
