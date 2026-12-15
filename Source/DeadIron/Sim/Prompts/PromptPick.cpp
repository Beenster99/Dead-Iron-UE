#include "Prompts/PromptPick.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <set>

namespace DeadIronPrompts
{
std::vector<size_t> Pick(const std::vector<FPickLine>& Lines, const FPickState& S, size_t Most)
{
	// (And while the hands have something to do with what is looked at, only a place hint that is itself a
	// key to press here, "{Board}: get in the driving seat": the person, 0.11.0, saw "The driver's door is on
	// its left..." under a headlamp's line.)
	bool bWork = false;
	for (const FPickLine& L : Lines) bWork |= L.Kind == EKind::Work;
	const bool bPlaces = !S.bDriving && !S.bHolding;
	// The newest Said lines (the last given).
	std::vector<size_t> Said;
	for (size_t i = Lines.size(); i-- > 0;)
		if (Lines[i].Kind == EKind::Said && Said.size() < MostSaid) Said.push_back(i);
	std::vector<size_t> Kept;
	for (size_t i = 0; i < Lines.size(); ++i)
	{
		const EKind K = Lines[i].Kind;
		const bool bPlaceOk = bPlaces && (!bWork || Lines[i].Text.rfind("{Board}:", 0) == 0);
		if (K == EKind::Work || (K == EKind::Place && bPlaceOk) || (K == EKind::Said && std::find(Said.begin(), Said.end(), i) != Said.end()))
			Kept.push_back(i);
	}
	// Too many: the place hints first, then the oldest of what the hands say (what was said back stays).
	for (EKind Drop : {EKind::Place, EKind::Work})
		for (size_t j = 0; j < Kept.size() && Kept.size() > Most;)
		{
			if (Lines[Kept[j]].Kind == Drop) Kept.erase(Kept.begin() + std::ptrdiff_t(j));
			else ++j;
		}
	while (Kept.size() > Most) Kept.erase(Kept.begin());
	return Kept;
}

void SplitDescribed(const std::string& Line, std::string& Name, std::string& About)
{
	const size_t At = Line.find(": ");
	if (At == std::string::npos)
	{
		Name = Line;
		About.clear();
		return;
	}
	Name = Line.substr(0, At);
	About = Line.substr(At + 2);
	while (!About.empty() && About.front() == ' ') About.erase(About.begin());
}

namespace
{
bool IsWordChar(char C) { return std::isalpha((unsigned char)C) || C == '\''; }

std::string Lower(std::string S)
{
	for (char& C : S) C = char(std::tolower((unsigned char)C));
	return S;
}

// Words after "her" that make it the object ("tow her back", "let her cool"), as the manuals' pass has them
// (Tools/manual/make_preview.py), and a few the prompts add.
const std::set<std::string>& ObjectNext()
{
	static const std::set<std::string> W = {"in", "into", "and", "or", "but", "over", "after", "where", "up", "once", "a", "an", "till",
		"until", "ticking", "at", "from", "back", "to", "home", "sit", "cool", "cold", "going", "gently", "too", "plenty", "on", "as", "for",
		"running", "stopped", "takes", "lit", "dry", "off", "out", "down", "with", "through", "round", "by", "again", "when", "while", "so",
		"then", "the", "hard", "still", "fast", "slowly", "now", "first", "before", "warm", "run", "gets", "is", "has", "was", "will", "would",
		"can", "could", "should", "might", "be", "stand", "stands", "rest", "rests", "against", "along", "straight",
		"steady", "there", "here", "about", "across", "onto", "behind", "ahead", "if", "unless"};
	return W;
}

// Words that are either: "tow her back to the shed" but "her back bumper", "start her first" but "her first
// tick", "keep her running at" but "her running gear". The word after them decides: one of these, or none,
// and "her" is the object.
const std::set<std::string>& EitherWay()
{
	static const std::set<std::string> W = {"back", "first", "running"};
	return W;
}
const std::set<std::string>& ObjectAfterEither()
{
	static const std::set<std::string> W = {"to", "into", "home", "in", "on", "up", "down", "out", "off", "and", "or", "at", "from", "onto",
		"again", "the", "a", "an", "for", "with", "until", "till", "when", "while", "now", "so", "then"};
	return W;
}

// The word starting at or after From (past spaces only), lower case; "" if punctuation or the end comes first.
std::string WordAfter(const std::string& Line, size_t From, size_t& End)
{
	size_t N = From;
	while (N < Line.size() && Line[N] == ' ') ++N;
	End = N;
	if (N == From) return std::string();
	while (End < Line.size() && IsWordChar(Line[End])) ++End;
	return Lower(Line.substr(N, End - N));
}
} // namespace

std::string ItNotHer(const std::string& Line)
{
	std::string Out;
	Out.reserve(Line.size() + 8);
	size_t i = 0;
	while (i < Line.size())
	{
		// A help link's topic id, [[fix-at-her]] or [[fix-at-her|words]], is a name: as written (its words are
		// words).
		if (Line[i] == '[' && i + 1 < Line.size() && Line[i + 1] == '[')
		{
			size_t End = i + 2;
			while (End < Line.size() && Line[End] != ']' && Line[End] != '|') ++End;
			Out.append(Line, i, End - i);
			i = End;
			continue;
		}
		// A token, {Work}, as written.
		if (Line[i] == '{')
		{
			const size_t End = Line.find('}', i);
			if (End != std::string::npos)
			{
				Out.append(Line, i, End - i + 1);
				i = End + 1;
				continue;
			}
		}
		if (!IsWordChar(Line[i]) || (i > 0 && IsWordChar(Line[i - 1])))
		{
			Out += Line[i++];
			continue;
		}
		size_t E = i;
		while (E < Line.size() && IsWordChar(Line[E])) ++E;
		const std::string Word = Line.substr(i, E - i);
		const std::string Low = Lower(Word);
		const bool bCap = std::isupper((unsigned char)Word[0]) != 0;
		std::string R;
		if (Low == "she's") R = "it's";
		else if (Low == "she") R = "it";
		else if (Low == "herself") R = "itself";
		else if (Low == "hers") R = "its own";
		else if (Low == "her")
		{
			// The next word, if a space (and only that) comes before it.
			size_t NE = E;
			const std::string Next = WordAfter(Line, E, NE);
			if (bCap) R = "its";
			else if (Next.empty()) R = "it";
			else if (EitherWay().count(Next))
			{
				size_t AE = NE;
				const std::string After = WordAfter(Line, NE, AE);
				R = After.empty() || ObjectAfterEither().count(After) ? "it" : "its";
			}
			else if (ObjectNext().count(Next)) R = "it";
			else R = "its";
		}
		if (R.empty())
		{
			Out += Word;
		}
		else
		{
			if (bCap) R[0] = char(std::toupper((unsigned char)R[0]));
			// (A heading in capitals stays in capitals: "WHAT DOES SHE DO?" -> "WHAT DOES IT DO?".)
			bool bShout = Word.size() > 1;
			for (char Ch : Word) bShout = bShout && !std::islower((unsigned char)Ch);
			if (bShout)
				for (char& Ch : R) Ch = char(std::toupper((unsigned char)Ch));
			Out += R;
		}
		i = E;
	}
	return Out;
}
} // namespace DeadIronPrompts
