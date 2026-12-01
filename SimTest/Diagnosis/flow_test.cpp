// The board's flow chart (Sim/Diagnosis/Flow.h, Docs/Diagnosis.md "The flow chart on the board"): a card laid
// out as a flow diagram at every stage of a flat-battery card on the Ranger, then every chart card the solver
// works, checked for a sound layout (one box to a cell, every arrow between boxes, the lit box where the team
// is), and the words short enough for the board. Run from the repository root.
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <utility>

#include "Diagnosis/Chart.h"
#include "Diagnosis/Flow.h"
#include "Diagnosis/Observe.h"
#include "Fix/Faults.h"
#include "Vehicle/EngineModel.h"
#include "simtest.h"
#include "charts_load.h"

using namespace DeadIronDiagnosis;

namespace
{
// One box to a cell, every arrow between boxes, one box lit (unless nothing's picked).
bool Sound(const Flow& F, std::string& Why)
{
	std::set<std::pair<int, int>> Cells;
	int Lit = 0;
	for (const FlowNode& N : F.Nodes)
	{
		if (!Cells.insert({N.Col, N.Row}).second) { Why = "two boxes in one cell at " + std::to_string(N.Col) + "," + std::to_string(N.Row) + ": " + N.Title; return false; }
		if (N.Col < 0 || N.Row < 0 || N.Col >= F.Cols || N.Row >= F.Rows) { Why = "a box off the grid: " + N.Title; return false; }
		Lit += N.bLit;
	}
	for (const FlowEdge& E : F.Edges)
		if (E.From < 0 || E.To < 0 || E.From >= int(F.Nodes.size()) || E.To >= int(F.Nodes.size()) || E.From == E.To) { Why = "an arrow to nowhere"; return false; }
	if (!F.Nodes.empty() && Lit != 1) { Why = std::to_string(Lit) + " boxes lit"; return false; }
	return true;
}

// FLOW_DUMP=dir: writes the chart as JSON there (Tools/diagnosis/flow_picture.py draws it, to look at).
void Dump(const Flow& F, const char* Name)
{
	const char* Dir = std::getenv("FLOW_DUMP");
	if (!Dir) return;
	auto Q = [](const std::string& S) {
		std::string O = "\"";
		for (char c : S) O += (c == '"' || c == '\\') ? std::string("\\") + c : std::string(1, c);
		return O + "\"";
	};
	std::string J = "{\"cols\":" + std::to_string(F.Cols) + ",\"rows\":" + std::to_string(F.Rows) + ",\"nodes\":[";
	for (size_t i = 0; i < F.Nodes.size(); i++)
	{
		const FlowNode& N = F.Nodes[i];
		J += (i ? "," : "") + std::string("{\"kind\":") + std::to_string(int(N.Kind)) + ",\"title\":" + Q(N.Title) + ",\"text\":" + Q(N.Text) + ",\"col\":" + std::to_string(N.Col) +
			",\"row\":" + std::to_string(N.Row) + ",\"lit\":" + (N.bLit ? "true" : "false") + ",\"num\":" + std::to_string(N.Number) + ",\"fault\":" + Q(N.Fault) + "}";
	}
	J += "],\"edges\":[";
	for (size_t i = 0; i < F.Edges.size(); i++)
	{
		const FlowEdge& E = F.Edges[i];
		J += (i ? "," : "") + std::string("{\"from\":") + std::to_string(E.From) + ",\"to\":" + std::to_string(E.To) + ",\"label\":" + Q(E.Label) + ",\"taken\":" + (E.bTaken ? "true" : "false") + "}";
	}
	J += "]}";
	if (FILE* Fp = std::fopen((std::string(Dir) + "/" + Name + ".json").c_str(), "w"))
	{
		std::fputs(J.c_str(), Fp);
		std::fclose(Fp);
	}
}

int Count(const Flow& F, EFlowNode K)
{
	int N = 0;
	for (const FlowNode& X : F.Nodes) N += X.Kind == K;
	return N;
}
} // namespace

