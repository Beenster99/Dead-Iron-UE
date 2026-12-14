#include "Loop/Stores.h"

#include <algorithm>
#include <map>

#include "Loop/Words.h"

namespace DeadIronLoop
{
namespace
{
std::string Listed(const std::vector<std::string>& L)
{
	std::string S;
	for (size_t I = 0; I < L.size(); ++I) S += (I == 0 ? "" : I + 1 == L.size() ? " and " : ", ") + L[I];
	return S;
}

std::string Lower1(std::string S)
{
	if (!S.empty() && S[0] >= 'A' && S[0] <= 'Z' && (S.size() < 2 || !(S[1] >= 'A' && S[1] <= 'Z'))) S[0] = char(S[0] - 'A' + 'a');
	return S;
}
} // namespace

Held HeldOf(const std::vector<StoredPart>& Stores, const std::string& Kind, const std::string& Place)
{
	Held H;
	for (const StoredPart& P : Stores)
		if (P.Tag.Kind == Kind && P.Tag.Place == Place)
		{
			++H.Count;
			if (int(P.G) < int(H.Best)) H.Best = P.G;
		}
	return H;
}

std::vector<std::string> WantedBy(const std::vector<StoresTruck>& Fleet, const std::string& Kind, const std::string& Place)
{
	std::map<std::string, int> ByTitle;
	std::vector<std::string> Order;
	for (const StoresTruck& T : Fleet)
	{
		if (T.Kind != Kind || std::find(T.Wants.begin(), T.Wants.end(), Place) == T.Wants.end()) continue;
		const std::string Title = T.Title.empty() ? T.Kind : T.Title;
		if (ByTitle[Title]++ == 0) Order.push_back(Title);
	}
	std::vector<std::string> Out;
	for (const std::string& T : Order) Out.push_back("your " + T + (ByTitle[T] > 1 ? " (" + std::to_string(ByTitle[T]) + ")" : std::string()));
	return Out;
}

std::string WantedWords(const std::vector<std::string>& By) { return Listed(By); }

std::vector<std::string> BookLines(const std::vector<StoredPart>& Stores, const std::vector<StoresTruck>& Fleet, const std::string& Kind, const std::string& Place)
{
	std::vector<std::string> L;
	const Held H = HeldOf(Stores, Kind, Place);
	L.push_back(H.Count == 0 ? std::string("In your stores: none") : "In your stores: " + std::to_string(H.Count) + ", the best " + DeadIronSurvey::GradeName(H.Best));
	const std::vector<std::string> By = WantedBy(Fleet, Kind, Place);
	if (!By.empty()) L.push_back("Wanted by: " + WantedWords(By));
	return L;
}

std::vector<std::string> Summary(const std::vector<StoredPart>& Stores, const std::vector<StoresTruck>& Fleet, const std::vector<std::pair<std::string, std::string>>& KindNames)
{
	struct Row
	{
		std::string Kind, Place, Label;
		Held H;
		std::vector<std::string> By;
	};
	std::vector<Row> Rows;
	for (const StoredPart& P : Stores)
	{
		bool bSeen = false;
		for (const Row& R : Rows) bSeen = bSeen || (R.Kind == P.Tag.Kind && R.Place == P.Tag.Place);
		if (bSeen) continue;
		Row R;
		R.Kind = P.Tag.Kind;
		R.Place = P.Tag.Place;
		R.Label = P.Label.empty() ? P.Tag.Place : P.Label;
		R.H = HeldOf(Stores, R.Kind, R.Place);
		R.By = WantedBy(Fleet, R.Kind, R.Place);
		Rows.push_back(R);
	}
	std::stable_sort(Rows.begin(), Rows.end(), [](const Row& A, const Row& B) {
		if (A.By.empty() != B.By.empty()) return !A.By.empty();
		if (A.Kind != B.Kind) return A.Kind < B.Kind;
		return A.Label < B.Label;
	});
	std::vector<std::string> Out;
	for (const Row& R : Rows)
	{
		std::string Title = R.Kind;
		for (const auto& KN : KindNames)
			if (KN.first == R.Kind) Title = KN.second;
		std::string S = Title + " " + Lower1(R.Label) + ": " + std::to_string(R.H.Count) + " (" + DeadIronSurvey::GradeName(R.H.Best) + (R.H.Count > 1 ? " the best" : "") + ")";
		if (!R.By.empty()) S += ", wanted by " + WantedWords(R.By);
		Out.push_back(S);
	}
	return Out;
}

std::string TagWords(const StoredPart& P, const std::string& KindTitle)
{
	std::string S = (KindTitle.empty() ? P.Tag.Kind : KindTitle) + " " + Lower1(P.Label.empty() ? P.Tag.Place : P.Label) + ", " + DeadIronSurvey::GradeName(P.G);
	const std::string W = P.Tag.Words();
	if (!W.empty()) S += ", " + W;
	return S;
}

bool LyingPart::operator==(const LyingPart& O) const
{
	return Kind == O.Kind && Place == O.Place && X == O.X && Y == O.Y && Z == O.Z && Pitch == O.Pitch && Yaw == O.Yaw && Roll == O.Roll && Rust == O.Rust && Grime == O.Grime &&
		Holes == O.Holes && Bend == O.Bend && Wear == O.Wear && Tag == O.Tag;
}

std::string LyingPart::Save() const
{
	LineOut W;
	W.Key("lying").S(Kind).S(Place).D(X).D(Y).D(Z).D(Pitch).D(Yaw).D(Roll).D(Rust).D(Grime).D(Holes).D(Bend).D(Wear);
	const std::string T = Tag.Save();
	return W.Str() + (T.empty() ? std::string() : " " + T);
}

bool LyingPart::Load(const std::string& Line)
{
	LineIn L(Line);
	if (L.Word() != "lying" || L.W.size() < 14) return false;
	Kind = L.S();
	Place = L.S();
	X = L.D();
	Y = L.D();
	Z = L.D();
	Pitch = L.D();
	Yaw = L.D();
	Roll = L.D();
	Rust = L.D();
	Grime = L.D();
	Holes = L.D();
	Bend = L.D();
	Wear = L.D();
	std::string Rest;
	while (L.More()) Rest += (Rest.empty() ? "" : " ") + L.Word();
	Tag = PartTag();
	if (!Rest.empty()) Tag.Load(Rest);
	return !Kind.empty() && !Place.empty();
}
} // namespace DeadIronLoop
