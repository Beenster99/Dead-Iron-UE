// The fault-finding board's state (Docs/Diagnosis.md "The fault-finding board", stage D1): one board, a bay
// drop-down, a card kept per truck, two players each answering a question on the same card, the board's text
// carrying it to a guest unchanged and through a save, "fixed it" filing the casebook, and bad commands
// refused without changing anything. Run from the repository root (ctest does).
#include <cstdio>
#include <string>

#include "Diagnosis/Board.h"
#include "Diagnosis/Chart.h"
#include "Vehicle/VehicleSpec.h"
#include "simtest.h"
#include "charts_load.h"

using namespace DeadIronDiagnosis;

int main()
{
	Charts C;
	std::vector<std::string> Errors;
	SIMTEST_CHECK(LoadCharts("Data/Diagnosis", C, Errors), "the charts load");
	DeadIronSim::VehicleSpec Spec;
	std::string E;
	SIMTEST_CHECK(DeadIronSim::VehicleSpec::LoadFile("Data/Sim/Vehicles/ranger.json", Spec, &E), "the Ranger's spec loads");
	Vehicle V;
	V.Kind = "ranger";
	V.Spec = &Spec;

	SIMTEST_SECTION("One board, a drop-down for the bay");
	Board B;
	SIMTEST_CHECK(B.Bay == 3 && !B.bWhole, "a new board points at the truck bay, one question at a time");
	SIMTEST_CHECK(B.Apply(Command({"bay", "2"}), &C) && B.Bay == 2, "the drop-down picks bay 2");
	SIMTEST_CHECK(!B.Apply(Command({"bay", "5"}), &C, &E) && B.Bay == 2, "there is no bay 5");
	SIMTEST_CHECK(B.Apply(Command({"mode", "whole"}), &C) && B.bWhole, "the whole chart can be shown");
	B.Apply(Command({"mode", "guided"}), &C);

	SIMTEST_SECTION("Two players work a flat-battery card, one question each");
	SIMTEST_CHECK(B.Apply(Command({"symptom", "Ranger_1", "ranger", "flat-batteries"}), &C), "Alice picks 'flat batteries' for the Ranger");
	CardView View = Evaluate(C, B.CardOf("Ranger_1")->K, V);
	SIMTEST_CHECK(View.State == ECardState::Asking && View.Next, "the board asks its first question");
	SIMTEST_CHECK(B.Apply(Command({"answer", "Ranger_1", "starter-damp", "dry", "Alice", "0", "10"}), &C), "Alice: the starter is dry");
	SIMTEST_CHECK(B.Apply(Command({"answer", "Ranger_1", "volts-rest", "low", "Bob", "1", "20"}), &C), "Bob's multimeter: low at rest");
	// The guest's copy, from the host's text.
	Board Guest;
	SIMTEST_CHECK(Guest.Load(B.Save()), "the guest's board loads the host's text");
	SIMTEST_CHECK(Guest.Save() == B.Save(), "both see the same card");
	View = Evaluate(C, Guest.CardOf("Ranger_1")->K, V);
	SIMTEST_CHECK(View.State == ECardState::Found && View.Found && View.Found->Fault == "flatBatteries", "the card finds the flat batteries");
	const Given* G = Guest.CardOf("Ranger_1")->K.AnswerTo("volts-rest");
	SIMTEST_CHECK(G && G->Who == "Bob" && G->bByTest, "who answered what, and that the test wrote it");

	SIMTEST_SECTION("Answers can be changed; a card per truck");
	B.Apply(Command({"answer", "Ranger_1", "volts-rest", "good", "Alice", "0", "30"}), &C);
	SIMTEST_CHECK(Evaluate(C, B.CardOf("Ranger_1")->K, V).State != ECardState::Found, "a changed answer reopens the card");
	B.Apply(Command({"answer", "Ranger_1", "volts-rest", "low", "Bob", "1", "31"}), &C);
	SIMTEST_CHECK(B.Apply(Command({"symptom", "Scout_2", "scout", "tyre-trouble"}), &C) && B.Cards.size() == 2, "another truck gets her own card");
	SIMTEST_CHECK(B.CardOf("Ranger_1")->K.Answers.size() == 2, "the Ranger's card is untouched");

	SIMTEST_SECTION("Fixed it: the casebook, and try her again");
	SIMTEST_CHECK(B.Apply(Command({"fixed", "Ranger_1", "flatBatteries", "Alice", "60"}), &C), "Alice charged them");
	SIMTEST_CHECK(B.Casebook.size() == 1 && B.Casebook[0].Fault == "flatBatteries" && B.Casebook[0].Asked == 2 && B.Casebook[0].ByTest == 1
			&& B.Casebook[0].Who == "Alice, Bob", "the casebook has the solved card, who worked it and how");
	const Card& K = B.CardOf("Ranger_1")->K;
	SIMTEST_CHECK(K.Answers.empty() && K.Round == 1 && K.Fixed.size() == 1, "the card is cleared for trying her again");
	Board Saved;
	SIMTEST_CHECK(Saved.Load(B.Save()) && Saved.Save() == B.Save(), "a save keeps the board, cards and casebook");

	SIMTEST_SECTION("Bad commands change nothing");
	const std::string Before = B.Save();
	SIMTEST_CHECK(!B.Apply(Command({"answer", "Ranger_1", "crank", "purple", "Alice", "0", "1"}), &C, &E), "an answer not on the check");
	SIMTEST_CHECK(!B.Apply(Command({"answer", "Nobody", "crank", "slow", "Alice", "0", "1"}), &C, &E), "a truck with no card");
	SIMTEST_CHECK(!B.Apply(Command({"symptom", "Ranger_1", "ranger", "explodes"}), &C, &E), "a symptom not on the charts");
	SIMTEST_CHECK(!B.Apply("launch\tRanger_1", &C, &E), "an unknown command");
	SIMTEST_CHECK(!B.Load("nonsense"), "text that isn't a board");
	SIMTEST_CHECK(B.Save() == Before, "the board is as it was");
	SIMTEST_CHECK(Command({"answer", "R", "crank", "slow", "Ann\tMarie"}) == "answer\tR\tcrank\tslow\tAnn Marie", "a tab in a name can't split a command");
	return SimTest::Finish("board_test");
}