int main()
{
	Charts C;
	std::vector<std::string> Errors;
	SIMTEST_CHECK(LoadCharts("Data/Diagnosis", C, Errors), "the charts load");
	for (const std::string& E : Errors) std::printf("  %s\n", E.c_str());

	SIMTEST_SECTION("Every question has its few words for the chart");
	{
		int Missing = 0;
		for (const Check& Ch : C.Checks)
			if (Ch.Short.empty())
			{
				std::printf("  check %s (%s): no short\n", Ch.Id.c_str(), Ch.File.c_str());
				Missing++;
			}
		SIMTEST_CHECK(Missing == 0, "every check has a short question (at most 26 letters)");
		size_t Longest = 0;
		for (const Check& Ch : C.Checks)
			for (const Answer& A : Ch.Answers) Longest = std::max(Longest, ShortSay(A).size());
		SIMTEST_CHECK(Longest <= 22, "every answer's words on an arrow fit (22 letters)");
		Answer A;
		A.Say = "Nothing turns: a click, or silence";
		SIMTEST_CHECK(ShortSay(A) == "Nothing turns", "an answer is cut at its first colon");
		SIMTEST_CHECK(WhereSay("fuelFilter") == "at her fuel filter" && WhereSay("lampL") == "at her left lamp" && WhereSay("cab") == "in her cab" && WhereSay("under") == "under her",
			"where a check is done, in words");
	}

	BenchKind K;
	SIMTEST_CHECK(K.Load("ranger"), "the Ranger loads");
	Vehicle V;
	V.Kind = "ranger";
	V.Spec = &K.Spec;

	SIMTEST_SECTION("A flat-battery card, stage by stage");
	{
		Card Kd;
		Kd.Symptom = "flat-batteries";
		Flow F = BuildFlow(C, Kd, V);
		std::string Why;
		SIMTEST_CHECK(Sound(F, Why), ("a new card lays out (" + Why + ")").c_str());
		SIMTEST_CHECK(F.State == ECardState::Asking && F.Nodes.front().Kind == EFlowNode::Start, "it starts at what she does");
		Dump(F, "new");
		const FlowNode* Lit = F.Lit();
		SIMTEST_CHECK(Lit && Lit->Kind == EFlowNode::Ask, "the question to answer now is lit");
		const Check* First = Lit ? C.CheckById(Lit->Check) : nullptr;
		SIMTEST_CHECK(First && Count(F, EFlowNode::Outcome) == int(First->Answers.size()), "an arrow for each of its answers, to what it would leave");
		// Answer as a flat-battery truck would, until found.
		const Bench B = [&]() {
			Bench X = K.New();
			if (const DeadIronFix::FaultDef* D = DeadIronFix::FaultById("flatBatteries"))
			{
				uint32_t s = 5;
				D->Deal(X.T, X.F, *X.Fix, [&s]() { s = s * 1103515245u + 12345u; return double((s >> 8) & 0xffff) / 65536.0; });
			}
			X.T.Systems.Volts = DeadIronSim::RestVolts(*X.Spec, X.T.Systems);
			X.Run(1);
			return X;
		}();
		int Asked = 0;
		bool bAllSound = true;
		for (int Step = 0; Step < 20; Step++)
		{
			const CardView View = Evaluate(C, Kd, V);
			if (View.State != ECardState::Asking || !View.Next) break;
			const Observer O = Observers().Find(View.Next->Id);
			Given G;
			G.Check = View.Next->Id;
			G.Answer = O ? O(B) : std::string();
			G.Who = Step % 2 ? "Bob" : "Alice";
			if (G.Answer.empty()) { Kd.Skip(G.Check); continue; }
			Kd.Give(G);
			Asked++;
			F = BuildFlow(C, Kd, V);
			if (Asked == 2) Dump(F, "asking");
			bAllSound = bAllSound && Sound(F, Why);
		}
		SIMTEST_CHECK(bAllSound, ("every stage lays out (" + Why + ")").c_str());
		ManualRef M;
		M.Book = "Ranger workshop manual";
		M.Page = 142;
		M.Heading = "Flat batteries";
		F = BuildFlow(C, Kd, V, &M);
		Dump(F, "found");
		SIMTEST_CHECK(F.State == ECardState::Found && Count(F, EFlowNode::Asked) == Asked, "found: each question answered is on the chart");
		Lit = F.Lit();
		SIMTEST_CHECK(Lit && Lit->Kind == EFlowNode::Found && Lit->Fault == "flatBatteries", "the fault found is lit");
		bool bPage = false, bFixed = false;
		for (const FlowNode& N : F.Nodes)
		{
			if (N.Kind == EFlowNode::Manual && N.Text.find("142") != std::string::npos) bPage = true;
			if (N.Kind == EFlowNode::Step && N.Title.find("Fixed it, try her again") != std::string::npos) bFixed = true;
		}
		SIMTEST_CHECK(bPage, "it points to the manual's page for the fault");
		SIMTEST_CHECK(bFixed && Count(F, EFlowNode::Step) == 4, "and says what to do, the board's Fixed it among it");
		SIMTEST_CHECK(Sound(F, Why), "it lays out with the manual and the steps");
		const Flow NoBook = BuildFlow(C, Kd, V);
		SIMTEST_CHECK(Count(NoBook, EFlowNode::Manual) == 0 && NoBook.Nodes.size() + 1 == F.Nodes.size(), "without a page it still says to look in the manual");
		bool bStruck = false;
		for (const FlowNode& N : F.Nodes) bStruck = bStruck || (N.Kind == EFlowNode::Struck && N.Col == 1);
		SIMTEST_CHECK(bStruck, "the suspects each answer struck off are beside it");
	}

	SIMTEST_SECTION("Long cards fold their early answers");
	{
		Card Kd;
		Kd.Symptom = "wont-start";
		// Answer every check the chart could ask with its sound answer (a healthy truck): a long card.
		for (const Check& Ch : C.Checks)
			if (const Answer* Ok = Ch.Ok())
			{
				Given G;
				G.Check = Ch.Id;
				G.Answer = Ok->Id;
				Kd.Give(G);
			}
		const Flow F = BuildFlow(C, Kd, V);
		std::string Why;
		SIMTEST_CHECK(Sound(F, Why), ("a long card lays out (" + Why + ")").c_str());
		SIMTEST_CHECK(F.Rows <= 12, "no taller than the board holds (12 rows)");
	}

	SIMTEST_SECTION("Every symptom on every card stage lays out");
	{
		int Bad = 0, Cards = 0;
		for (const Symptom* S : C.SymptomsFor(V))
		{
			Card Kd;
			Kd.Symptom = S->Id;
			for (int Step = 0; Step < 10; Step++)
			{
				const Flow F = BuildFlow(C, Kd, V);
				std::string Why;
				Cards++;
				if (!Sound(F, Why))
				{
					Bad++;
					std::printf("  %s step %d: %s\n", S->Id.c_str(), Step, Why.c_str());
				}
				const CardView View = Evaluate(C, Kd, V);
				if (View.State != ECardState::Asking || !View.Next) break;
				// The worst answer each time (the last), to walk odd paths.
				Given G;
				G.Check = View.Next->Id;
				G.Answer = View.Next->Answers.back().Id;
				Kd.Give(G);
			}
		}
		std::printf("  %d flow charts laid out\n", Cards);
		SIMTEST_CHECK(Bad == 0 && Cards > 20, "every one is sound");
	}
	SIMTEST_SECTION("The manual's page for a fault");
	{
		const std::string Path = "build/flow_test_pages.json";
		if (FILE* Fp = std::fopen(Path.c_str(), "w"))
		{
			std::fputs(R"({ "name": "Ranger workshop manual", "faults": { "flatBatteries": 2, "past": 9 },
				"pages": [ { "heads": [] }, { "heads": ["Contents"] }, { "heads": ["Electrics", "Flat batteries"] } ] })", Fp);
			std::fclose(Fp);
		}
		const ManualRef M = ManualFor(Path, "flatBatteries");
		SIMTEST_CHECK(M.Page == 2 && M.Book == "Ranger workshop manual" && M.Heading == "Flat batteries", "a fault's page, the book's name and the page's own heading");
		SIMTEST_CHECK(ManualFor(Path, "emptyTank").Page == -1 && ManualFor(Path, "past").Page == -1, "no page for a fault it hasn't, or one past its end");
		SIMTEST_CHECK(ManualFor("Data/Manuals/none/pages.json", "flatBatteries").Page == -1, "no page when there's no book");
		std::remove(Path.c_str());
	}
	return SimTest::Finish("flow_test");
}
