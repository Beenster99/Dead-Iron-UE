// The help as the game reads it: the parser on made-up text, then every real topic file.
#include "simtest.h"

#include "Help/Help.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

using namespace DeadIronHelp;

namespace
{
std::string ReadFile(const std::filesystem::path& P)
{
	std::ifstream F(P, std::ios::binary);
	std::stringstream S;
	S << F.rdbuf();
	return S.str();
}

bool Has(const std::vector<Hit>& Hits, const char* Id, size_t Within = 100)
{
	for (size_t I = 0; I < Hits.size() && I < Within; ++I)
		if (Hits[I].T->Id == Id) return true;
	return false;
}

void ParserChecks()
{
	SIMTEST_SECTION("Parser");
	const char* Text =
		"---\n"
		"id: test-topic\n"
		"title: A test & more\n"
		"section: Testing\n"
		"order: 7\n"
		"keys: H, U / Y, Left mouse\n"
		"keywords: winch, cable\n"
		"---\n"
		"First **bold** words with `E` and [[other]] and [[other|its words]].\n"
		"Still the first paragraph.\n"
		"\n"
		"## A heading\n"
		"- a bullet\n"
		"  carried on\n"
		"- another\n"
		"1. step one\n"
		"2. step two\n"
		"\n"
		"| Key | What |\n"
		"|---|---|\n"
		"| **H** | take <it> |\n"
		"\n"
		"> a tip\n"
		"![some-shot] A caption\n";
	ParseResult R = ParseTopic(Text, "Topics/test-topic.md");
	SIMTEST_CHECK(R.bOk, "a good topic parses");
	const Topic& T = R.T;
	SIMTEST_CHECK(T.Id == "test-topic" && T.Section == "Testing" && T.Order == 7, "front matter");
	SIMTEST_CHECK(T.Keys.size() == 3 && T.Keys[1] == "U / Y", "keys list");
	SIMTEST_CHECK(T.Blocks.size() == 9, "nine blocks: para, heading, 2 bullets, 2 steps, table, tip, picture");
	if (T.Blocks.size() == 9)
	{
		SIMTEST_CHECK(T.Blocks[0].Kind == EBlock::Paragraph && T.Blocks[0].Plain.find("Still the first") != std::string::npos, "paragraph lines join");
		SIMTEST_CHECK(T.Blocks[0].Rich.find("<b>bold</>") != std::string::npos, "bold to rich text");
		SIMTEST_CHECK(T.Blocks[0].Rich.find("<key>E</>") != std::string::npos, "a key to rich text");
		SIMTEST_CHECK(T.Blocks[0].Rich.find("<a id=\"topic\" href=\"other\">its words</>") != std::string::npos, "a link with words");
		SIMTEST_CHECK(T.Blocks[1].Kind == EBlock::Heading && T.Blocks[1].Plain == "A heading", "heading");
		SIMTEST_CHECK(T.Blocks[2].Kind == EBlock::Bullet && T.Blocks[2].Plain == "a bullet carried on", "an indented line carries a bullet on");
		SIMTEST_CHECK(T.Blocks[4].Kind == EBlock::Bullet && T.Blocks[4].Number == "1." && T.Blocks[5].Number == "2.", "numbered steps");
		SIMTEST_CHECK(T.Blocks[6].Kind == EBlock::Table && T.Blocks[6].Rows.size() == 2, "table: header and one row, rule skipped");
		if (T.Blocks[6].Rows.size() == 2) SIMTEST_CHECK(T.Blocks[6].Rows[1][1] == "take &lt;it&gt;", "markup characters escaped");
		SIMTEST_CHECK(T.Blocks[7].Kind == EBlock::Tip, "tip");
		SIMTEST_CHECK(T.Blocks[8].Kind == EBlock::Picture && T.Blocks[8].Shot == "some-shot" && T.Blocks[8].Plain == "A caption", "picture");
	}
	SIMTEST_CHECK(T.Links.size() == 2 && T.Links[0] == "other", "links found");
	SIMTEST_CHECK(T.Shots.size() == 1, "shots found");
	SIMTEST_CHECK(T.Summary.rfind("First bold words with E and other", 0) == 0, "summary is the first paragraph, plain");

	SIMTEST_CHECK(!ParseTopic("no front matter", "x.md").bOk, "no --- block fails");
	SIMTEST_CHECK(!ParseTopic("---\nid: a\ntitle: A\nsection: S\n", "a.md").bOk, "unclosed --- fails");
	SIMTEST_CHECK(!ParseTopic("---\nid: b\ntitle: B\nsection: S\n---\n", "a.md").bOk, "id must match the file");
	SIMTEST_CHECK(!ParseTopic("---\nid: a\ntitle: A\nsection: S\ncolour: red\n---\n", "a.md").bOk, "unknown field fails");
	SIMTEST_CHECK(!ParseTopic("---\nid: A_B\ntitle: A\nsection: S\n---\n", "A_B.md").bOk, "bad id fails");
	SIMTEST_CHECK(!ParseTopic("---\nid: a\ntitle: A\n---\n", "a.md").bOk, "no section fails");

	SIMTEST_CHECK(Stem("winches") == "winch" && Stem("winching") == "winch" && Stem("bolts") == "bolt" && Stem("batteries") == "battery", "stemming");
	const std::vector<std::string> K = KeyNames("Left mouse, U / Y, ]");
	SIMTEST_CHECK(K.size() == 4 && K[0] == "leftmouse" && K[1] == "u" && K[2] == "y" && K[3] == "]", "key names");

	// A small library: links resolve to titles; a bad link is a problem.
	Library L;
	L.Add(ParseTopic("---\nid: one\ntitle: The One\nsection: B\n---\nSee [[two]].\n", "one.md").T);
	L.Add(ParseTopic("---\nid: two\ntitle: Second\nsection: A\nkeys: H\n---\nAbout winching and [[nope]].\n", "two.md").T);
	SIMTEST_CHECK(!L.Add(ParseTopic("---\nid: two\ntitle: Again\nsection: A\n---\n", "two.md").T), "a taken id is refused");
	L.Finish({"A", "B"});
	SIMTEST_CHECK(L.Find("one")->Blocks[0].Rich.find(">Second</>") != std::string::npos, "a link's words are its topic's title");
	SIMTEST_CHECK(L.Problems().size() == 2, "the taken id and the broken link are problems");
	SIMTEST_CHECK(L.Contents().size() == 2 && L.Contents()[0].Name == "A", "contents in the given order");
	SIMTEST_CHECK(Has(L.Search("winch"), "two"), "search finds a stemmed word");
	SIMTEST_CHECK(Has(L.Search("winc"), "two"), "search finds a half-typed word");
	SIMTEST_CHECK(Has(L.Search("h"), "two") && !Has(L.Search("h"), "one"), "a single letter finds a key only");
	SIMTEST_CHECK(L.Search("winch zebra").empty(), "every word must be found");
}

void RealTopics()
{
	SIMTEST_SECTION("Data/Help/Topics");
	Library L;
	int Files = 0;
	for (const auto& E : std::filesystem::directory_iterator("Data/Help/Topics"))
	{
		if (E.path().extension() != ".md") continue;
		++Files;
		ParseResult R = ParseTopic(ReadFile(E.path()), E.path().filename().string());
		if (!R.bOk) std::printf("       %s\n", R.Error.c_str());
		SIMTEST_CHECK(R.bOk, ("parses: " + E.path().filename().string()).c_str());
		if (R.bOk) L.Add(std::move(R.T));
	}
	std::vector<std::string> Order;
	{
		std::ifstream F("Data/Help/sections.txt");
		std::string Line;
		while (std::getline(F, Line))
		{
			while (!Line.empty() && (Line.back() == '\r' || Line.back() == ' ')) Line.pop_back();
			if (!Line.empty() && Line[0] != '#') Order.push_back(Line);
		}
	}
	L.Finish(Order);
	for (const std::string& P : L.Problems()) std::printf("       %s\n", P.c_str());
	SIMTEST_CHECK(Files >= 10, "at least ten topics");
	SIMTEST_CHECK(L.Problems().empty(), "no broken links or taken ids");
	SIMTEST_CHECK(L.Find("welcome") != nullptr, "the first page, welcome, is there");
	SIMTEST_CHECK(L.Find("driving") != nullptr, "driving is there (F1 in a seat opens it)");
	SIMTEST_CHECK(!L.Contents().empty() && L.Contents()[0].Name == "Getting started", "contents start with Getting started");
	for (const Topic& T : L.Topics())
		SIMTEST_CHECK(!T.Summary.empty(), ("has a first paragraph: " + T.Id).c_str());

	// What a player would type. ("winch" may give the hand winch first: two topics are winches.)
	struct Q { const char* Query; const char* Id; size_t Within; };
	const Q Qs[] = {
		{"winch", "winch", 2}, {"hand winch", "hand-winch", 1}, {"how do I start the truck", "driving", 3}, {"bleed screw", "wont-start", 3},
		{"flat battery", "wont-start", 2}, {"paint", "blast-and-paint", 1}, {"host", "coop", 2},
		{"crane", "engine-crane", 1}, {"plank", "recovery-kit", 1}, {"rain", "weather", 1}, {"pack", "hot-bar", 2},
		{"bog", "ground", 3}, {"sandbl", "blast-and-paint", 1}, {"F1", "welcome", 1},
	};
	for (const Q& X : Qs)
	{
		const std::vector<Hit> Hits = L.Search(X.Query);
		const bool bOk = Has(Hits, X.Id, X.Within);
		if (!bOk) std::printf("       \"%s\" gave %s first\n", X.Query, Hits.empty() ? "nothing" : Hits[0].T->Id.c_str());
		SIMTEST_CHECK(bOk, (std::string("search \"") + X.Query + "\" finds " + X.Id).c_str());
	}
}
} // namespace

int main()
{
	ParserChecks();
	RealTopics();
	return SimTest::Finish("help_test");
}
