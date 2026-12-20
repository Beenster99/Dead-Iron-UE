// The map's wildlife (environment plan E7, Docs/Wildlife.md, Tools/map/make_wildlife.py): the estate's
// Wildlife/wildlife.json reads with every kind in it; walking up to a flock, driving at a herd, crossing a grouse moor,
// nothing is ever drawn nearer than its kind's fade (the person: "maybe only seen at distance"); the sheep move off, the
// deer bolt early and stay well clear, the grouse sit unseen, flush and drop out of sight further on, the birds of prey
// are up by day and gone at night, the geese fly over on a winter morning, the midges come on a still July evening and
// not in a January gale, and two machines given the same see the same. Run from the repository root.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>

#include "Map/EstateGround.h"
#include "Wildlife/Wildlife.h"
#include "simtest.h"

using namespace DeadIronSim;

namespace
{
FWildWorld WorldOf(const FEstateGround& G, double Hour = 10.0, int Doy = 172)
{
	FWildWorld W;
	W.Height = [&G](double X, double Z) { return G.Height(X, Z); };
	W.Type = [&G](double X, double Z) { return G.HasTypes() ? G.TypeAt(X, Z) : -1; };
	W.Hour = Hour;
	W.DayOfYear = Doy;
	W.DayLight = (Hour > 6 && Hour < 21) ? 1.0 : 0.0;
	return W;
}

const FWildGroup* First(const FWildlife& L, EWild K, int Least = 1)
{
	for (const FWildGroup& G : L.Groups())
		if (G.Kind == K && G.N >= Least) return &G;
	return nullptr;
}

// The beasts and birds a kind's groups are drawn as.
bool OfKind(EWildModel M, EWild K)
{
	switch (K)
	{
	case EWild::Sheep: return M == EWildModel::Ewe || M == EWildModel::Lamb;
	case EWild::RedDeer: return M == EWildModel::Hind || M == EWildModel::Stag;
	case EWild::RoeDeer: return M == EWildModel::Roe || M == EWildModel::RoeBuck;
	case EWild::Grouse: return M == EWildModel::RedGrouse;
	default: return true;
	}
}

// The nearest anything drawn is to the camera (3D): of a model, of a kind's models, or anything.
double NearestSeen(const FWildlife& L, double X, double Y, double Z, int Model = -1, EWild Kind = EWild::Count)
{
	double Best = 1e9;
	for (const FWildDraw& D : L.Drawn())
		if ((Model < 0 || int(D.Model) == Model) && (Kind == EWild::Count || OfKind(D.Model, Kind)))
			Best = std::min(Best, std::sqrt((D.X - X) * (D.X - X) + (D.Y - Y) * (D.Y - Y) + (D.Z - Z) * (D.Z - Z)));
	return Best;
}

struct FWalk
{
	double MinSeen = 1e9;      // the nearest one of the kind was drawn to the walker
	double MinAnimal = 1e9;    // the nearest an animal of the kind came (drawn or not)
	int MaxDrawn = 0;
};

// A person goes from (x0, z0) to (x1, z1) at Speed, then stands Stay seconds.
FWalk Go(FWildlife& L, const FEstateGround& G, const FWildWorld& W, double X0, double Z0, double X1, double Z1, double Speed,
	EWild Kind, double& Now, double Stay = 30.0, double EyeUp = 1.7)
{
	FWalk R;
	const double Len = std::hypot(X1 - X0, Z1 - Z0);
	const double Dt = 0.05;
	for (double T = 0; T < Len / Speed + Stay; T += Dt, Now += Dt)
	{
		const double F = std::min(1.0, T * Speed / Len);
		FWildObserver P;
		P.X = X0 + (X1 - X0) * F;
		P.Z = Z0 + (Z1 - Z0) * F;
		P.Y = G.Height(P.X, P.Z) + EyeUp;
		P.Speed = F < 1.0 ? Speed : 0.0;
		L.Update(Now, Dt, {P}, W, P.X, P.Y, P.Z);
		R.MinSeen = std::min(R.MinSeen, NearestSeen(L, P.X, P.Y, P.Z, -1, Kind));
		R.MinAnimal = std::min(R.MinAnimal, L.NearestDrawn(P.X, P.Z, Kind));
		R.MaxDrawn = std::max(R.MaxDrawn, int(L.Drawn().size()));
	}
	return R;
}
} // namespace

