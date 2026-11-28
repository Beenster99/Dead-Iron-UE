#include "Help/Help.h"

#include <algorithm>
#include <cctype>
#include <set>

namespace DeadIronHelp
{
namespace
{
std::string Trim(const std::string& S)
{
	size_t A = 0, B = S.size();
	while (A < B && std::isspace(static_cast<unsigned char>(S[A]))) ++A;
	while (B > A && std::isspace(static_cast<unsigned char>(S[B - 1]))) --B;
	return S.substr(A, B - A);
}

bool StartsWith(const std::string& S, const char* P)
{
	const std::string Pre(P);
	return S.size() >= Pre.size() && S.compare(0, Pre.size(), Pre) == 0;
}

std::vector<std::string> SplitList(const std::string& S)
{
	std::vector<std::string> Out;
	std::string Cur;
	for (char C : S)
	{
		if (C == ',')
		{
			const std::string T = Trim(Cur);
			if (!T.empty()) Out.push_back(T);
			Cur.clear();
		}
		else Cur += C;
	}
	const std::string T = Trim(Cur);
	if (!T.empty()) Out.push_back(T);
	return Out;
}

std::vector<std::string> SplitLines(const std::string& Text)
{
	std::vector<std::string> Lines;
	std::string Cur;
	for (char C : Text)
	{
		if (C == '\n')
		{
			Lines.push_back(Cur);
			Cur.clear();
		}
		else if (C != '\r') Cur += C;
	}
	Lines.push_back(Cur);
	return Lines;
}

void Escape(std::string& Out, char C)
{
	switch (C)
	{
	case '&': Out += "&amp;"; break;
	case '<': Out += "&lt;"; break;
	case '>': Out += "&gt;"; break;
	case '"': Out += "&quot;"; break;
	default: Out += C; break;
	}
}

std::string EscapeAll(const std::string& S)
{
	std::string Out;
	for (char C : S) Escape(Out, C);
	return Out;
}

bool ValidId(const std::string& Id)
{
	if (Id.empty()) return false;
	for (char C : Id)
		if (!(std::islower(static_cast<unsigned char>(C)) || std::isdigit(static_cast<unsigned char>(C)) || C == '-')) return false;
	return true;
}

std::string BaseName(const std::string& Path)
{
	size_t Slash = Path.find_last_of("/\\");
	std::string B = Slash == std::string::npos ? Path : Path.substr(Slash + 1);
	if (B.size() > 3 && B.compare(B.size() - 3, 3, ".md") == 0) B.resize(B.size() - 3);
	return B;
}

// Placeholder for a link's words until Finish knows the target's title.
const char* TitleMark = "\x01";

const std::set<std::string>& StopWords()
{
	static const std::set<std::string> S = {"a", "an", "the", "to", "of", "and", "or", "in", "on", "at", "is", "it",
		"i", "my", "me", "do", "does", "how", "what", "where", "when", "why", "can", "with", "for", "you", "your", "her"};
	return S;
}
} // namespace

std::string Stem(const std::string& W)
{
	auto Ends = [&W](const char* Suf) {
		const std::string S(Suf);
		return W.size() > S.size() && W.compare(W.size() - S.size(), S.size(), S) == 0;
	};
	if (W.size() > 5 && Ends("ing")) return W.substr(0, W.size() - 3);
	if (W.size() > 4 && Ends("ies")) return W.substr(0, W.size() - 3) + "y";
	if (W.size() > 4 && (Ends("ches") || Ends("shes") || Ends("xes") || Ends("sses"))) return W.substr(0, W.size() - 2);
	if (W.size() > 4 && Ends("ed") && !Ends("eed")) return W.substr(0, W.size() - 2);
	if (W.size() > 3 && Ends("s") && !Ends("ss") && !Ends("us")) return W.substr(0, W.size() - 1);
	return W;
}

std::vector<std::string> Words(const std::string& Text)
{
	std::vector<std::string> Out;
	std::string Cur;
	auto Flush = [&]() {
		if (!Cur.empty()) Out.push_back(Stem(Cur));
		Cur.clear();
	};
	for (char C : Text)
	{
		const unsigned char U = static_cast<unsigned char>(C);
		if (std::isalnum(U)) Cur += static_cast<char>(std::tolower(U));
		else if (C == '\'' ) continue;   // "won't" -> "wont"
		else Flush();
	}
	Flush();
	return Out;
}

std::string ToRich(const std::string& In, std::vector<std::string>* LinksOut)
{
	std::string Out;
	size_t I = 0;
	bool bBold = false;
	while (I < In.size())
	{
		if (In.compare(I, 2, "**") == 0)
		{
			Out += bBold ? "</>" : "<b>";
			bBold = !bBold;
			I += 2;
			continue;
		}
		if (In[I] == '`')
		{
			const size_t End = In.find('`', I + 1);
			if (End != std::string::npos)
			{
				if (bBold) Out += "</>";
				Out += "<key>" + EscapeAll(In.substr(I + 1, End - I - 1)) + "</>";
				if (bBold) Out += "<b>";
				I = End + 1;
				continue;
			}
		}
		if (In.compare(I, 2, "[[") == 0)
		{
			const size_t End = In.find("]]", I + 2);
			if (End != std::string::npos)
			{
				const std::string Inside = In.substr(I + 2, End - I - 2);
				const size_t Bar = Inside.find('|');
				const std::string Id = Trim(Bar == std::string::npos ? Inside : Inside.substr(0, Bar));
				const std::string Words_ = Bar == std::string::npos ? std::string() : Trim(Inside.substr(Bar + 1));
				if (LinksOut) LinksOut->push_back(Id);
				if (bBold) Out += "</>";
				Out += "<a id=\"topic\" href=\"" + EscapeAll(Id) + "\">" + (Words_.empty() ? TitleMark + Id + TitleMark : EscapeAll(Words_)) + "</>";
				if (bBold) Out += "<b>";
				I = End + 2;
				continue;
			}
		}
		Escape(Out, In[I]);
		++I;
	}
	if (bBold) Out += "</>";
	return Out;
}

std::string ToPlain(const std::string& In)
{
	std::string Out;
	size_t I = 0;
	while (I < In.size())
	{
		if (In.compare(I, 2, "**") == 0) { I += 2; continue; }
		if (In[I] == '`') { ++I; continue; }
		if (In.compare(I, 2, "[[") == 0)
		{
			const size_t End = In.find("]]", I + 2);
			if (End != std::string::npos)
			{
				const std::string Inside = In.substr(I + 2, End - I - 2);
				const size_t Bar = Inside.find('|');
				Out += Trim(Bar == std::string::npos ? Inside : Inside.substr(Bar + 1));
				I = End + 2;
				continue;
			}
		}
		Out += In[I++];
	}
	return Out;
}

ParseResult ParseTopic(const std::string& Text, const std::string& FileName)
{
	ParseResult R;
	Topic& T = R.T;
	T.File = FileName;
	const std::vector<std::string> Lines = SplitLines(Text);
	size_t L = 0;
	while (L < Lines.size() && Trim(Lines[L]).empty()) ++L;
	if (L >= Lines.size() || Trim(Lines[L]) != "---")
	{
		R.Error = FileName + ": must start with a --- block (id, title, section)";
		return R;
	}
	++L;
	bool bClosed = false;
	for (; L < Lines.size(); ++L)
	{
		const std::string Line = Trim(Lines[L]);
		if (Line == "---")
		{
			bClosed = true;
			++L;
			break;
		}
		if (Line.empty() || Line[0] == '#') continue;
		const size_t Colon = Line.find(':');
		if (Colon == std::string::npos)
		{
			R.Error = FileName + ": \"" + Line + "\" in the --- block has no colon";
			return R;
		}
		const std::string Key = Trim(Line.substr(0, Colon));
		const std::string Val = Trim(Line.substr(Colon + 1));
		if (Key == "id") T.Id = Val;
		else if (Key == "title") T.Title = Val;
		else if (Key == "section") T.Section = Val;
		else if (Key == "order")
		{
			int N = 0;
			bool bDigits = !Val.empty();
			for (char C : Val)
			{
				if (!std::isdigit(static_cast<unsigned char>(C))) { bDigits = false; break; }
				N = N * 10 + (C - '0');
				if (N > 100000) { bDigits = false; break; }
			}
			if (!bDigits)
			{
				R.Error = FileName + ": order must be a whole number";
				return R;
			}
			T.Order = N;
		}
		else if (Key == "keys") T.Keys = SplitList(Val);
		else if (Key == "keywords") T.Keywords = SplitList(Val);
		else if (Key == "covers") T.Covers = SplitList(Val);
		else
		{
			R.Error = FileName + ": unknown field \"" + Key + "\"";
			return R;
		}
	}
	if (!bClosed)
	{
		R.Error = FileName + ": the --- block is never closed";
		return R;
	}
	if (!ValidId(T.Id))
	{
		R.Error = FileName + ": id must be lower case letters, digits and dashes";
		return R;
	}
	if (BaseName(FileName) != T.Id && !FileName.empty())
	{
		R.Error = FileName + ": id \"" + T.Id + "\" must match the file's name";
		return R;
	}
	if (T.Title.empty() || T.Section.empty())
	{
		R.Error = FileName + ": needs a title and a section";
		return R;
	}

	// The body.
	std::string Para, Number;
	EBlock ParaKind = EBlock::Paragraph;
	Block* Table = nullptr;
	auto FlushPara = [&]() {
		if (Para.empty()) return;
		Block B;
		B.Kind = ParaKind;
		B.Number = Number;
		B.Rich = ToRich(Para, &T.Links);
		B.Plain = ToPlain(Para);
		if (ParaKind == EBlock::Paragraph && T.Summary.empty()) T.Summary = B.Plain;
		T.Blocks.push_back(B);
		Para.clear();
		Number.clear();
		ParaKind = EBlock::Paragraph;
	};
	for (; L < Lines.size(); ++L)
	{
		const std::string Raw = Lines[L];
		const std::string Line = Trim(Raw);
		if (!StartsWith(Line, "|")) Table = nullptr;
		if (Line.empty())
		{
			FlushPara();
			continue;
		}
		if (StartsWith(Line, "## ") || StartsWith(Line, "# "))
		{
			FlushPara();
			Block B;
			B.Kind = EBlock::Heading;
			const std::string H = Trim(Line.substr(Line.find(' ') + 1));
			B.Rich = ToRich(H, &T.Links);
			B.Plain = ToPlain(H);
			T.Blocks.push_back(B);
			continue;
		}
		if (StartsWith(Line, "- ") || StartsWith(Line, "* "))
		{
			FlushPara();
			ParaKind = EBlock::Bullet;
			Para = Trim(Line.substr(2));
			continue;
		}
		{
			size_t D = 0;
			while (D < Line.size() && D < 3 && std::isdigit(static_cast<unsigned char>(Line[D]))) ++D;
			if (D > 0 && Line.size() > D + 1 && Line[D] == '.' && Line[D + 1] == ' ')
			{
				FlushPara();
				ParaKind = EBlock::Bullet;
				Number = Line.substr(0, D + 1);
				Para = Trim(Line.substr(D + 2));
				continue;
			}
		}
		if (StartsWith(Line, "> "))
		{
			if (ParaKind != EBlock::Tip) FlushPara();
			ParaKind = EBlock::Tip;
			Para += (Para.empty() ? "" : " ") + Trim(Line.substr(2));
			continue;
		}
		if (StartsWith(Line, "![") && Line.find(']') != std::string::npos)
		{
			FlushPara();
			const size_t Close = Line.find(']');
			Block B;
			B.Kind = EBlock::Picture;
			B.Shot = Trim(Line.substr(2, Close - 2));
			const std::string Cap = Trim(Line.substr(Close + 1));
			B.Rich = ToRich(Cap, &T.Links);
			B.Plain = ToPlain(Cap);
			if (!ValidId(B.Shot))
			{
				R.Error = FileName + ": picture \"" + B.Shot + "\" must be a shot id (lower case, digits, dashes)";
				return R;
			}
			T.Shots.push_back(B.Shot);
			T.Blocks.push_back(B);
			continue;
		}
		if (StartsWith(Line, "|"))
		{
			FlushPara();
			// Cells between the bars; a |---| line only marks the header.
			std::vector<std::string> Cells;
			std::string Cur;
			bool bRule = true;
			for (size_t I = 1; I < Line.size(); ++I)
			{
				if (Line[I] == '|')
				{
					Cells.push_back(Trim(Cur));
					Cur.clear();
				}
				else Cur += Line[I];
			}
			if (!Trim(Cur).empty()) Cells.push_back(Trim(Cur));
			for (const std::string& C : Cells)
				for (char Ch : C)
					if (Ch != '-' && Ch != ':' && Ch != ' ') bRule = false;
			if (bRule) continue;
			if (!Table)
			{
				Block B;
				B.Kind = EBlock::Table;
				T.Blocks.push_back(B);
				Table = &T.Blocks.back();
			}
			std::vector<std::string> Row;
			for (const std::string& C : Cells)
			{
				Row.push_back(ToRich(C, &T.Links));
				Table->Plain += (Table->Plain.empty() ? "" : " ") + ToPlain(C);
			}
			Table->Rows.push_back(Row);
			continue;
		}
		// A bullet's or tip's next line carries on when indented; otherwise a new paragraph.
		if ((ParaKind == EBlock::Bullet || ParaKind == EBlock::Tip) && !(Raw.size() > 1 && (Raw[0] == ' ' || Raw[0] == '\t')))
			FlushPara();
		Para += (Para.empty() ? "" : " ") + Line;
	}
	FlushPara();
	R.bOk = true;
	return R;
}

bool Library::Add(Topic T)
{
	for (const Topic& O : All)
		if (O.Id == T.Id)
		{
			Issues.push_back(T.File + ": id \"" + T.Id + "\" is taken by " + O.File);
			return false;
		}
	All.push_back(std::move(T));
	return true;
}

void Library::Finish(const std::vector<std::string>& SectionOrder)
{
	bFinished = true;
	// Links' words.
	auto Fill = [this](std::string& Rich) {
		size_t P = 0;
		while ((P = Rich.find(TitleMark, P)) != std::string::npos)
		{
			const size_t E = Rich.find(TitleMark, P + 1);
			if (E == std::string::npos) break;
			const std::string Id = Rich.substr(P + 1, E - P - 1);
			const Topic* To = Find(Id);
			const std::string Words_ = EscapeAll(To ? To->Title : Id);
			Rich.replace(P, E - P + 1, Words_);
			P += Words_.size();
		}
	};
	for (Topic& T : All)
	{
		for (Block& B : T.Blocks)
		{
			Fill(B.Rich);
			for (std::vector<std::string>& Row : B.Rows)
				for (std::string& C : Row) Fill(C);
		}
		for (const std::string& L : T.Links)
			if (!Find(L)) Issues.push_back(T.File + ": links to \"" + L + "\", which isn't a topic");
	}

	// The search index.
	Indexes.assign(All.size(), Index());
	for (size_t I = 0; I < All.size(); ++I)
	{
		const Topic& T = All[I];
		Index& X = Indexes[I];
		for (const std::string& W : Words(T.Title)) ++X.Title[W];
		for (const std::string& K : T.Keywords)
			for (const std::string& W : Words(K)) ++X.Strong[W];
		for (const std::string& K : T.Keys)
			for (const std::string& W : Words(K)) ++X.Strong[W];
		X.Strong[Stem(T.Id)] += 1;
		for (const Block& B : T.Blocks)
			for (const std::string& W : Words(B.Plain)) ++(B.Kind == EBlock::Heading ? X.Heading : X.Body)[W];
		for (const std::string& W : Words(T.Section)) ++X.Heading[W];
	}

	// The contents.
	Sections.clear();
	std::vector<std::string> Names = SectionOrder;
	std::vector<std::string> Extra;
	for (const Topic& T : All)
		if (std::find(Names.begin(), Names.end(), T.Section) == Names.end() && std::find(Extra.begin(), Extra.end(), T.Section) == Extra.end())
			Extra.push_back(T.Section);
	std::sort(Extra.begin(), Extra.end());
	Names.insert(Names.end(), Extra.begin(), Extra.end());
	for (const std::string& N : Names)
	{
		ContentsSection S;
		S.Name = N;
		for (const Topic& T : All)
			if (T.Section == N) S.Topics.push_back(&T);
		if (S.Topics.empty()) continue;
		std::stable_sort(S.Topics.begin(), S.Topics.end(), [](const Topic* A, const Topic* B) {
			return A->Order != B->Order ? A->Order < B->Order : A->Title < B->Title;
		});
		Sections.push_back(S);
	}
}

const Topic* Library::Find(const std::string& Id) const
{
	for (const Topic& T : All)
		if (T.Id == Id) return &T;
	return nullptr;
}

std::vector<Hit> Library::Search(const std::string& Query, size_t Max) const
{
	std::vector<Hit> Out;
	if (!bFinished) return Out;
	// The words asked for; the last one may be half typed (no space after it yet).
	std::vector<std::string> Raw;
	{
		std::string Cur;
		for (char C : Query)
		{
			const unsigned char U = static_cast<unsigned char>(C);
			if (std::isalnum(U)) Cur += static_cast<char>(std::tolower(U));
			else if (C == '\'') continue;
			else if (!Cur.empty()) { Raw.push_back(Cur); Cur.clear(); }
		}
		if (!Cur.empty()) Raw.push_back(Cur);
	}
	const bool bLastPartial = !Query.empty() && std::isalnum(static_cast<unsigned char>(Query.back()));
	struct Want { std::string Word; bool bPrefix; };
	std::vector<Want> Wants;
	for (size_t I = 0; I < Raw.size(); ++I)
	{
		const bool bLast = I + 1 == Raw.size();
		if (StopWords().count(Raw[I]) && !(Raw.size() == 1)) continue;
		Wants.push_back({bLast && bLastPartial ? Raw[I] : Stem(Raw[I]), bLast && bLastPartial});
	}
	if (Wants.empty()) return Out;

	auto Count = [](const std::map<std::string, int>& M, const Want& W) {
		if (!W.bPrefix)
		{
			auto It = M.find(W.Word);
			return It == M.end() ? 0 : It->second;
		}
		// Half typed: whole words that start with it, or its stem ("winching" typed whole stems to winch).
		int N = 0;
		for (auto It = M.lower_bound(W.Word); It != M.end() && It->first.compare(0, W.Word.size(), W.Word) == 0; ++It) N += It->second;
		if (N == 0)
		{
			const std::string S = Stem(W.Word);
			auto It = M.find(S);
			if (S != W.Word && It != M.end()) N = It->second;
		}
		return N;
	};

	for (size_t I = 0; I < All.size(); ++I)
	{
		const Index& X = Indexes[I];
		int Score = 0;
		bool bAll = true;
		for (const Want& W : Wants)
		{
			// A single letter or digit is a key: it only counts as one.
			const bool bTiny = W.Word.size() == 1;
			const int Ti = bTiny ? 0 : Count(X.Title, W);
			const int St = Count(X.Strong, bTiny ? Want{W.Word, false} : W);
			const int He = bTiny ? 0 : Count(X.Heading, W);
			const int Bo = bTiny ? 0 : Count(X.Body, W);
			const int S = (Ti ? 12 : 0) + (St ? 8 : 0) + (He ? 4 : 0) + std::min(Bo, 6);
			if (S == 0) { bAll = false; break; }
			Score += S;
		}
		if (!bAll) continue;
		Hit H;
		H.T = &All[I];
		H.Score = Score;
		// The snippet: the first block (not a heading) with a word asked for.
		for (const Block& B : All[I].Blocks)
		{
			if (B.Kind == EBlock::Heading) continue;
			bool bHas = false;
			for (const std::string& W : Words(B.Plain))
				for (const Want& Wt : Wants)
					if (Wt.bPrefix ? W.compare(0, Wt.Word.size(), Wt.Word) == 0 : W == Wt.Word) bHas = true;
			if (!bHas) continue;
			H.Snippet = B.Plain;
			break;
		}
		if (H.Snippet.empty()) H.Snippet = All[I].Summary;
		if (H.Snippet.size() > 160)
		{
			size_t Cut = H.Snippet.rfind(' ', 157);
			H.Snippet = H.Snippet.substr(0, Cut == std::string::npos ? 157 : Cut) + "...";
		}
		Out.push_back(H);
	}
	std::stable_sort(Out.begin(), Out.end(), [](const Hit& A, const Hit& B) {
		if (A.Score != B.Score) return A.Score > B.Score;
		return A.T->Title < B.T->Title;
	});
	if (Out.size() > Max) Out.resize(Max);
	return Out;
}

std::vector<std::string> KeyNames(const std::string& KeysField)
{
	std::vector<std::string> Out;
	std::string Cur;
	auto Flush = [&]() {
		std::string N;
		for (char C : Cur)
			if (!std::isspace(static_cast<unsigned char>(C))) N += static_cast<char>(std::tolower(static_cast<unsigned char>(C)));
		if (!N.empty()) Out.push_back(N);
		Cur.clear();
	};
	for (char C : KeysField)
	{
		if (C == ',' || C == '/') Flush();
		else Cur += C;
	}
	Flush();
	return Out;
}
} // namespace DeadIronHelp
