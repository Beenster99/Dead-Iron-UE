#include "VehicleUpgrades/VehicleUpgrades.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>

#include "Vehicle/SimJson.h"

namespace DeadIronVehicleUpgrades
{
// (Named, not anonymous: Unreal merges .cpp files.)
namespace UpgradesDetail
{
V3 Vec(const Json* J)
{
	return J && J->IsArray() ? V3(J->At(0), J->At(1), J->At(2)) : V3();
}

std::vector<std::string> Strings(const Json* J)
{
	std::vector<std::string> Out;
	if (J && J->IsArray())
		for (const Json& E : J->A)
			if (E.T == Json::Type::String) Out.push_back(E.S);
	return Out;
}

std::string Kg(double V)
{
	char B[32];
	std::snprintf(B, sizeof B, "%.0f", V);
	return B;
}

// The value at a dotted path ("suspension.rear.stiffness"; in a list, an element by its number from 0
// or "last": "gearbox.gears.last"), or null. With bMake, what is missing (or null) in blocks on the way
// is made: blocks, and a number 0 at the end (never a list's element).
Json* At(Json& Root, const std::string& Path, bool bMake = false)
{
	Json* J = &Root;
	size_t Start = 0;
	while (J && Start <= Path.size())
	{
		const size_t Dot = Path.find('.', Start);
		const bool bLast = Dot == std::string::npos;
		const std::string Key = Path.substr(Start, bLast ? std::string::npos : Dot - Start);
		if (bMake && J->IsNull()) J->T = Json::Type::Object;
		if (J->IsArray())
		{
			if (J->A.empty()) return nullptr;
			size_t I = J->A.size() - 1;
			if (Key != "last")
			{
				if (Key.empty() || Key.find_first_not_of("0123456789") != std::string::npos) return nullptr;
				I = size_t(std::stoul(Key));
				if (I >= J->A.size()) return nullptr;
			}
			J = &J->A[I];
		}
		else
		{
			if (!J->IsObject() || Key.empty()) return nullptr;
			auto It = J->O.find(Key);
			if (It == J->O.end())
			{
				if (!bMake) return nullptr;
				It = J->O.emplace(Key, Json()).first;
			}
			J = &It->second;
		}
		if (bMake && bLast && J->IsNull()) J->T = Json::Type::Number, J->N = 0.0;
		if (bLast) break;
		Start = Dot + 1;
	}
	return J;
}
} // namespace UpgradesDetail

bool Points::Load(const Json& J, std::string* Error)
{
	using namespace UpgradesDetail;
	List.clear();
	Kind = J.Str("kind");
	AllowanceKg = J.Num("allowanceKg");
	NoRoom = Strings(J.Get("noRoom"));
	const Json* L = J.Get("points");
	if (!L || !L->IsArray())
	{
		if (Error) *Error = "no points";
		return false;
	}
	for (const Json& E : L->A)
	{
		Point P;
		P.Id = E.Str("id");
		P.Type = E.Str("type");
		P.Label = E.Str("label", P.Id);
		P.At = Vec(E.Get("at"));
		const V3 S = Vec(E.Get("size"));
		P.Size[0] = S.x;
		P.Size[1] = S.y;
		P.Size[2] = S.z;
		P.StrengthKg = E.Num("strengthKg");
		List.push_back(P);
	}
	return true;
}

bool Points::LoadFile(const std::string& Path, std::string* Error)
{
	Json J;
	return Json::ParseFile(Path, J, Error) && Load(J, Error);
}

const Point* Points::Find(const std::string& Id) const
{
	for (const Point& P : List)
		if (P.Id == Id) return &P;
	return nullptr;
}

std::vector<const Point*> Points::OfType(const std::string& Type) const
{
	std::vector<const Point*> Out;
	for (const Point& P : List)
		if (P.Type == Type) Out.push_back(&P);
	return Out;
}

bool Book::Load(const Json& J, std::string* Error)
{
	using namespace UpgradesDetail;
	Families.clear();
	List.clear();
	if (const Json* T = J.Get("tuning"))
	{
		Tune.KgPerKw = T->Num("kgPerKw", Tune.KgPerKw);
		Tune.TrailerShare = T->Num("trailerShare", Tune.TrailerShare);
		Tune.ArrivalChance = T->Num("arrivalChance", Tune.ArrivalChance);
		Tune.ArrivalFromAge = T->Num("arrivalFromAge", Tune.ArrivalFromAge);
		Tune.WearFrom = T->Num("wearFrom", Tune.WearFrom);
		Tune.WearStep = T->Num("wearStep", Tune.WearStep);
	}
	if (const Json* F = J.Get("families"))
		if (F->IsArray())
			for (const Json& E : F->A) Families.push_back({E.Str("id"), E.Str("name"), E.Str("stage")});
	const Json* L = J.Get("upgrades");
	if (!L || !L->IsArray())
	{
		if (Error) *Error = "no upgrades";
		return false;
	}
	for (const Json& E : L->A)
	{
		Upgrade U;
		U.Id = E.Str("id");
		U.Label = E.Str("label", U.Id);
		U.Family = E.Str("family");
		U.About = E.Str("about");
		U.Point = E.Str("point");
		U.Axle = E.Str("axle");
		U.Needs = E.Str("needs");
		U.Slot = E.Str("slot");
		U.Ballast = E.Bool("ballast");
		const V3 S = Vec(E.Get("size"));
		U.Size[0] = S.x;
		U.Size[1] = S.y;
		U.Size[2] = S.z;
		const V3 O = Vec(E.Get("offset"));
		U.Offset[0] = O.x;
		U.Offset[1] = O.y;
		U.Offset[2] = O.z;
		U.Mass = E.Num("mass");
		U.Price = int(E.Num("price"));
		U.Tier = int(E.Num("tier", 1));
		U.Home = Strings(E.Get("home"));
		U.Standard = Strings(E.Get("standard"));
		if (const Json* No = E.Get("notOn"))
		{
			U.NotOn = Strings(No->Get("kinds"));
			U.NotOnWhy = No->Str("why", "not for her");
		}
		U.Requires = E.Str("requires");
		if (const Json* Bs = E.Get("beams"))
			if (Bs->IsArray())
				for (const Json& X : Bs->A)
				{
					Beam B;
					B.Switch = X.Str("switch", "lights");
					B.At = Vec(X.Get("at"));
					B.Yaw = X.Num("yaw");
					B.Dip = X.Num("dip");
					B.Lumens = X.Num("lumens");
					B.Reach = X.Num("reach");
					B.Inner = X.Num("inner");
					B.Outer = X.Num("outer");
					U.Beams.push_back(B);
				}
		if (const Json* Gs = E.Get("gauges"))
			if (Gs->IsArray())
				for (const Json& X : Gs->A)
				{
					UpgradeGauge G;
					G.Dial = X.Str("dial");
					G.At = Vec(X.Get("at"));
					G.Radius = X.Num("radius", G.Radius);
					U.Gauges.push_back(G);
				}
		if (const Json* Cs = E.Get("controls"))
			if (Cs->IsArray())
				for (const Json& X : Cs->A)
				{
					UpgradeControl C;
					C.Id = X.Str("id");
					C.Label = X.Str("label", C.Id);
					C.At = Vec(X.Get("at"));
					C.Reach = X.Num("reach", C.Reach);
					U.Controls.push_back(C);
				}
		if (const Json* G = E.Get("guard"))
			if (G->IsObject()) U.GuardZone = G->Str("zone"), U.GuardShare = G->Num("share");
		if (const Json* K = E.Get("kit"))
			if (K->IsObject())
				for (const auto& KV : K->O) U.Kit[KV.first] = int(KV.second.N);
		if (const Json* CJ = E.Get("crane"))
			if (CJ->IsObject())
			{
				U.bCrane = true;
				U.Crane.Post = CJ->Num("post");
				const Json* R = CJ->Get("reach");
				if (R && R->IsArray() && R->A.size() >= 2) U.Crane.ReachMin = R->A[0].N, U.Crane.ReachMax = R->A[1].N;
				U.Crane.Stages = int(CJ->Num("stages", 1));
				U.Crane.Slew = CJ->Num("slew");
				U.Crane.MomentKgm = CJ->Num("momentKgm");
				U.Crane.MaxKg = CJ->Num("maxKg");
				U.Crane.NoLegs = CJ->Num("noLegs", 1);
				U.Crane.Rigs = CJ->Bool("rigs");
			}
		if (const Json* LJ = E.Get("legs"))
			if (LJ->IsObject())
			{
				U.bLegs = true;
				U.Legs.Share = LJ->Num("share", 1);
				U.Legs.Out = LJ->Num("out");
				U.Legs.Drop = LJ->Num("drop");
			}
		U.CraneMoment = E.Num("craneMoment");
		if (const Json* P = E.Get("press")) U.Press = P->T == Json::Type::Bool ? P->B : P->N != 0;
		U.Rim = E.Num("rim", 0.0);
		if (const Json* Bx = E.Get("boxes"))
			if (Bx->IsArray())
				for (const Json& B : Bx->A)
				{
					Upgrade::Box Pc;
					const V3 BO = Vec(B.Get("offset")), BS = Vec(B.Get("size"));
					Pc.Offset[0] = BO.x, Pc.Offset[1] = BO.y, Pc.Offset[2] = BO.z;
					Pc.Size[0] = BS.x, Pc.Size[1] = BS.y, Pc.Size[2] = BS.z;
					U.Boxes.push_back(Pc);
				}
		if (const Json* G = E.Get("generator")) U.Generator = G->T == Json::Type::Bool ? G->B : G->N != 0;
		U.Use = E.Str("use", "");
		if (const Json* Tk = E.Get("takes"))
			if (Tk->IsArray())
				for (const Json& R : Tk->A) U.Takes.push_back({R.At(0), R.At(1), R.At(2), R.At(3)});
		if (const Json* Ed = E.Get("edits"))
			if (Ed->IsArray())
				for (const Json& X : Ed->A)
				{
					Edit D;
					D.Path = X.Str("path");
					if (X.Get("add")) D.Op = Edit::EOp::Add, D.Value = X.Num("add");
					else if (X.Get("set")) D.Op = Edit::EOp::Set, D.Value = X.Num("set");
					else D.Op = Edit::EOp::Mul, D.Value = X.Num("mul", 1);
					U.Edits.push_back(D);
				}
		if (U.Id.empty() || U.Point.empty())
		{
			if (Error) *Error = "an upgrade with no id or point";
			return false;
		}
		if (U.Tier < 1 || U.Tier > 5)
		{
			if (Error) *Error = U.Id + ": its tier must be 1 to 5 (the contract tier it is sold from)";
			return false;
		}
		List.push_back(U);
	}
	return true;
}

bool Book::LoadFile(const std::string& Path, std::string* Error)
{
	Json J;
	return Json::ParseFile(Path, J, Error) && Load(J, Error);
}

const Upgrade* Book::Find(const std::string& Id) const
{
	for (const Upgrade& U : List)
		if (U.Id == Id) return &U;
	return nullptr;
}

const Upgrade* Book::OfPlace(const std::string& PlaceId) const
{
	return PlaceId.rfind("upg_", 0) == 0 ? Find(PlaceId.substr(4)) : nullptr;
}

const Family* Book::FamilyOf(const Upgrade& U) const
{
	for (const Family& F : Families)
		if (F.Id == U.Family) return &F;
	return nullptr;
}

FitResult Fits(const Upgrade& U, const std::string& Kind, const Points& P, bool bHasEngine, const Json* Sim)
{
	using namespace UpgradesDetail;
	FitResult R;
	if (!U.Home.empty() && std::find(U.Home.begin(), U.Home.end(), Kind) == U.Home.end())
	{
		R.Why = "only for ";
		for (size_t I = 0; I < U.Home.size(); ++I) R.Why += (I ? ", " : "") + U.Home[I];
		return R;
	}
	if (std::find(U.NotOn.begin(), U.NotOn.end(), Kind) != U.NotOn.end())
	{
		R.Why = U.NotOnWhy;
		return R;
	}
	if (U.Needs == "engine" && !bHasEngine)
	{
		R.Why = "she has no engine to drive it";
		return R;
	}
	std::vector<const Point*> C = P.OfType(U.Point);
	// (Her axles and wheels, one point each, first to last: "front", "rear" (her last), "rears" (all
	// but her first), "all" (every one, its weight shared among them), or "" (the first that is there).)
	const bool bAxled = U.Point == "axle" || U.Point == "wheel";
	if (bAxled && !C.empty())
	{
		if (U.Axle == "rear") C = {C.back()};
		else if (U.Axle == "front") C = {C.front()};
		else if (U.Axle == "rears") C.erase(C.begin());
		else if (U.Axle != "all") C = {C.front()};
	}
	if (C.empty())
	{
		static const char* Types[][2] = {{"front", "front bumper"}, {"rear", "chassis rear"}, {"bay", "engine bay"}, {"under", "underside"}, {"pto", "power take-off"}, {"wheel", "wheel"},
			{"axle", "axle"}, {"nose", "blade mounts"}, {"tail", "spade mounts"}, {"cover", "bed sides"}, {"cage", "cab inside"}, {"tracks", "tracks"}};
		std::string Name = U.Point;
		for (auto& T : Types)
			if (U.Point == T[0]) Name = T[1];
		if (bAxled && U.Axle == "rears") Name = "rear " + Name;
		if (U.Point == "wheel") Name += "s";
		R.Why = "she has no " + Name + " to bolt it to";
		return R;
	}
	const double Each = bAxled && (U.Axle == "all" || U.Axle == "rears") ? U.Mass / double(C.size()) : U.Mass;
	for (const Point* At : C)
	{
		for (int I = 0; I < 3; ++I)
			if (U.Size[I] > At->Size[I] + 1e-6)
			{
				R.Why = "too big for her " + At->Label;
				return R;
			}
		if (Each > At->StrengthKg + 1e-6)
		{
			R.Why = "too heavy for her " + At->Label + " (" + Kg(Each) + " kg; it takes " + Kg(At->StrengthKg) + " kg)";
			return R;
		}
		for (int I = 0; I < 3; ++I)
			if (std::fabs(U.Offset[I]) + U.Size[I] / 2 > At->Size[I] / 2 + 1e-6)
			{
				R.Why = "no room for it on her " + At->Label;
				return R;
			}
	}
	if (std::find(P.NoRoom.begin(), P.NoRoom.end(), U.Id) != P.NoRoom.end())
	{
		// (The tool found her own parts in its way at every place it tried: Docs/VehicleUpgrades.md.)
		R.Why = "no room for it on her " + C.front()->Label;
		return R;
	}
	// (One that only sets what she has already would do nothing on her: a front locker on a truck whose
	// lock is both ends. Nothing on sale is for show.)
	if (Sim && !U.Edits.empty())
	{
		bool bSame = true;
		Json Copy = *Sim;
		for (const Edit& E : U.Edits)
		{
			const Json* N = E.Op == Edit::EOp::Set ? UpgradesDetail::At(Copy, E.Path) : nullptr;
			const double Now = !N ? 0 : N->T == Json::Type::Bool ? (N->B ? 1.0 : 0.0) : N->N;
			bSame = bSame && N && (N->IsNumber() || N->T == Json::Type::Bool) && Now == E.Value;
		}
		if (bSame)
		{
			R.Why = "she has that already";
			return R;
		}
	}
	R.At = C.front();
	return R;
}

bool Overlap(const Upgrade& A, const Upgrade& B)
{
	// (A wheel's upgrades ride it, a tread and a chain on the same tyre: never two at once but by slot.)
	if (A.Point != B.Point || A.Point == "wheel" || (A.Point == "axle" && A.Axle != B.Axle)) return false;
	if (!A.Slot.empty() && A.Slot == B.Slot) return false;   // (never both on her)
	// (One standing apart in pieces takes only its pieces' boxes.)
	const auto Pieces = [](const Upgrade& U) {
		if (!U.Boxes.empty()) return U.Boxes;
		Upgrade::Box One;
		for (int I = 0; I < 3; ++I) One.Offset[I] = U.Offset[I], One.Size[I] = U.Size[I];
		return std::vector<Upgrade::Box>{One};
	};
	bool bMeet = false;
	for (const Upgrade::Box& PA : Pieces(A))
		for (const Upgrade::Box& PB : Pieces(B))
		{
			bool bAll = true;
			for (int I = 0; I < 3; ++I)
				if (std::fabs(PA.Offset[I] - PB.Offset[I]) >= (PA.Size[I] + PB.Size[I]) / 2 - 1e-6) bAll = false;
			bMeet = bMeet || bAll;
		}
	if (!bMeet) return false;
	// (A ring round the rim of its box, V5's spotlight ring: one wholly inside its open middle is clear of it.)
	const auto Inside = [](const Upgrade& R, const Upgrade& O) {
		if (R.Rim <= 0) return false;
		for (int I : {0, 2})
			if (std::fabs(O.Offset[I] - R.Offset[I]) + O.Size[I] / 2 > R.Size[I] / 2 - R.Rim + 1e-6) return false;
		return true;
	};
	return !Inside(A, B) && !Inside(B, A);
}

double PeakKw(const Json& Sim)
{
	const Json* E = Sim.Get("engine");
	if (!E) return 0;
	const Json* C = E->Get("torqueCurve");
	const double Most = E->Num("maxRpm");
	double Best = 0;
	if (C && C->IsArray())
		for (const Json& Pt : C->A)
		{
			const double Rpm = Pt.At(0), Nm = Pt.At(1);
			if (Rpm <= Most) Best = std::max(Best, Nm * Rpm * 2.0 * 3.14159265358979323846 / 60.0 / 1000.0);
		}
	return Best;
}

double Allowance(const Tuning& Tune, const Json* Sim, double Mass)
{
	// (Rounded to the kg, as the tool writes it.)
	if (Sim)
	{
		const Json* Tr = Sim->Get("trailer");
		const bool bTrailer = Tr && !Tr->IsNull() && !(Tr->T == Json::Type::Bool && !Tr->B);
		const double Kw = PeakKw(*Sim);
		if (!bTrailer && Kw > 0) return std::round(Tune.KgPerKw * Kw);
	}
	return std::round(Tune.TrailerShare * Mass);
}

bool Forbidden(const std::string& Path)
{
	static const char* Roots[] = {"id", "name", "mass", "com", "inertia", "axles", "wheel", "track", "trailer", "body"};
	const std::string Root = Path.substr(0, Path.find('.'));
	// (Her tracks' plates can be widened, which spreads her weight: wide tracks. The rest of them is her build.)
	if (Path == "track.width" || Path == "track.spread" || Path == "track.sideMu") return false;
	for (const char* R : Roots)
		if (Root == R) return true;
	return false;
}

bool ApplyEdits(Json& Tuning, const Upgrade& U, double Scale, std::string* Error)
{
	using namespace UpgradesDetail;
	Scale = std::clamp(Scale, 0.0, 1.0);
	for (const Edit& E : U.Edits)
	{
		if (Forbidden(E.Path))
		{
			if (Error) *Error = U.Id + ": " + E.Path + " is what she is built as, not for an upgrade to change";
			return false;
		}
		// (A Set worn past half changes nothing, so makes nothing either: the kit stops working.)
		if (E.Op == Edit::EOp::Set && Scale < 0.5) continue;
		Json* N = At(Tuning, E.Path, E.Op != Edit::EOp::Mul);
		if (N && N->T == Json::Type::Bool && E.Op == Edit::EOp::Set)
		{
			// (A switch she has or hasn't: "diffLock.front" set 1, a lock at both ends.)
			N->B = E.Value != 0;
			continue;
		}
		if (!N || !N->IsNumber())
		{
			if (Error) *Error = U.Id + ": " + E.Path + " is not a number in her tuning";
			return false;
		}
		switch (E.Op)
		{
		case Edit::EOp::Add: N->N += E.Value * Scale; break;
		case Edit::EOp::Mul: N->N *= 1.0 + (E.Value - 1.0) * Scale; break;
		case Edit::EOp::Set: if (Scale >= 0.5) N->N = E.Value; break;
		}
	}
	return true;
}

double Wear(double Holes, double Bend)
{
	return std::clamp(std::max(Holes, Bend), 0.0, 1.0);
}

double EffectOf(const Tuning& Tune, double W)
{
	const double Over = std::clamp((W - Tune.WearFrom) / std::max(1e-6, 1.0 - Tune.WearFrom), 0.0, 1.0);
	const double Step = Tune.WearStep > 0 ? Tune.WearStep : 0.05;
	// (Worn in steps: the truck's own tuning is made again only when it moves a step.)
	return std::clamp(1.0 - std::ceil(Over / Step - 1e-9) * Step, 0.0, 1.0);
}

std::string Arrival(const Book& B, const std::vector<std::string>& OnHer, double Age, uint32_t Seed)
{
	if (Age < B.Tune.ArrivalFromAge || OnHer.empty()) return std::string();
	// (A small hash of the seed: the same truck always arrives the same.)
	uint32_t H = Seed * 2654435761u;
	H ^= H >> 15;
	H *= 2246822519u;
	H ^= H >> 13;
	const double Roll = double(H % 100000u) / 100000.0;
	if (Roll >= B.Tune.ArrivalChance) return std::string();
	std::vector<std::string> Ids = OnHer;
	std::sort(Ids.begin(), Ids.end());
	return Ids[(H / 100000u) % Ids.size()];
}

std::string Signature(Fitted F)
{
	std::sort(F.begin(), F.end());
	std::string S;
	char B[24];
	for (const auto& E : F)
	{
		std::snprintf(B, sizeof B, "=%.3f;", E.second);
		S += E.first + B;
	}
	return S;
}
Fitted Working(const Book& B, Fitted F)
{
	// (A need of a need: the compressor needs nothing, but go round until nothing more changes.)
	for (bool bChanged = true; bChanged;)
	{
		bChanged = false;
		for (auto& E : F)
		{
			const Upgrade* U = B.Find(E.first);
			if (!U || U->Requires.empty() || E.second <= 0) continue;
			bool bHas = false;
			for (const auto& O : F)
				if (O.first == U->Requires && O.second > 0) bHas = true;
			if (!bHas)
			{
				E.second = 0;
				bChanged = true;
			}
		}
	}
	return F;
}

std::string Lacks(const Book& B, const Upgrade& U, const Fitted& F)
{
	if (U.Requires.empty()) return std::string();
	for (const auto& O : F)
		if (O.first == U.Requires && O.second > 0) return std::string();
	const Upgrade* Need = B.Find(U.Requires);
	std::string Name = Need ? Need->Label : U.Requires;
	if (!Name.empty()) Name[0] = char(std::tolower((unsigned char)Name[0]));
	const char V = Name.empty() ? 'x' : Name[0];
	const bool bAn = V == 'a' || V == 'e' || V == 'i' || V == 'o' || V == 'u';
	return std::string("needs ") + (bAn ? "an " : "a ") + Name + " on her to work";
}
} // namespace DeadIronVehicleUpgrades
