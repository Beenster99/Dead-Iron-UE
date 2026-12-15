#include "Shed/Orders.h"

#include "Vehicle/SimJson.h"

#include <algorithm>
#include <cmath>

namespace DeadIronShed
{
namespace
{
std::string Trim(const std::string& S)
{
	size_t A = 0, B = S.size();
	while (A < B && (S[A] == ' ' || S[A] == '\t')) ++A;
	while (B > A && (S[B - 1] == ' ' || S[B - 1] == '\t')) --B;
	return S.substr(A, B - A);
}
} // namespace

void SplitName(const std::string& Full, std::string& Name, std::string& About)
{
	std::string S = Trim(Full);
	// A bracketed note at the end goes: "(the first truck)".
	if (!S.empty() && S.back() == ')')
	{
		const size_t Open = S.rfind('(');
		if (Open != std::string::npos) S = Trim(S.substr(0, Open));
	}
	const size_t Colon = S.find(':');
	if (Colon == std::string::npos)
	{
		Name = S;
		About.clear();
		return;
	}
	Name = Trim(S.substr(0, Colon));
	About = Trim(S.substr(Colon + 1));
}

bool FindOnly(const DeadIronSim::Json* KindsFile, const std::string& Kind)
{
	const DeadIronSim::Json* All = KindsFile ? KindsFile->Get("kinds") : nullptr;
	const DeadIronSim::Json* K = All ? All->Get(Kind) : nullptr;
	return K && K->Bool("findOnly", false);
}

std::vector<Offer> ReadOffers(const DeadIronSim::Json& Index, const std::function<bool(const std::string&)>& Ported,
	const std::function<bool(const std::string&)>& IsTrailer, const DeadIronSim::Json* KindsFile)
{
	std::vector<Offer> Trucks, Trailers;
	const DeadIronSim::Json* Kinds = Index.Get("kinds");
	if (Kinds && Kinds->IsObject())
		for (const auto& KV : Kinds->O)
		{
			if (!Ported(KV.first) || FindOnly(KindsFile, KV.first)) continue;
			Offer O;
			O.Kind = KV.first;
			SplitName(KV.second.Str("name", KV.first), O.Name, O.About);
			if (O.Name.empty()) O.Name = KV.first;
			O.bTrailer = IsTrailer(KV.first);
			(O.bTrailer ? Trailers : Trucks).push_back(O);
		}
	// (The index is an object: its kinds come alphabetically. The Ranger, the first truck, goes first.)
	std::stable_sort(Trucks.begin(), Trucks.end(), [](const Offer& A, const Offer& B) { return (A.Kind == "ranger") > (B.Kind == "ranger"); });
	std::vector<Offer> Out = Trucks;
	Out.insert(Out.end(), Trailers.begin(), Trailers.end());
	Offer Crane;
	Crane.Kind = CraneKind();
	Crane.Name = "Engine crane";
	Crane.About = "a folding crane to lift an engine out, stood in the shed";
	Crane.bCrane = true;
	Out.push_back(Crane);
	return Out;
}

void AddVariants(std::vector<Offer>& Offers, const std::vector<DeadIronV3::Variant>& Variants)
{
	for (const DeadIronV3::Variant& V : Variants)
	{
		auto Base = std::find_if(Offers.begin(), Offers.end(), [&](const Offer& O) { return O.Base.empty() && O.Kind == V.Kind && !O.bCrane; });
		if (Base == Offers.end()) continue;
		if (std::any_of(Offers.begin(), Offers.end(), [&](const Offer& O) { return O.Kind == V.Offer; })) continue;
		if (V.bOnly)
		{
			// (It replaced its base kind: the base kind's own line, under its name, carrying it. The line keeps
			// the base kind's id, so every order, price and save that names the kind still finds it.)
			Base->Variant = V.Id;
			SplitName(V.Name, Base->Name, Base->About);
			if (Base->Name.empty()) Base->Name = V.Offer;
			continue;
		}
		Offer O;
		O.Kind = V.Offer;
		O.Base = V.Kind;
		O.Variant = V.Id;
		O.bTrailer = Base->bTrailer;
		SplitName(V.Name, O.Name, O.About);
		if (O.Name.empty()) O.Name = V.Offer;
		Offers.insert(Base + 1, O);
	}
}

std::vector<Spot> SpotsRound(double Gap, double Row, int Beside, int Rows)
{
	std::vector<Spot> Out;
	auto Line = [&](double Ahead) {
		Out.push_back({Ahead, 0.0});
		for (int K = 1; K <= Beside; ++K)
		{
			Out.push_back({Ahead, Gap * K});
			Out.push_back({Ahead, -Gap * K});
		}
	};
	Line(0.0);
	for (int R = 1; R <= Rows; ++R)
	{
		Line(Row * R);
		Line(-Row * R);
	}
	return Out;
}

std::vector<Spot> FloorSpotsNear(double Near, double Far, double Step)
{
	std::vector<Spot> Out;
	Step = std::max(0.25, Step);
	for (double R = std::max(0.5, Near); R <= Far + 1e-6; R += Step)
	{
		const int N = std::max(8, static_cast<int>(std::ceil(2.0 * 3.14159265358979 * R / Step)));
		for (int K = 0; K < N; ++K)
		{
			// Beside the bay first (90 degrees), then round both ways from there.
			const int Way = (K % 2 == 0) ? K / 2 : -(K + 1) / 2;
			const double A = 3.14159265358979 * 0.5 + Way * 2.0 * 3.14159265358979 / N;
			Out.push_back({R * std::cos(A), R * std::sin(A)});
		}
	}
	return Out;
}
} // namespace DeadIronShed
