// The workshop manuals as the game reads them: spreads, turning and the counter on made-up counts, the
// search on a made-up book, then every real book in Data/Manuals and the shelf list.
#include "simtest.h"

#include "Manuals/Manual.h"
#include "Manuals/Removal.h"
#include "Vehicle/SimJson.h"
#include "Workshop/PartsRegister.h"

#include <filesystem>
#include <fstream>
#include <set>
#include <string>

using namespace DeadIronManuals;
namespace fs = std::filesystem;

namespace
{
// A whole word anywhere in the book, any case.
bool HasWord(const Book& B, const std::string& W)
{
	auto Letter = [](char C) { return (C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z'); };
	for (const Page& Pg : B.Pages)
	{
		std::string L(Pg.Text);
		for (char& C : L)
			if (C >= 'A' && C <= 'Z') C = char(C - 'A' + 'a');
		for (size_t K = L.find(W); K != std::string::npos; K = L.find(W, K + 1))
			if ((K == 0 || !Letter(L[K - 1])) && (K + W.size() >= L.size() || !Letter(L[K + W.size()]))) return true;
	}
	return false;
}

void SpreadChecks()
{
	SIMTEST_SECTION("Spreads and turning");
	Spread S = SpreadOf(0, 10);
	SIMTEST_CHECK(S.Left == -1 && S.Right == 0, "the cover stands alone on the right");
	S = SpreadOf(1, 10);
	SIMTEST_CHECK(S.Left == 1 && S.Right == 2, "page 1 opens 1-2");
	S = SpreadOf(2, 10);
	SIMTEST_CHECK(S.Left == 1 && S.Right == 2, "page 2 opens 1-2");
	S = SpreadOf(9, 10);
	SIMTEST_CHECK(S.Left == 9 && S.Right == -1, "the last odd page has nothing on its right");
	S = SpreadOf(99, 10);
	SIMTEST_CHECK(S.Left == 9, "a page past the end shows the last");
	S = SpreadOf(4, 10, true);
	SIMTEST_CHECK(S.Left == -1 && S.Right == 4, "single: just that page");

	SIMTEST_CHECK(Turn(0, 10, 1) == 1, "forward from the cover: 1");
	SIMTEST_CHECK(Turn(1, 10, 1) == 3, "forward from 1-2: 3");
	SIMTEST_CHECK(Turn(2, 10, 1) == 3, "forward from 2 (on 1-2): 3");
	SIMTEST_CHECK(Turn(3, 10, -1) == 2, "back from 3-4: 2 (shows 1-2)");
	SIMTEST_CHECK(Turn(1, 10, -1) == 0, "back from 1-2: the cover");
	SIMTEST_CHECK(Turn(0, 10, -1) == 0, "back from the cover stays");
	SIMTEST_CHECK(Turn(9, 10, 1) == 9, "forward from the last stays");
	SIMTEST_CHECK(Turn(8, 9, 1) == 8, "forward from the last spread stays (even count)");
	SIMTEST_CHECK(Turn(4, 10, 1, true) == 5 && Turn(0, 10, -1, true) == 0, "single turns one page");
	SIMTEST_CHECK(Turn(0, 0, 1) == 0, "an empty book is safe");

	SIMTEST_CHECK(Where(0, 192) == "Cover of 191", "counter on the cover");
	SIMTEST_CHECK(Where(88, 192) == "Pages 87-88 of 191", "counter on a spread");
	SIMTEST_CHECK(Where(5, 192, true) == "Page 5 of 191", "counter, single");
	SIMTEST_CHECK(SpineWords("Lochaber Scout") == "LOCHABER SCOUT", "spine in capitals");
	SIMTEST_CHECK(Book::PictureName(7) == "pages/007.jpg", "picture names");
}

void SearchChecks()
{
	SIMTEST_SECTION("Search");
	Book B;
	B.Pages.resize(4);
	B.Pages[0].Text = "Workshop manual. Clutch and more.";
	B.Pages[1].Text = "Contents Engine Clutch Brakes";
	B.Pages[1].Heads = {"Contents"};
	B.Pages[2].Text = "carried on words about the sump. Changing the clutch The clutch plate wears. Bleeding the brakes Use a clutch-free method.";
	B.Pages[2].Heads = {"Draining the sump", "Changing the clutch", "Bleeding the brakes"};
	B.Pages[3].Text = "Nothing here at all.";

	Found F = Search(B, "CLUTCH");
	SIMTEST_CHECK(F.Total == 5, "every match counted, any case");
	SIMTEST_CHECK(F.Pages == 3, "three pages have one");
	SIMTEST_CHECK(!F.Hits.empty() && F.Hits[0].Head == "Changing the clutch" && F.Hits[0].bInHead, "a heading with the words comes first");
	int OnTwo = 0;
	for (const Hit& H : F.Hits) OnTwo += H.Page == 2;
	SIMTEST_CHECK(OnTwo == 2, "one hit per heading per page");
	bool bCover = false;
	for (const Hit& H : F.Hits) bCover |= H.Page == 0 && H.Head == "Cover";
	SIMTEST_CHECK(bCover, "a hit on the cover is under Cover");
	for (const Hit& H : F.Hits)
		SIMTEST_CHECK(H.Match.size() == 6 && (H.Match == "clutch" || H.Match == "Clutch"), "the match as written");
	F = Search(B, "  the   sump ");
	SIMTEST_CHECK(F.Total == 1 && F.Hits.size() == 1 && F.Hits[0].Head == "Draining the sump", "runs of spaces ignored; first lines are under the carried heading");
	SIMTEST_CHECK(Search(B, "c").Total == 0, "under two letters finds nothing");
	SIMTEST_CHECK(Search(B, "gearbox").Hits.empty(), "nothing found is empty");
	SIMTEST_CHECK(Search(B, "clutch", 1).Hits.size() == 1, "at most Most hits");
}

// Each job page's "Remove first" list is the game's own: every step the teardown rules ask for is there (and
// nothing else), in an order that really frees the part; and its picture rings every one of its fixings.
void RemovalLists(const std::string& Kind)
{
	DeadIronWorkshop::Register R;
	std::string Err;
	if (!SIMTEST_CHECK(R.LoadFile("Data/Vehicles/" + Kind + "/vehicle.json", &Err), ("the vehicle's parts read: " + Kind).c_str())) return;
	DeadIronSim::Json J;
	if (!DeadIronSim::Json::ParseFile("Data/Manuals/" + Kind + "/pages.json", J, &Err)) return;
	const DeadIronSim::Json* L = J.Get("removeFirst");
	if (!SIMTEST_CHECK(L && L->IsObject() && (!L->O.empty() || Kind == "sixty"), ("its job pages say what comes off first: " + Kind).c_str())) return;
	int Bad = 0, BadPins = 0;
	for (const auto& KV : L->O)
	{
		const std::string Part = KV.second.Str("part");
		std::set<std::string> Own;
		if (const DeadIronSim::Json* Ps = KV.second.Get("parts"))
			for (const DeadIronSim::Json& X : Ps->A) Own.insert(X.S);
		std::vector<Step> Book;
		std::multiset<std::string> Said;
		if (const DeadIronSim::Json* S = KV.second.Get("steps"))
			for (const DeadIronSim::Json& X : S->A)
			{
				Step St;
				if (Step::Parse(X.S, St)) Book.push_back(St);
				Said.insert(X.S);
			}
		std::string Why;
		const std::vector<Step> Game = RemoveFirst(R, Part, &Why);
		std::multiset<std::string> Wants;
		for (const Step& S : Game)
			if (!(S.Kind == Step::EKind::Off && Own.count(S.Id))) Wants.insert(S.Text());
		const bool bSame = Why.empty() && Said == Wants;
		const bool bFrees = FreesIt(R, Part, Book, &Why);
		if (!bSame || !bFrees)
		{
			if (++Bad <= 3) std::printf("       %s job %s: %s\n", Kind.c_str(), KV.first.c_str(), !bSame ? "its list isn't the game's (Tools/manual/build_all.sh)" : Why.c_str());
		}
		// Its picture rings every bolt or screw of the part (vehicle.json "bolts").
		const DeadIronWorkshop::Place* P = R.Find(Part);
		const std::string Fix = KV.second.Str("fixing");
		if (P && (Fix == "bolts" || Fix == "screws") && int(KV.second.Num("pins")) != int(P->Bolts.size()))
			if (++BadPins <= 3) std::printf("       %s job %s: %d fixings ringed, the part has %d\n", Kind.c_str(), KV.first.c_str(), int(KV.second.Num("pins")), int(P->Bolts.size()));
	}
	SIMTEST_CHECK(Bad == 0, ("every job's Remove first list is the game's own order: " + Kind).c_str());
	SIMTEST_CHECK(BadPins == 0, ("every job's picture rings all of its part's fixings: " + Kind).c_str());
}

void RealBooks()
{
	SIMTEST_SECTION("Data/Manuals");
	std::vector<ShelfBook> Shelf;
	std::string Err;
	const bool bShelf = ReadShelf("Data/Manuals/shelf.json", Shelf, &Err);
	if (!bShelf) std::printf("       %s\n", Err.c_str());
	SIMTEST_CHECK(bShelf, "shelf.json reads");
	// (The shelf is 80 cm between its book ends: 15 books 5 cm apart. Tools/manual/check_manuals.py checks a
	// book stands for each; the new-vehicle kit re-spaces them, Docs/NewVehicles.md.)
	SIMTEST_CHECK(Shelf.size() >= 1 && Shelf.size() <= 15, "between one and fifteen books (the shelf holds fifteen)");
	std::set<std::string> Kinds;
	bool bTrailers = false, bOrder = true;
	for (const ShelfBook& S : Shelf)
	{
		SIMTEST_CHECK(Kinds.insert(S.Kind).second, ("each kind once: " + S.Kind).c_str());
		SIMTEST_CHECK(fs::exists("Data/Vehicles/" + S.Kind), ("a vehicle of that kind: " + S.Kind).c_str());
		if (S.bTrailer) bTrailers = true;
		else if (bTrailers) bOrder = false;
		Book B;
		const bool bLoad = B.Load("Data/Manuals/" + S.Kind + "/pages.json", S.Kind, &Err);
		if (!bLoad) std::printf("       %s\n", Err.c_str());
		SIMTEST_CHECK(bLoad, ("the book reads: " + S.Kind).c_str());
		if (!bLoad) continue;
		SIMTEST_CHECK(B.Count() == S.Pages, ("the shelf has its page count: " + S.Kind).c_str());
		SIMTEST_CHECK(B.Count() >= 8, ("a real book (8 pages or more): " + S.Kind).c_str());
		bool bPics = true, bWords = true;
		size_t Links = 0;
		for (int I = 0; I < B.Count(); ++I)
		{
			const fs::path P = "Data/Manuals/" + S.Kind + "/" + Book::PictureName(I);
			if (!fs::exists(P) || fs::file_size(P) < 2000) bPics = false;
			if (I > 0 && B.Pages[size_t(I)].Text.empty()) bWords = false;
			for (const Link& K : B.Pages[size_t(I)].Links)
			{
				++Links;
				SIMTEST_CHECK(K.X >= 0 && K.Y >= 0 && K.X + K.W <= 1.01f && K.Y + K.H <= 1.01f, "a link sits on its page");
			}
		}
		SIMTEST_CHECK(bPics, ("every page has its picture: " + S.Kind).c_str());
		SIMTEST_CHECK(bWords, ("every page past the cover has words: " + S.Kind).c_str());
		SIMTEST_CHECK(Links > 0, ("the contents link to their pages: " + S.Kind).c_str());
		SIMTEST_CHECK(B.PageOf("contents", -1) > 0, ("it has a contents page: " + S.Kind).c_str());
		SIMTEST_CHECK(B.PageOf("index", -1) > 0, ("it has an index: " + S.Kind).c_str());
		// (The fault-finding board opens a book at a fault's or a part's page.)
		bool bFaultsIn = true;
		for (const auto& KV : B.Faults) bFaultsIn &= KV.second > 0 && B.FaultPage(KV.first) == KV.second;
		SIMTEST_CHECK(bFaultsIn, ("its faults' pages are in the book: " + S.Kind).c_str());
		if (!S.bTrailer) SIMTEST_CHECK(!B.Faults.empty() && !B.Jobs.empty(), ("it lists its faults' and jobs' pages: " + S.Kind).c_str());
		SIMTEST_CHECK(!HasWord(B, "her") && !HasWord(B, "she") && !HasWord(B, "hers"), ("the vehicle is it, never she or her: " + S.Kind).c_str());
		SIMTEST_CHECK(Search(B, "£").Total == 0, ("no prices: " + S.Kind).c_str());
		RemovalLists(S.Kind);
	}
	SIMTEST_CHECK(bOrder, "trailers stand after the driven vehicles");
}
} // namespace

int main()
{
	SpreadChecks();
	SearchChecks();
	RealBooks();
	return SimTest::Finish("manual_test");
}
