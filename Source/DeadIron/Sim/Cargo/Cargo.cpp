#include "Cargo/Cargo.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronCargo
{
using DeadIronSim::Json;
constexpr double Pi = 3.14159265358979323846;

bool Tuning::LoadFile(const std::string& Path, std::string* Error)
{
	Json J;
	if (!Json::ParseFile(Path, J, Error)) return false;
	Overhang = J.Num("overhang", Overhang);
	Tail = J.Num("tail", Tail);
	Gap = J.Num("gap", Gap);
	Step = J.Num("step", Step);
	TurnCost = J.Num("turnCost", TurnCost);
	High = J.Num("high", High);
	Held = J.Num("held", Held);
	Even = J.Num("even", Even);
	LiftCost = J.Num("liftCost", LiftCost);
	SquareCost = J.Num("squareCost", SquareCost);
	Nest = J.Num("nest", Nest);
	Edge = J.Num("edge", Edge);
	if (const Json* N = J.Get("nests"))
	{
		Nests.clear();
		for (const Json& E : N->A) Nests.push_back(E.S);
	}
	if (Step <= 0)
	{
		if (Error) *Error = Path + ": step must be above 0";
		return false;
	}
	return true;
}

std::string NestOf(const std::string& Kind, const std::string& Place, const Tuning& Tu)
{
	std::string Name = Place;
	if (!Name.empty() && (Name.back() == 'L' || Name.back() == 'R')) Name.pop_back();
	return std::find(Tu.Nests.begin(), Tu.Nests.end(), Name) != Tu.Nests.end() ? Kind + "|" + Name : std::string();
}

Room Footprint(const Shape& S, double X, double Z, double Yaw)
{
	const double c = std::cos(Yaw), s = std::sin(Yaw);
	Room Out;
	bool bFirst = true;
	for (const double px : {-S.HX, S.HX})
		for (const double pz : {-S.HZ, S.HZ})
		{
			// (Turned about her up by Yaw, as Dead Iron's drawing turns it.)
			const double rx = X + px * c + pz * s;
			const double rz = Z - px * s + pz * c;
			if (bFirst) Out = {rx, rx, rz, rz};
			else Out = {std::min(Out.X0, rx), std::max(Out.X1, rx), std::min(Out.Z0, rz), std::max(Out.Z1, rz)};
			bFirst = false;
		}
	return Out;
}

namespace CargoDetail
{
bool Overlaps(const Room& a, const Room& b, double Gap) { return a.X0 < b.X1 + Gap && b.X0 < a.X1 + Gap && a.Z0 < b.Z1 + Gap && b.Z0 < a.Z1 + Gap; }

double Area(const Room& r) { return (r.X1 - r.X0) * (r.Z1 - r.Z0); }

double Common(const Room& a, const Room& b)
{
	return std::max(0.0, std::min(a.X1, b.X1) - std::max(a.X0, b.X0)) * std::max(0.0, std::min(a.Z1, b.Z1) - std::max(a.Z0, b.Z0));
}

// A part on her floor as something to stack on.
struct Pile
{
	Room R;
	double Lift = 0, Top = 0;
	std::string Fam;
};

// Where a part H tall rests on what is under it: on the highest top; on a shell it nests in (all of the
// highest under it its own family), sunk into it all but Nest of its height.
double RestOn(const std::string& Fam, double H, const std::vector<const Pile*>& Under, const Tuning& Tu)
{
	if (Under.empty()) return 0;
	double Top = 0;
	for (const Pile* u : Under) Top = std::max(Top, u->Top);
	bool bAllFam = !Fam.empty();
	for (const Pile* u : Under)
		if (u->Top > Top - Tu.Even && u->Fam != Fam) bAllFam = false;
	if (bAllFam) return std::max(0.0, Top - H * (1 - Tu.Nest));
	return Top;
}

// The highest it may stand: her floor's stack limit, or her roof.
double Ceiling(const Floor& F, const Tuning& Tu)
{
	const double High = F.High > 0 ? F.High : Tu.High;
	return F.Top > F.Y ? std::min(High, F.Top - F.Y) : High;
}

// The grip's bounds for a part to lie wholly on her floor (a little over the edge allowed, more over her tail).
bool Bounds(const Floor& F, const Room& Here, const Tuning& Tu, double Lo[2], double Hi[2])
{
	Lo[0] = -F.X - Here.X0 - Tu.Overhang;
	Lo[1] = F.Z0 - Here.Z0 - Tu.Overhang;
	Hi[0] = F.X - Here.X1 + Tu.Overhang;
	// (A trailer's box has doors at her tail, so nothing sticks out of her: a roofed floor has no tail.)
	Hi[1] = F.Z1 - Here.Z1 + (F.Top > F.Y ? Tu.Overhang : Tu.Tail);
	return Lo[0] <= Hi[0] && Lo[1] <= Hi[1];
}

std::optional<Spot> StackFor(const Floor& F, const Shape& S, const std::vector<Pile>& Stack, const std::vector<Room>& Fixed, double X, double Z, double Yaw,
							 const Tuning& Tu, bool bNestOnly)
{
	struct Best
	{
		Spot At;
		double D;
	};
	std::optional<Best> B;
	const double Most = Ceiling(F, Tu);
	for (const double Turn : {0.0, Pi / 2})
	{
		const double y = Yaw + Turn;
		const Room Here = Footprint(S, 0, 0, y);
		double Lo[2], Hi[2];
		if (!Bounds(F, Here, Tu, Lo, Hi)) continue;
		// (The places on a grid over her floor; and, for a shell, lined up on each of its family already
		// there, corner to corner: the grid can miss the one spot it nests in.)
		std::vector<std::pair<double, double>> Spots;
		for (double px = Lo[0]; px <= Hi[0] + 1e-6; px += Tu.Step)
			for (double pz = Lo[1]; pz <= Hi[1] + 1e-6; pz += Tu.Step) Spots.push_back({px, pz});
		if (!S.Nest.empty())
			for (const Pile& o : Stack)
			{
				if (o.Fam != S.Nest) continue;
				for (const auto& P : {std::make_pair(o.R.X0 - Here.X0, o.R.Z0 - Here.Z0), std::make_pair(o.R.X1 - Here.X1, o.R.Z1 - Here.Z1)})
					if (P.first >= Lo[0] - 1e-6 && P.first <= Hi[0] + 1e-6 && P.second >= Lo[1] - 1e-6 && P.second <= Hi[1] + 1e-6) Spots.push_back(P);
			}
		for (const auto& [px, pz] : Spots)
		{
			const Room R = Footprint(S, px, pz, y);
			bool bFixed = false;
			for (const Room& o : Fixed) bFixed = bFixed || Overlaps(R, o, Tu.Gap);
			if (bFixed) continue;
			std::vector<const Pile*> Under;
			for (const Pile& o : Stack)
				if (Overlaps(R, o.R, -Tu.Edge)) Under.push_back(&o);
			if (Under.empty()) continue;
			// (Nothing rests on a curved shell, a wing or a door, but one of its own family nested in it.)
			bool bShell = false;
			for (const Pile* o : Under) bShell = bShell || (!o->Fam.empty() && o->Fam != S.Nest);
			if (bShell) continue;
			const double Lift = RestOn(S.Nest, S.H, Under, Tu);
			// (Not slid in under something already resting higher: all it overlaps is under it.)
			bool bUnder = false;
			double TopUnder = 0;
			for (const Pile* o : Under)
			{
				bUnder = bUnder || o->Lift > Lift + 1e-3;
				TopUnder = std::max(TopUnder, o->Top);
			}
			if (bUnder) continue;
			// (Only nested: sunk into its own family, not sat on top of something else.)
			if (bNestOnly && Lift >= TopUnder - 1e-6) continue;
			if (Lift + S.H > Most) continue;
			// (Mostly held up: Held of its footprint or more over what it rests on.)
			const double A = Area(R);
			double Held = 0, InFam = 0;
			for (const Pile* o : Under)
			{
				if (o->Top > Lift - Tu.Even) Held += Common(R, o->R);
				if (o->Fam == S.Nest && !S.Nest.empty()) InFam += Common(R, o->R);
			}
			if (Held < Tu.Held * A) continue;
			if (!bNestOnly) InFam = A;
			const double D = std::hypot(px - X, pz - Z) + (Turn ? Tu.TurnCost : 0) + Lift * Tu.LiftCost + (1 - Held / A) * Tu.SquareCost + (1 - InFam / A) * 2 * Tu.SquareCost;
			if (!B || D < B->D) B = Best{{px, pz, y, Lift}, D};
		}
	}
	if (!B) return std::nullopt;
	return B->At;
}
} // namespace CargoDetail
using namespace CargoDetail;

std::optional<Spot> RoomFor(const Floor& F, const std::vector<Room>& Fixed, const std::vector<Laid>& On, const Shape& S, double X, double Z, double Yaw,
							const Tuning& Tu, bool bSlide)
{
	if (!std::isfinite(X + Z + Yaw) || S.HX <= 0 || S.HZ <= 0) return std::nullopt;
	// Too tall for under her roof, or her stack, even on her floor.
	if (S.H > Ceiling(F, Tu)) return std::nullopt;
	std::vector<Pile> Stack;
	for (const Laid& o : On) Stack.push_back({Footprint(o.S, o.X, o.Z, o.Yaw), o.Lift, o.Lift + o.S.H, o.S.Nest});
	std::vector<Room> Others = Fixed;
	for (const Pile& p : Stack) Others.push_back(p.R);
	// A shell goes into one of its family already there first (a wing in a wing), leaving her floor for the rest.
	if (!S.Nest.empty())
	{
		bool bFam = false;
		for (const Pile& p : Stack) bFam = bFam || p.Fam == S.Nest;
		if (bFam)
			if (std::optional<Spot> N = StackFor(F, S, Stack, Fixed, X, Z, Yaw, Tu, true)) return N;
	}
	struct Best
	{
		double X, Z, Yaw, D;
	};
	std::optional<Best> B;
	auto Clear = [&](const Room& R) {
		for (const Room& o : Others)
			if (Overlaps(R, o, Tu.Gap)) return false;
		return true;
	};
	for (const double Turn : {0.0, Pi / 2})
	{
		const double y = Yaw + Turn;
		const Room Here = Footprint(S, 0, 0, y);
		double Lo[2], Hi[2];
		if (!Bounds(F, Here, Tu, Lo, Hi)) continue;
		// From where it was asked for, outward in rings, the nearest spot clear of the rest.
		const double cx = std::max(Lo[0], std::min(Hi[0], X));
		const double cz = std::max(Lo[1], std::min(Hi[1], Z));
		const double Reach = std::max(Hi[0] - Lo[0], Hi[1] - Lo[1]);
		for (double r = 0; r <= Reach + Tu.Step; r += Tu.Step)
		{
			const int n = std::max(1, int(std::ceil(2 * Pi * r / Tu.Step)));
			for (int k = 0; k < n; k++)
			{
				const double px = std::max(Lo[0], std::min(Hi[0], cx + r * std::cos(2 * Pi * k / n)));
				const double pz = std::max(Lo[1], std::min(Hi[1], cz + r * std::sin(2 * Pi * k / n)));
				const double d = std::hypot(px - X, pz - Z) + (Turn ? Tu.TurnCost : 0);
				if (B && d >= B->D) continue;
				if (!Clear(Footprint(S, px, pz, y))) continue;
				B = Best{px, pz, y, d};
			}
			// (Found in this ring: no nearer one further out.)
			if (B && B->D <= r) break;
		}
	}
	if (!B) return StackFor(F, S, Stack, Fixed, X, Z, Yaw, Tu, false);
	if (!bSlide) return Spot{B->X, B->Z, B->Yaw, 0};
	// Then slid forward, up to the front of her floor or against what is there (as a load in a bed ends
	// up against the cab's end), so the floor fills from the front and leaves room behind.
	const Room Here = Footprint(S, 0, 0, B->Yaw);
	const double Front = F.Z0 - Here.Z0 - Tu.Overhang;
	double gz = B->Z;
	while (gz - Tu.Step / 2 >= Front)
	{
		if (!Clear(Footprint(S, B->X, gz - Tu.Step / 2, B->Yaw))) break;
		gz -= Tu.Step / 2;
	}
	// And over to the side it was nearer (the left from the middle), against her side or what is there:
	// a part in the middle of her bed would leave room each side for nothing.
	const double Side = X > 0 ? 1 : -1;
	const double EdgeX = Side > 0 ? F.X - Here.X1 + Tu.Overhang : -F.X - Here.X0 - Tu.Overhang;
	double gx = B->X;
	while ((EdgeX - gx) * Side >= Tu.Step / 2)
	{
		if (!Clear(Footprint(S, gx + Side * Tu.Step / 2, gz, B->Yaw))) break;
		gx += Side * Tu.Step / 2;
	}
	return Spot{gx, gz, B->Yaw, 0};
}

bool Settle(std::vector<Laid>& On, const Tuning& Tu)
{
	std::vector<size_t> Order(On.size());
	for (size_t i = 0; i < On.size(); i++) Order[i] = i;
	std::sort(Order.begin(), Order.end(), [&On](size_t a, size_t b) { return On[a].Lift != On[b].Lift ? On[a].Lift < On[b].Lift : On[a].Id < On[b].Id; });
	std::vector<Pile> Done;
	bool bChanged = false;
	for (size_t i : Order)
	{
		Laid& o = On[i];
		const Room R = Footprint(o.S, o.X, o.Z, o.Yaw);
		std::vector<const Pile*> Under;
		for (const Pile& d : Done)
			if (Overlaps(R, d.R, -Tu.Edge)) Under.push_back(&d);
		const double Lift = RestOn(o.S.Nest, o.S.H, Under, Tu);
		if (std::fabs(Lift - o.Lift) > 1e-4)
		{
			o.Lift = Lift;
			bChanged = true;
		}
		Done.push_back({R, Lift, Lift + o.S.H, o.S.Nest});
	}
	return bChanged;
}

Weight Weigh(const Floor& F, const std::vector<Laid>& On)
{
	Weight W;
	double mx = 0, my = 0, mz = 0;
	for (const Laid& o : On)
	{
		W.Kg += o.Mass;
		mx += o.Mass * o.X;
		// (Its weight a little above her floor, where it lies.)
		my += o.Mass * (F.Y + o.Lift + std::min(0.2, o.S.H * 0.5));
		mz += o.Mass * o.Z;
	}
	if (W.Kg > 0)
	{
		W.X = mx / W.Kg;
		W.Y = my / W.Kg;
		W.Z = mz / W.Kg;
	}
	return W;
}

StrapEnds StrapAnchors(const StrapSurface* S, double LoadX0, double LoadX1, double LoadBottom, double Reach, double Inset, double Over)
{
	StrapEnds E;
	E.X0 = LoadX0 - Reach;
	E.X1 = LoadX1 + Reach;
	E.Y = LoadBottom;
	if (S)
	{
		// (Never above where the load stands: a surface measured higher than its foot isn't the one it is on.)
		E.Y = std::min(S->Top, LoadBottom);
		E.X0 = std::max(E.X0, S->Lo + Inset);
		E.X1 = std::min(E.X1, S->Hi - Inset);
		// (A load hanging over an edge: hooked just beyond its own edge, still at the surface's height.)
		E.X0 = std::min(E.X0, LoadX0 - Over);
		E.X1 = std::max(E.X1, LoadX1 + Over);
	}
	return E;
}
} // namespace DeadIronCargo
