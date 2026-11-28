// The in-game help (F1): its topics, contents page and search, in plain C++17 with no Unreal types, so
// SimTest reads every real topic file exactly as the game does. The Unreal side (Source/DeadIron/Help)
// loads the files, draws the screen and shows the pictures. Docs/Help.md has the file format and the
// convention every area follows.
//
// A topic is one text file, Data/Help/Topics/<id>.md:
//
//   ---
//   id: winch
//   title: The winch and hook
//   section: Recovery
//   order: 10
//   keys: H, U, Y, 1, Mouse wheel
//   keywords: cable, tow, stuck, bogged
//   covers: Docs/Recovery.md
//   ---
//   Paragraphs, "## Headings", "- bullets", "| tables |", "> tips",
//   "![shot-id] A caption" for a picture, **bold**, `a key`, and [[other-topic]] or
//   [[other-topic|its words]] for a link.
#pragma once

#include <map>
#include <string>
#include <vector>

namespace DeadIronHelp
{
enum class EBlock
{
	Heading,    // "## ..."
	Paragraph,
	Bullet,     // "- ..." or "1. ..." (then Number is "1.")
	Table,      // "| a | b |" rows; the first row is the header
	Picture,    // "![shot-id] caption"
	Tip,        // "> ..."
};

struct Block
{
	EBlock Kind = EBlock::Paragraph;
	// Rich text for Unreal's SRichTextBlock: <b>bold</>, <key>a key</>, <a id="topic" href="id">words</>,
	// with &amp; &lt; &gt; &quot; escaped. For a picture: its caption.
	std::string Rich;
	std::string Plain;                              // the same words with no markup (search, snippets)
	std::vector<std::vector<std::string>> Rows;     // a table's cells, rich text
	std::string Shot;                               // a picture's shot id
	std::string Number;                             // a numbered step's number ("1."); empty for a bullet
};

struct Topic
{
	std::string Id, Title, Section, File;
	int Order = 100;
	std::vector<std::string> Keys, Keywords, Covers;
	std::vector<Block> Blocks;
	std::vector<std::string> Links;   // topic ids this one links to
	std::vector<std::string> Shots;   // shot ids of its pictures, in order
	std::string Summary;              // its first paragraph, plain
};

struct ParseResult
{
	bool bOk = false;
	std::string Error;
	Topic T;
};

// One topic file's text. FileName is only used in errors and to check the id matches the file.
ParseResult ParseTopic(const std::string& Text, const std::string& FileName);

// Inline markup to rich text (and the links found). Used by ParseTopic; public for the tests.
std::string ToRich(const std::string& Inline, std::vector<std::string>* LinksOut);
std::string ToPlain(const std::string& Inline);

// Lower case, letters and digits only, light stemming ("winches" and "winching" find "winch").
std::vector<std::string> Words(const std::string& Text);
std::string Stem(const std::string& LowerWord);

struct ContentsSection
{
	std::string Name;
	std::vector<const Topic*> Topics;   // by order, then title
};

struct Hit
{
	const Topic* T = nullptr;
	int Score = 0;
	std::string Snippet;   // a line of the topic with the words in it, plain
};

class Library
{
public:
	// Adds a parsed topic. False (and a problem noted) if its id is taken.
	bool Add(Topic T);
	// After every topic is in: links' words become their topics' titles, the search index is built.
	// SectionOrder lists the contents' sections first to last (Data/Help/sections.txt); others follow
	// in name order.
	void Finish(const std::vector<std::string>& SectionOrder);

	const Topic* Find(const std::string& Id) const;
	const std::vector<Topic>& Topics() const { return All; }
	const std::vector<ContentsSection>& Contents() const { return Sections; }

	// Every word of the query must be found in a topic (the last may be the start of a word, as it is
	// typed). Best first; titles, keys and keywords count most.
	std::vector<Hit> Search(const std::string& Query, size_t Max = 20) const;

	// Broken links, taken ids, topics that failed to parse (noted by the loader with Note).
	const std::vector<std::string>& Problems() const { return Issues; }
	void Note(const std::string& Problem) { Issues.push_back(Problem); }

private:
	struct Index
	{
		std::map<std::string, int> Title, Strong, Heading, Body;   // word -> count
	};
	std::vector<Topic> All;
	std::vector<Index> Indexes;
	std::vector<ContentsSection> Sections;
	std::vector<std::string> Issues;
	bool bFinished = false;
};

// Names of keys as topics write them, for the check that every key the game reads has a topic:
// "Left mouse" -> "leftmouse", "U / Y" -> {"u", "y"}.
std::vector<std::string> KeyNames(const std::string& KeysField);
} // namespace DeadIronHelp