int main()
{
	SIMTEST_SECTION("The estate's wildlife reads");
	FWildlife L;
	std::string Err;
	const bool Ok = L.Load("Data/Maps/Estate/Wildlife/wildlife.json", &Err);
	SIMTEST_CHECK(Ok, ("Wildlife/wildlife.json reads " + Err).c_str());
	FEstateGround G;
	SIMTEST_CHECK(G.Load("Data/Maps/Estate", &Err), ("the estate's ground loads " + Err).c_str());
	if (!Ok || !G.IsLoaded()) return SimTest::Finish("wildlife_test");
	int Count[size_t(EWild::Count)] = {};
	for (const FWildGroup& Gr : L.Groups()) Count[size_t(Gr.Kind)] += Gr.N;
	for (size_t K = 0; K < size_t(EWild::Count); ++K)
	{
		std::printf("    %-12s %d\n", WildKindName(EWild(K)), Count[K]);
		if (EWild(K) == EWild::CarrionCrow)   // (Kintyre is hoodie country: carrion crows are for the baked maps elsewhere)
		{
			SIMTEST_CHECK(Count[K] == 0, "the estate's crows are hooded crows, not carrion crows");
			continue;
		}
		SIMTEST_CHECK(Count[K] > 0, (std::string("the estate has ") + WildKindName(EWild(K))).c_str());
	}
	SIMTEST_CHECK(L.MidgeSpots().size() > 500, "midge spots along the burns and on the bog");
	SIMTEST_CHECK(!L.Skeins().empty(), "a goose skein's line from roost to field");
	// Homes on their own ground.
	int Wrong = 0, Sheep = 0;
	for (const FWildGroup& Gr : L.Groups())
		if (Gr.Kind == EWild::Sheep)
		{
			++Sheep;
			const int T = G.TypeAt(Gr.X, Gr.Z);
			Wrong += !(T == 1 || T == 2 || T == 15 || T == 14);
		}
	SIMTEST_CHECK(Wrong <= Sheep / 10, "sheep flocks are at home on the pasture and the in-bye tussock");
	const FWildWorld Day = WorldOf(G);

	SIMTEST_SECTION("Walking up to a flock: they move off, and none is drawn near");
	{
		const FWildGroup* S = First(L, EWild::Sheep, 10);
		SIMTEST_CHECK(S != nullptr, "a flock of ten or more");
		if (S)
		{
			FWildlife F;
			F.Load("Data/Maps/Estate/Wildlife/wildlife.json");
			double Now = 1000.0;
			const FWalk R = Go(F, G, Day, S->X - 400.0, S->Z, S->X + 20.0, S->Z, 1.4, EWild::Sheep, Now, 60.0);
			std::printf("    nearest drawn %.1f m, nearest sheep %.1f m, at most %d drawn\n", R.MinSeen, R.MinAnimal, R.MaxDrawn);
			SIMTEST_CHECK(R.MaxDrawn >= 5, "the flock is seen as you come");
			SIMTEST_CHECK(R.MinSeen >= WildRules(EWild::Sheep).FadeNear - 0.01, "nothing drawn nearer than the sheep's fade");
			SIMTEST_CHECK(R.MinAnimal > 25.0, "and the sheep moved off: none nearer than 25 m to someone walking into the flock");
		}
	}

	SIMTEST_SECTION("Driving at a red deer herd: they bolt early and stay well clear");
	{
		const FWildGroup* D = First(L, EWild::RedDeer, 4);
		SIMTEST_CHECK(D != nullptr, "a herd");
		if (D)
		{
			FWildlife F;
			F.Load("Data/Maps/Estate/Wildlife/wildlife.json");
			double Now = 2000.0;
			const FWalk R = Go(F, G, Day, D->X - 1200.0, D->Z - 300.0, D->X + 300.0, D->Z + 60.0, 11.0, EWild::RedDeer, Now, 20.0, 2.5);
			std::printf("    nearest drawn %.1f m, nearest deer %.1f m\n", R.MinSeen, R.MinAnimal);
			SIMTEST_CHECK(R.MinSeen >= WildRules(EWild::RedDeer).FadeNear - 0.01, "no deer drawn nearer than their fade");
			SIMTEST_CHECK(R.MinAnimal > 150.0, "the herd stayed over 150 m from a truck driven at them");
		}
	}

	SIMTEST_SECTION("Crossing a grouse moor: unseen, then a flush away, then down out of sight");
	{
		const FWildGroup* Gs = First(L, EWild::Grouse, 3);
		SIMTEST_CHECK(Gs != nullptr, "a covey");
		if (Gs)
		{
			FWildlife F;
			F.Load("Data/Maps/Estate/Wildlife/wildlife.json");
			double Now = 3000.0;
			// Up to 60 m off: nothing seen.
			FWalk R = Go(F, G, Day, Gs->X - 200.0, Gs->Z, Gs->X - 60.0, Gs->Z, 1.4, EWild::Grouse, Now, 2.0);
			SIMTEST_CHECK(R.MaxDrawn == 0 || NearestSeen(F, Gs->X - 60, G.Height(Gs->X - 60, Gs->Z), Gs->Z, int(EWildModel::RedGrouse)) > 1e8,
				"the covey sits unseen in the heather");
			// On through it: up they go.
			int Up = 0;
			const double Dt = 0.05;
			for (double T = 0; T < 60.0; T += Dt, Now += Dt)
			{
				const double X = Gs->X - 60.0 + std::min(T, 60.0) * 1.4;
				FWildObserver P{X, G.Height(X, Gs->Z) + 1.7, Gs->Z, 1.4};
				F.Update(Now, Dt, {P}, Day, P.X, P.Y, P.Z);
				int N = 0;
				for (const FWildDraw& W : F.Drawn()) N += W.Model == EWildModel::RedGrouse;
				Up = std::max(Up, N);
			}
			std::printf("    %d grouse up at once\n", Up);
			SIMTEST_CHECK(Up >= 2, "the covey flushed");
			// A minute later they are all down again, out of sight, well away.
			const double X = Gs->X + 24.0;
			FWildObserver P{X, G.Height(X, Gs->Z) + 1.7, Gs->Z, 0.0};
			for (int K = 0; K < 1200; ++K, Now += 0.05) F.Update(Now, 0.05, {P}, Day, P.X, P.Y, P.Z);
			int Still = 0;
			for (const FWildDraw& W : F.Drawn()) Still += W.Model == EWildModel::RedGrouse;
			SIMTEST_CHECK(Still == 0, "and dropped back into the heather, unseen");
			double Far = 0;
			for (const FWildlife::FAwake& A : F.Awake())
				if (F.Groups()[size_t(A.Group)].Kind == EWild::Grouse && std::hypot(F.Groups()[size_t(A.Group)].X - Gs->X, F.Groups()[size_t(A.Group)].Z - Gs->Z) < 1.0)
					Far = std::hypot(A.HomeX - Gs->X, A.HomeZ - Gs->Z);
			std::printf("    landed %.0f m on\n", Far);
			SIMTEST_CHECK(Far > 100.0, "over 100 m on from where they rose");
		}
	}

	SIMTEST_SECTION("Birds of prey: up by day, high; gone at night");
	{
		const FWildGroup* B = First(L, EWild::Buzzard);
		SIMTEST_CHECK(B != nullptr, "a buzzard pair's range");
		if (B)
		{
			for (int Night = 0; Night < 2; ++Night)
			{
				FWildlife F;
				F.Load("Data/Maps/Estate/Wildlife/wildlife.json");
				const FWildWorld W = WorldOf(G, Night ? 1.0 : 13.0);
				FWildObserver P{B->X + 400.0, G.Height(B->X + 400.0, B->Z) + 1.7, B->Z, 0.0};
				double Up = 0;
				int Seen = 0;
				for (int K = 0; K < 600; ++K)
				{
					F.Update(4000.0 + K * 0.05, 0.05, {P}, W, P.X, P.Y, P.Z);
					for (const FWildDraw& D : F.Drawn())
						if (D.Model == EWildModel::Buzzard) { ++Seen; Up = std::max(Up, D.Y - G.Height(D.X, D.Z)); }
				}
				if (Night) SIMTEST_CHECK(Seen == 0, "no buzzards up at night");
				else
				{
					std::printf("    buzzards up to %.0f m over the ground\n", Up);
					SIMTEST_CHECK(Seen > 0 && Up > 50.0, "buzzards soaring by day, over 50 m up");
				}
			}
		}
	}

	SIMTEST_SECTION("Geese over on a winter morning");
	{
		FWildlife F;
		F.Load("Data/Maps/Estate/Wildlife/wildlife.json");
		const FWildSkein& S = F.Skeins()[0];
		FWildObserver P{(S.X + S.TX) / 2, G.Height((S.X + S.TX) / 2, (S.Z + S.TZ) / 2) + 1.7, (S.Z + S.TZ) / 2, 0.0};
		int Most = 0;
		double Now = 5000.0;
		for (double H = 6.5; H < 10.5; H += 0.002, Now += 0.4)
		{
			FWildWorld W = WorldOf(G, H, 20);
			F.Update(Now, 0.4, {P}, W, P.X, P.Y, P.Z);
			int N = 0;
			for (const FWildDraw& D : F.Drawn()) N += D.Model == EWildModel::Goose;
			Most = std::max(Most, N);
		}
		std::printf("    up to %d geese in sight\n", Most);
		SIMTEST_CHECK(Most >= 10, "a skein flies over at first light in January");
	}

	SIMTEST_SECTION("Midges: a still July evening, not a January gale");
	{
		FWildWorld W = WorldOf(G, 21.5, 196);
		W.Wind = 0.8; W.Air = 15; W.Humidity = 88; W.DayLight = 0.4;
		const double Bad = FWildlife::MidgeLevel(W);
		FWildWorld Gale = W; Gale.Wind = 9.0;
		FWildWorld Jan = W; Jan.DayOfYear = 15; Jan.Air = 4;
		FWildWorld Rain = W; Rain.Rain01 = 0.6;
		std::printf("    July evening %.2f, windy %.2f, January %.2f, rain %.2f\n", Bad, FWildlife::MidgeLevel(Gale), FWildlife::MidgeLevel(Jan), FWildlife::MidgeLevel(Rain));
		SIMTEST_CHECK(Bad > 0.7, "a still July evening by a burn is bad");
		SIMTEST_CHECK(FWildlife::MidgeLevel(Gale) < 0.05 && FWildlife::MidgeLevel(Jan) < 0.05 && FWildlife::MidgeLevel(Rain) < 0.1,
			"none in a wind, in winter, or in rain");
		std::vector<std::pair<double, double>> Near;
		const auto& M = L.MidgeSpots()[L.MidgeSpots().size() / 2];
		L.MidgesNear(M.first + 10, M.second, 60.0, 4, Near);
		SIMTEST_CHECK(!Near.empty() && std::hypot(Near[0].first - M.first - 10, Near[0].second - M.second) <= 60.0, "the spots near someone, nearest first");
	}

	SIMTEST_SECTION("Two machines see the same");
	{
		FWildlife A, B;
		A.Load("Data/Maps/Estate/Wildlife/wildlife.json");
		B.Load("Data/Maps/Estate/Wildlife/wildlife.json");
		const FWildGroup* S = First(L, EWild::Sheep, 10);
		bool Same = true;
		for (int K = 0; K < 400 && S; ++K)
		{
			FWildObserver P{S->X - 300 + K * 0.5, 0, S->Z, 10.0};
			P.Y = G.Height(P.X, P.Z) + 1.7;
			A.Update(7000.0 + K * 0.05, 0.05, {P}, Day, P.X, P.Y, P.Z);
			B.Update(7000.0 + K * 0.05, 0.05, {P}, Day, P.X, P.Y, P.Z);
			Same &= A.Drawn().size() == B.Drawn().size();
			for (size_t I = 0; Same && I < A.Drawn().size(); ++I)
				Same &= A.Drawn()[I].X == B.Drawn()[I].X && A.Drawn()[I].Pose == B.Drawn()[I].Pose;
		}
		SIMTEST_CHECK(Same, "the same people, the same clock: the same animals in the same places");
	}

	SIMTEST_SECTION("Cheap enough: the busiest place on the map");
	{
		FWildlife F;
		F.Load("Data/Maps/Estate/Wildlife/wildlife.json");
		const FWildGroup* S = First(L, EWild::Sheep, 10);
		FWildObserver P{S->X, G.Height(S->X, S->Z) + 1.7, S->Z, 0.0};
		for (int K = 0; K < 40; ++K) F.Update(8000.0 + K * 0.05, 0.05, {P}, Day, P.X, P.Y, P.Z);
		const auto T0 = std::chrono::steady_clock::now();
		for (int K = 0; K < 200; ++K) F.Update(8002.0 + K * 0.016, 0.016, {P}, Day, P.X, P.Y, P.Z);
		const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count() / 200.0;
		std::printf("    %d groups awake, %d animals, %zu drawn: %.3f ms a frame\n", F.AwakeGroups(), F.AnimalsAwake(), F.Drawn().size(), Ms);
		SIMTEST_CHECK(Ms < 1.5, "under 1.5 ms a frame on the game thread");
	}
	return SimTest::Finish("wildlife_test");
}
