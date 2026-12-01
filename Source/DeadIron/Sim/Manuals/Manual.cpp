#include "Manuals/Manual.h"

#include "Vehicle/SimJson.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace DeadIronManuals
{
using DeadIronSim::Json;

namespace
{
std::string Lower(const std::string& S)
{
	std::string O(S);
	for (char& C : O)
		if (C >= 'A' && C <= 'Z') C = char(C - 'A' + 'a');
	return O;
}

// Runs of spaces (and tabs, line ends) as one space, ends trimmed.
std::string Squeeze(const std::string& S)
{
	std::string O;
	bool bSpace = false;
	for (char C : S)
	{
		const bool bWs = C == ' ' || C == '\t' || C == '\n' || C == '\r';
		if (bWs)
		{
			bSpace = !O.empty();
			continue;
		}
		if (bSpace) O += ' ';
		bSpace = false;
		O += C;
	}
	return O;
}

// Steps a byte index back (or on) to the start of a UTF-8 letter, so a cut never splits one.
size_t Back(const std::string& S, size_t I)
{
	while (I > 0 && I < S.size() && (static_cast<unsigned char>(S[I]) & 0xC0) == 0x80) --I;
	return I;
}
size_t On(const std::string& S, size_t I)
{
	while (I < S.size() && (static_cast<unsigned char>(S[I]) & 0xC0) == 0x80) ++I;
	return I;
}

float Channel(int V)
{
	const float C = float(V) / 255.f;
	return C <= 0.04045f ? C / 12.92f : std::pow((C + 0.055f) / 1.055f, 2.4f);
}
} // namespace

bool Book::Load(const std::string& PagesJson, const std::string& InKind, std::string* Error)
{
	Json J;
	if (!Json::ParseFile(PagesJson, J, Error)) return false;
	const Json* P = J.Get("pages");
	if (!P || !P->IsArray() || P->A.empty())
	{
		if (Error) *Error = PagesJson + ": no pages";
		return false;
	}
	Kind = InKind;
	Name = J.Str("name", InKind);
	Pages.clear();
	Anchors.clear();
	for (const Json& E : P->A)
	{
		Page Pg;
		Pg.Chapter = E.Str("ch");
		Pg.Text = E.Str("text");
		if (const Json* H = E.Get("heads"))
			for (const Json& X : H->A) Pg.Heads.push_back(X.S);
		if (const Json* L = E.Get("links"))
			for (const Json& X : L->A)
			{
				Link K;
				K.X = float(X.Num("x"));
				K.Y = float(X.Num("y"));
				K.W = float(X.Num("w"));
				K.H = float(X.Num("h"));
				K.To = int(X.Num("to"));
				Pg.Links.push_back(K);
			}
		Pages.push_back(std::move(Pg));
	}
	const int N = Count();
	for (Page& Pg : Pages)
		Pg.Links.erase(std::remove_if(Pg.Links.begin(), Pg.Links.end(), [N](const Link& K) { return K.To < 0 || K.To >= N || K.W <= 0.f || K.H <= 0.f; }), Pg.Links.end());
	if (const Json* A = J.Get("anchors"))
		for (const auto& KV : A->O)
			if (KV.second.IsNumber() && KV.second.N >= 0 && KV.second.N < N) Anchors[KV.first] = int(KV.second.N);
	Faults.clear();
	Jobs.clear();
	const std::pair<const char*, std::map<std::string, int>*> Maps[] = {{"faults", &Faults}, {"jobs", &Jobs}};
	for (const auto& M : Maps)
		if (const Json* O = J.Get(M.first))
			for (const auto& KV : O->O)
				if (KV.second.IsNumber() && KV.second.N >= 0 && KV.second.N < N) (*M.second)[KV.first] = int(KV.second.N);
	return true;
}

int Book::PageOf(const std::string& Anchor, int Fallback) const
{
	const auto It = Anchors.find(Anchor);
	return It == Anchors.end() ? Fallback : It->second;
}

int Book::FaultPage(const std::string& FaultId, int Fallback) const
{
	const auto It = Faults.find(FaultId);
	return It == Faults.end() ? Fallback : It->second;
}

int Book::JobPage(const std::string& PartOrJob, int Fallback) const
{
	const auto It = Jobs.find(PartOrJob);
	if (It != Jobs.end()) return It->second;
	return PageOf("job-" + PartOrJob, Fallback);
}

std::string Book::PictureName(int Page)
{
	char B[32];
	std::snprintf(B, sizeof(B), "pages/%03d.jpg", Page);
	return B;
}

Found Search(const Book& B, const std::string& Term, size_t Most)
{
	Found F;
	const std::string Needle = Lower(Squeeze(Term));
	if (Needle.size() < 2) return F;
	std::vector<Hit> InHead, Rest;
	for (int I = 0; I < B.Count(); ++I)
	{
		const Page& Pg = B.Pages[size_t(I)];
		const std::string Low = Lower(Pg.Text);
		// Where each heading starts on the page (the first is carried over from before: at the top).
		std::vector<std::pair<size_t, std::string>> At;
		size_t From = 0;
		for (size_t H = 0; H < Pg.Heads.size(); ++H)
		{
			if (H == 0)
			{
				At.push_back({0, Pg.Heads[0]});
				continue;
			}
			size_t K = Pg.Text.find(Pg.Heads[H], From);
			if (K == std::string::npos) K = Pg.Text.find(Pg.Heads[H]);
			if (K == std::string::npos) continue;
			At.push_back({K, Pg.Heads[H]});
			From = K + Pg.Heads[H].size();
		}
		std::vector<std::string> Seen;
		bool bAny = false;
		for (size_t K = Low.find(Needle); K != std::string::npos; K = Low.find(Needle, K + Needle.size()))
		{
			++F.Total;
			bAny = true;
			std::string Head = I == 0 ? "Cover" : std::string("Front of the book");
			for (const auto& A : At)
				if (A.first <= K) Head = A.second;
			if (std::find(Seen.begin(), Seen.end(), Head) != Seen.end()) continue;
			Seen.push_back(Head);
			Hit Ht;
			Ht.Page = I;
			Ht.Head = Head;
			const size_t A = Back(Pg.Text, K > 50 ? K - 50 : 0), E = On(Pg.Text, std::min(Pg.Text.size(), K + Needle.size() + 70));
			Ht.Before = (A > 0 ? "..." : "") + Pg.Text.substr(A, K - A);
			Ht.Match = Pg.Text.substr(K, Needle.size());
			Ht.After = Pg.Text.substr(K + Needle.size(), E - K - Needle.size()) + (E < Pg.Text.size() ? "..." : "");
			Ht.bInHead = Lower(Head).find(Needle) != std::string::npos;
			(Ht.bInHead ? InHead : Rest).push_back(std::move(Ht));
		}
		if (bAny) ++F.Pages;
	}
	for (std::vector<Hit>* L : {&InHead, &Rest})
		for (Hit& H : *L)
			if (F.Hits.size() < Most) F.Hits.push_back(std::move(H));
	return F;
}

Spread SpreadOf(int Page, int Count, bool bSingle)
{
	Spread S;
	if (Count <= 0) return S;
	Page = std::max(0, std::min(Count - 1, Page));
	if (bSingle)
	{
		S.Right = Page;
		return S;
	}
	if (Page == 0)
	{
		S.Right = 0;
		return S;
	}
	S.Left = Page % 2 ? Page : Page - 1;
	S.Right = S.Left + 1 < Count ? S.Left + 1 : -1;
	return S;
}

int Turn(int Page, int Count, int Dir, bool bSingle)
{
	if (Count <= 0) return 0;
	Page = std::max(0, std::min(Count - 1, Page));
	if (bSingle) return std::max(0, std::min(Count - 1, Page + (Dir > 0 ? 1 : -1)));
	const Spread S = SpreadOf(Page, Count, false);
	const int Last = S.Right >= 0 ? S.Right : S.Left, First = S.Left >= 0 ? S.Left : S.Right;
	if (Dir > 0) return Last + 1 < Count ? Last + 1 : Page;
	return First > 0 ? First - 1 : 0;
}

std::string Where(int Page, int Count, bool bSingle)
{
	const Spread S = SpreadOf(Page, Count, bSingle);
	const int Of = Count - 1;
	char B[64];
	if (S.Left < 0 && S.Right == 0) std::snprintf(B, sizeof(B), "Cover of %d", Of);
	else if (S.Left >= 0 && S.Right >= 0) std::snprintf(B, sizeof(B), "Pages %d-%d of %d", S.Left, S.Right, Of);
	else std::snprintf(B, sizeof(B), "Page %d of %d", S.Left >= 0 ? S.Left : S.Right, Of);
	return B;
}

bool ReadShelf(const std::string& Path, std::vector<ShelfBook>& Out, std::string* Error)
{
	Out.clear();
	Json J;
	if (!Json::ParseFile(Path, J, Error)) return false;
	const Json* Books = J.Get("books");
	if (!Books || !Books->IsArray())
	{
		if (Error) *Error = Path + ": no books";
		return false;
	}
	for (const Json& E : Books->A)
	{
		ShelfBook S;
		S.Kind = E.Str("kind");
		S.Name = E.Str("name", S.Kind);
		S.Pages = int(E.Num("pages"));
		S.bTrailer = E.Bool("trailer");
		const std::string C = E.Str("cloth");
		unsigned R = 0, G = 0, Bl = 0;
		if (C.size() == 7 && C[0] == '#' && std::sscanf(C.c_str() + 1, "%02x%02x%02x", &R, &G, &Bl) == 3)
		{
			S.Cloth[0] = Channel(int(R));
			S.Cloth[1] = Channel(int(G));
			S.Cloth[2] = Channel(int(Bl));
		}
		if (!S.Kind.empty()) Out.push_back(S);
	}
	return true;
}

std::string SpineWords(const std::string& Name)
{
	std::string O(Name);
	for (char& C : O)
		if (C >= 'a' && C <= 'z') C = char(C - 'a' + 'A');
	return O;
}
} // namespace DeadIronManuals
