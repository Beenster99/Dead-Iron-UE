// The workshop manuals on the shed's shelf, as the game reads them (Docs/Manuals.md). Plain C++17, no Unreal
// types, so SimTest checks it (SimTest/Manuals).
//
// Each book is made outside the game (Tools/manual: the vehicle's own parts, faults and pictures, laid out
// as a book) and lands in Data/Manuals/<kind>/ as one picture per page (pages/000.jpg ...) and pages.json:
// each page's words (for the search), the headings on it, and its links (a part of the page that turns to
// another page when clicked, as the contents' lines do). Data/Manuals/shelf.json lists the books in the
// order they stand on the shelf. The game shows the pages' pictures; it never lays a page out itself.
#pragma once

#include <map>
#include <string>
#include <vector>

namespace DeadIronManuals
{
// A part of a page that turns to another page: where it is, 0..1 across and down the page, and the page.
struct Link
{
	float X = 0.f, Y = 0.f, W = 0.f, H = 0.f;
	int To = 0;
};

struct Page
{
	std::string Chapter;              // the chapter it is in ("engine"), empty for the front and back
	std::string Text;                 // every word on it, in reading order
	// The headings on it, the first being the one carried over from the pages before (what a search hit
	// on the page's first lines is under).
	std::vector<std::string> Heads;
	std::vector<Link> Links;
};

struct Book
{
	std::string Kind, Name;
	std::vector<Page> Pages;          // page 0 is the cover
	std::map<std::string, int> Anchors;   // "contents", "index", "job-clutch" ... to its page
	// For the fault-finding board: a fault's entry by its Sim/Fix fault id ("flatBatteries"), and the job page
	// by the job's id or any part (slot) it takes off ("clutch", "plug0").
	std::map<std::string, int> Faults, Jobs;

	// Reads Data/Manuals/<kind>/pages.json; false (and Error says why) when it can't.
	bool Load(const std::string& PagesJson, const std::string& InKind, std::string* Error = nullptr);
	int Count() const { return (int)Pages.size(); }
	// A named place's page, or Fallback.
	int PageOf(const std::string& Anchor, int Fallback = 0) const;
	// A fault's page, or a part's (or job's) page; Fallback when the book doesn't have it.
	int FaultPage(const std::string& FaultId, int Fallback = -1) const;
	int JobPage(const std::string& PartOrJob, int Fallback = -1) const;
	// A page's picture's file name: "pages/007.jpg".
	static std::string PictureName(int Page);
};

// ---- search: every page's words, as the book's own search box does ----
struct Hit
{
	int Page = 0;
	std::string Head;                 // the heading it is under
	std::string Before, Match, After; // a few words round it, the match itself as written
	bool bInHead = false;             // the heading itself has the words (these come first)
};
struct Found
{
	std::vector<Hit> Hits;            // one per heading per page, headings that match first, at most Most
	int Total = 0;                    // every match in the book
	int Pages = 0;                    // how many pages have one
};
// Matches ignore case (ASCII) and runs of spaces. Under two letters finds nothing.
Found Search(const Book& B, const std::string& Term, size_t Most = 60);

// ---- the open book ----
// The pages showing for a page: a spread, odd pages on the left and the next even page on the right; the
// cover (0) alone on the right. Single (a narrow screen): just that page. -1: no page on that side.
struct Spread
{
	int Left = -1, Right = -1;
};
Spread SpreadOf(int Page, int Count, bool bSingle = false);
// The page to show after turning forward (Dir > 0) or back from Page; stays put at either end.
int Turn(int Page, int Count, int Dir, bool bSingle = false);
// What the page counter says: "Cover of 191", "Pages 87-88 of 191", "Page 5 of 191".
std::string Where(int Page, int Count, bool bSingle = false);

// ---- the shelf ----
struct ShelfBook
{
	std::string Kind, Name;
	int Pages = 0;
	bool bTrailer = false;
	float Cloth[3] = {0.14f, 0.22f, 0.18f};   // the cover's colour, linear 0..1 (from "#rrggbb", sRGB)
};
// Reads Data/Manuals/shelf.json: the books in shelf order, left to right as you face the shelf.
bool ReadShelf(const std::string& Path, std::vector<ShelfBook>& Out, std::string* Error = nullptr);
// What is printed down a book's spine: the vehicle's name in capitals ("LOCHABER SCOUT").
std::string SpineWords(const std::string& Name);
} // namespace DeadIronManuals
