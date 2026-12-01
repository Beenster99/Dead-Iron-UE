// Which prompts the box shows, and the words they are shown in (the person, 1 Dec 2026, playing 0.8.0:
// "The tooltips need to be more contextual, they should only show the buttons for the tool in hand. The
// mouse over should have text (at the pointer location) to describe the thing you are looking at").
// Plain C++17, no Unreal, so SimTest holds it (SimTest/Prompts, prompt_test). Docs/Prompts.md.
//
// Every line put in the box says what kind it is (UI/DIPrompts' Add):
//   Work   what the tool in hand, or the empty hands, do to the thing looked at, or what is being done now
//          (the kit, the workshop's and the repair's hands, the hoist's remote, the cab's controls)
//   Place  a hint for where the player stands, not for anything in hand: "{Board}: get in the driving
//          seat" at a truck's door, "{Map}: the CB set and the map" looking at the set
//   Said   what was said back (a step done, a refusal, a CB call, a contract's news)
// Place lines are shown only with empty hands (nothing in hand, nothing carried) and on foot, so a tool in
// hand shows only its own keys. The thing looked at is not in the box at all: its name goes at the
// pointer (UI/DIHUD), "Name" over "about".
#pragma once

#include <string>
#include <vector>

namespace DeadIronPrompts
{
enum class EKind : unsigned char { Work, Place, Said };

struct FPickLine
{
	std::string Text;
	EKind Kind = EKind::Work;
};

struct FPickState
{
	bool bDriving = false;   // in a seat
	bool bHolding = false;   // a tool in hand, or a thing carried or pushed
};

// The most Said lines shown at once (the newest).
constexpr size_t MostSaid = 2;

// The lines to show, in the order given: Work lines; Place lines only on foot with empty hands; the newest
// MostSaid Said lines. If more than Most are left, Place lines go first, then the oldest Work lines.
// Returns the indices of the lines kept.
std::vector<size_t> Pick(const std::vector<FPickLine>& Lines, const FPickState& S, size_t Most);

// The thing looked at, as FDIPrompts::Describe was given it ("Fuel lift pump: draws diesel from the tank"):
// its name and what it is, split at the first ": ". A line with no ": " is all name.
void SplitDescribed(const std::string& Line, std::string& Name, std::string& About);

// A vehicle is "it", never "she" or "her" (the person's rule for the manuals, 1 Dec 2026, now for every
// prompt): she -> it, she's -> it's, herself -> itself, hers -> its own; "her" before a noun is "its"
// ("her bonnet" -> "its bonnet"), as the object it is "it" ("jack her up", "under her:"). A sentence's
// "Her ..." is always "Its ...". Tokens in braces are left alone. Every prompt and pointer label is shown
// through this (PromptText's Parse), so the words in Source/ can stay as they were written.
std::string ItNotHer(const std::string& Line);
} // namespace DeadIronPrompts
