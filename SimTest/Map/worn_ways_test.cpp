// The ways as years of traffic wore them (Source/DeadIron/Sim/Map/WornWays, Docs/Ground.md "Worn ways"): every
// track and road on the estate starts with several wheel lines worn into troughs, a crown, gulleys on the slopes,
// potholes; none in the yard, on bridges or in fords; the same on every machine; and a truck on them rides
// bumpier than on a smooth way, less so when it's really wet. Run from the repository root (ctest does).
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "Ground/DigMap.h"
#include "Map/EstateGround.h"
#include "Vehicle/SimJson.h"
#include "Weather/EstateWeather.h"
#include "Wet/Puddle.h"
#include "Wet/WetTracks.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"
#include "simtest.h"

using namespace DeadIronSim;

namespace
{
const char* Dir = "Data/Maps/Estate";

double Median(std::vector<double> V)
{
	if (V.empty()) return 0;
	std::sort(V.begin(), V.end());
	return V[V.size() / 2];
}

struct FFlat : ITerrain
{
	double S = 0.2;
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return S; }
	int Surface(double, double) const override { return SurfaceEarth; }
};
} // namespace

int main()
{
	std::string Err;
	FEstateGround G;
	SIMTEST_CHECK(G.Load(Dir, &Err), ("the estate's ground loads " + Err).c_str());
	Json F;
	SIMTEST_CHECK(Json::ParseFile(std::string(Dir) + "/features.json", F, &Err), "its features read");
	const Json* Ws = F.Get("ways");
	if (!G.IsLoaded() || !Ws) return SimTest::Finish("worn_ways_test");

	SIMTEST_SECTION("The estate's ways start worn: several wheel lines, a crown, gulleys, potholes");
	{
		SIMTEST_CHECK(G.Worn.WayCount() == int(Ws->A.size()), "every way is worn in");
		std::vector<double> Deepest, Steep, Flat;
		int Sections = 0, ThreePlus = 0, Tracks = 0, Crowned = 0;
		double Amp0 = 0, Amp4 = 0;
		int Points = 0;
		for (const Json& W : Ws->A)
		{
			const Json* L = W.Get("line");
			const Json* Y = W.Get("y");
			const bool bTrack = W.Str("kind") == "track";
			const double Half = 0.5 * W.Num("width");
			for (size_t K = 3; L && K + 3 < L->A.size(); K += 6)
			{
				const double Ax = L->A[K - 1].At(0), Az = L->A[K - 1].At(1), Bx = L->A[K + 1].At(0), Bz = L->A[K + 1].At(1);
				const double Len = std::hypot(Bx - Ax, Bz - Az);
				if (Len < 0.5) continue;
				const double Dx = (Bx - Ax) / Len, Dz = (Bz - Az) / Len, X = L->A[K].At(0), Z = L->A[K].At(1);
				// (Its own way at its middle: not where another way crosses or joins it.)
				double Along = 0, Across = 0, H = 0;
				if (!G.Worn.Locate(X, Z, Along, Across, H) || std::fabs(Across) > 0.05 || std::fabs(H - Half) > 1e-9) continue;
				std::vector<double> P;
				for (double C = -Half; C <= Half + 1e-9; C += 0.0625)
				{
					P.push_back(G.Worn.Change(X - Dz * C, Z + Dx * C, 0));
					Amp0 += std::fabs(P.back());
					++Points;
					Amp4 += std::fabs(G.Worn.Change(X - Dz * C, Z + Dx * C, IWornGround::Levels - 1));
				}
				const double Low = *std::min_element(P.begin(), P.end());
				if (Low > -0.005) continue; // (faded out: the yard, a deck, a ford)
				++Sections;
				// Grooves: hollows at least 1.5 cm down with a rise of at least 4 mm between them.
				int Grooves = 0;
				bool bIn = false;
				double Floor = 0;
				for (size_t I = 1; I + 1 < P.size(); ++I)
				{
					if (!bIn && P[I] < -0.015 && P[I] <= P[I - 1] && P[I] <= P[I + 1]) { bIn = true; Floor = P[I]; ++Grooves; }
					else if (bIn) { Floor = std::min(Floor, P[I]); if (P[I] > Floor + 0.004) bIn = false; }
				}
				ThreePlus += Grooves >= 3;
				if (bTrack)
				{
					++Tracks;
					double Top = -1;
					for (size_t I = 0; I < P.size(); ++I)
						if (std::fabs(-Half + I * 0.0625) < 0.5) Top = std::max(Top, P[I]);
					Crowned += Top > 0.01;
				}
				Deepest.push_back(-Low);
				const double Grade = (Y && K + 1 < Y->A.size()) ? std::fabs(Y->A[K + 1].N - Y->A[K - 1].N) / Len : 0;
				(Grade > 0.08 ? Steep : Grade < 0.02 ? Flat : Deepest).push_back(-Low);
			}
		}
		const double Med = Median(Deepest), MedSteep = Median(Steep), MedFlat = Median(Flat);
		std::printf("  %d sections: deepest %.1f cm (median), %.0f%% with 3+ grooves, %.0f%% of tracks crowned; flat %.1f cm, steep %.1f cm (%zu)\n",
			Sections, Med * 100, 100.0 * ThreePlus / std::max(1, Sections), 100.0 * Crowned / std::max(1, Tracks), MedFlat * 100, MedSteep * 100, Steep.size());
		SIMTEST_CHECK(Sections > 1000, "plenty of the ways' length checked");
		SIMTEST_CHECK(Med > 0.05 && Med < 0.16, "worn troughs 5 to 16 cm deep");
		{
			// Varied: firm stretches shallow, soft ones sunk 10 cm or more (0.19.0: "do some at 10cm or more depth").
			int Ten = 0, Shallow = 0;
			for (const double D : Deepest) Ten += D >= 0.10, Shallow += D < 0.06;
			std::printf("  %.0f%% of sections 10 cm or deeper, %.0f%% under 6 cm\n", 100.0 * Ten / std::max<size_t>(1, Deepest.size()), 100.0 * Shallow / std::max<size_t>(1, Deepest.size()));
			SIMTEST_CHECK(Ten * 8 > int(Deepest.size()) && Shallow * 8 > int(Deepest.size()), "the depth varies: some stretches 10 cm or more, some shallow");
		}
		SIMTEST_CHECK(ThreePlus * 2 > Sections, "not just two tracks: most sections have three or more grooves");
		SIMTEST_CHECK(Crowned * 2 > Tracks, "a crown stands between the wheel lines on most of the tracks");
		SIMTEST_CHECK(Steep.size() > 20 && MedSteep > 1.2 * MedFlat, "scoured deeper into gulleys on the slopes");
		std::printf("  mean size of the wear: %.1f cm as worn, %.1f cm waterlogged\n", 100 * Amp0 / std::max(1, Points), 100 * Amp4 / std::max(1, Points));
		SIMTEST_CHECK(Amp4 < 0.85 * Amp0, "really wet, the ridges slump and the troughs silt up");
	}

	SIMTEST_SECTION("Ten vehicles' passes: their own lines and their own tyres' treads, laid in the ground's tread marks");
	{
		// Across each way's middle every 50 m: the prints there (which way each rolled, which tread).
		int Sections = 0, TwoPlus = 0, FourPlus = 0;
		int Seen[IWornGround::TreadPatterns] = {0};
		for (const Json& W : Ws->A)
		{
			const Json* L = W.Get("line");
			const double Half = 0.5 * W.Num("width");
			for (size_t K = 6; L && K + 6 < L->A.size(); K += 12)
			{
				const double Ax = L->A[K - 1].At(0), Az = L->A[K - 1].At(1), Bx = L->A[K + 1].At(0), Bz = L->A[K + 1].At(1);
				const double Len = std::hypot(Bx - Ax, Bz - Az);
				if (Len < 0.5) continue;
				const double Dx = (Bx - Ax) / Len, Dz = (Bz - Az) / Len, X = L->A[K].At(0), Z = L->A[K].At(1);
				double Along = 0, Across = 0, H = 0;
				if (!G.Worn.Locate(X, Z, Along, Across, H) || std::fabs(Across) > 0.05 || std::fabs(H - Half) > 1e-9) continue;
				std::vector<int> Kinds;
				int Last = -99;
				for (double C = -Half; C <= Half; C += 0.04)
				{
					IWornGround::FTreadPrint Pr[2];
					const int Key = G.Worn.PrintsAt(X - Dz * C, Z + Dx * C, 0.0, Pr, 1) ? Pr[0].Pattern * 2 + (Pr[0].Hx * Dx + Pr[0].Hz * Dz > 0 ? 1 : 0) : -1;
					if (Key >= 0 && Key != Last && std::find(Kinds.begin(), Kinds.end(), Key) == Kinds.end()) Kinds.push_back(Key);
					if (Key >= 0) ++Seen[Key / 2];
					Last = Key;
				}
				if (Kinds.empty()) continue;
				++Sections;
				TwoPlus += Kinds.size() >= 2;
				FourPlus += Kinds.size() >= 4;
			}
		}
		int Patterns = 0;
		for (const int N : Seen) Patterns += N > 0;
		std::printf("  %d sections: %.0f%% show 2+ different prints across, %.0f%% 4+; %d tread patterns on the estate\n", Sections,
			100.0 * TwoPlus / std::max(1, Sections), 100.0 * FourPlus / std::max(1, Sections), Patterns);
		SIMTEST_CHECK(Sections > 500, "prints across most of the ways");
		SIMTEST_CHECK(TwoPlus * 10 > Sections * 8, "not one truck: most cross-sections show prints of different tyres or ways");
		SIMTEST_CHECK(FourPlus * 4 > Sections, "and many show four or more");
		SIMTEST_CHECK(Patterns == IWornGround::TreadPatterns, "every tread pattern is out there");
		// Where ways join, the traffic turned: prints curving round the corner, crossing the others.
		int Turned = 0, Crossed = 0, AtJoins = 0;
		std::printf("  %d turns worn in where ways join\n", G.Worn.TurnCount());
		SIMTEST_CHECK(G.Worn.TurnCount() > 50, "the traffic's turns are worn in where ways join");
		for (const Json& W : Ws->A)
		{
			const Json* L = W.Get("line");
			if (!L || L->A.size() < 3) continue;
			const double Ex = L->A.back().At(0), Ez = L->A.back().At(1);
			bool bAny = false, bCross = false;
			for (double Dx = -10; Dx <= 10; Dx += 0.5)
				for (double Dz = -10; Dz <= 10; Dz += 0.5)
				{
					IWornGround::FTreadPrint Pr[2];
					const int N = G.Worn.PrintsAt(Ex + Dx, Ez + Dz, 0.0, Pr, 2);
					if (N == 0) continue;
					bAny = true;
					if (N == 2 && std::fabs(Pr[0].Hx * Pr[1].Hx + Pr[0].Hz * Pr[1].Hz) < 0.94) bCross = true;   // (20 degrees or more apart)
				}
			AtJoins += 1;
			Turned += bAny;
			Crossed += bCross;
		}
		std::printf("  at %d of %d way ends, prints cross at 20 degrees or more\n", Crossed, AtJoins);
		SIMTEST_CHECK(Crossed * 4 > AtJoins, "at many joins the prints curve across one another");
		{
			// Along the way's middle, on the straight, the prints run with the way (the person: "ours should run
			// along the road").
			int Along = 0, All = 0;
			for (const Json& W : Ws->A)
			{
				const Json* L = W.Get("line");
				for (size_t K = 10; L && K + 10 < L->A.size(); K += 10)
				{
					const double Ax = L->A[K - 1].At(0), Az = L->A[K - 1].At(1), Bx = L->A[K + 1].At(0), Bz = L->A[K + 1].At(1);
					const double Len = std::hypot(Bx - Ax, Bz - Az);
					if (Len < 0.5) continue;
					for (double C = -1.5; C <= 1.5; C += 0.1)
					{
						IWornGround::FTreadPrint Pr[1];
						const double X = L->A[K].At(0) - (Bz - Az) / Len * C, Z = L->A[K].At(1) + (Bx - Ax) / Len * C;
						if (!G.Worn.PrintsAt(X, Z, 0.0, Pr, 1) || G.Worn.TurnCount() < 0) continue;
						++All;
						Along += std::fabs(Pr[0].Hx * (Bx - Ax) / Len + Pr[0].Hz * (Bz - Az) / Len) > 0.97;
					}
				}
			}
			std::printf("  %.0f%% of prints on the ways' straights run within 14 degrees of the way\n", 100.0 * Along / std::max(1, All));
			SIMTEST_CHECK(All > 1000 && Along * 10 > All * 9, "on the open way the tracks run along it");
		}
		// The ground's tread marks take them as cells come into view, two a cell, as codes (a live tyre's over them).
		FWetTracks Tracks;
		Tracks.SetWorn(&G.Worn);
		const Json& P0 = Ws->A[0].Get("line")->A[20];
		Tracks.Follow(P0.At(0), P0.At(1));
		const int N = Tracks.Size();
		int Worn = 0, Two = 0, Odd = 0;
		for (int Y = 0; Y < N; ++Y)
			for (int X = 0; X < N; ++X)
			{
				FWetTracks::FPrintBits B;
				if (Tracks.PrintAt(X, Y, 0) == 0.0f) continue;
				++Worn;
				Two += Tracks.PrintAt(X, Y, 1) != 0.0f;
				for (int Sl = 0; Sl < 2; ++Sl)
				{
					const float Cd = Tracks.PrintAt(X, Y, Sl);
					if (Cd == 0.0f) continue;
					Odd += !(FWetTracks::DecodePrint(Cd, B) && B.Half > 0 && B.Pattern < IWornGround::TreadPatterns && float(int64_t(Cd)) == Cd);
				}
			}
		std::printf("  %d of %d tread-mark cells round the first way carry its old prints, %d of them two\n", Worn, N * N, Two);
		SIMTEST_CHECK(Worn > 1000 && Odd == 0, "the tread marks carry the ways' prints as whole-number codes");
		SIMTEST_CHECK(Two * 5 > Worn, "where tracks overlap, both prints are kept");
		{
			// A code comes back as it went (the material decodes it the same way).
			const float Cd = FWetTracks::PrintCode(std::cos(1.0), std::sin(1.0), -0.13, 0.27, 1, 3);
			FWetTracks::FPrintBits B;
			const bool bOk = FWetTracks::DecodePrint(Cd, B);
			SIMTEST_CHECK(bOk && B.Dir == 11 && B.Pattern == 1 && B.Off == 31 - 7 && B.Half == 27 && B.Deep == 3 && double(Cd) < 16777216.0, "a print's code decodes as it was made");
		}
		const float Under = Tracks.PrintAt(((int(std::floor(P0.At(0) / Tracks.Config().Cell)) % N) + N) % N, ((int(std::floor(P0.At(1) / Tracks.Config().Cell)) % N) + N) % N, 0);
		Tracks.Head(P0.At(0), P0.At(1), 0.3, 0.12, 1.0, 0.0);
		const int Ti = ((int(std::floor(P0.At(0) / Tracks.Config().Cell)) % N) + N) % N, Tj = ((int(std::floor(P0.At(1) / Tracks.Config().Cell)) % N) + N) % N;
		FWetTracks::FPrintBits Lb;
		SIMTEST_CHECK(FWetTracks::DecodePrint(Tracks.PrintAt(Ti, Tj, 0), Lb) && FWetTracks::IsLive(Lb) && Lb.Pattern == FWetTracks::LivePattern && Lb.Half == 12 && Lb.Dir == 0 &&
			Tracks.PrintAt(Ti, Tj, 1) == Under, "a live tyre prints over them, the print it covers kept under it");
		// Its print carries its own line: the cell's middle is where the tyre's middle runs from (18 Dec: whole-cell
		// live prints cut lugs into the rut's walls and berms past the tyre's sides, fins of mud round the wheels).
		const double Cell = Tracks.Config().Cell;
		const double Mz = (std::floor(P0.At(1) / Cell) + 0.5) * Cell;
		SIMTEST_CHECK(std::abs((Lb.Off - 31) * 0.02 - (P0.At(1) - Mz)) <= 0.011, "a live print's line is its tyre's middle, not the cell's");
		// A cell its tread doesn't reach (more than half a cell's diagonal past the tread's side) is left alone.
		{
			FWetTracks Lone;
			Lone.Follow(10.0, 10.0);
			Lone.Head(10.0, 10.0, 0.6, 0.1, 1.0, 0.0);
			const int Nl = Lone.Size();
			int Far = 0, Near = 0;
			for (int J = -4; J <= 4; ++J)
			{
				const int Ty = ((int(std::floor(10.0 / Cell)) + J) % Nl + Nl) % Nl, Tx = (int(std::floor(10.0 / Cell)) % Nl + Nl) % Nl;
				const double Dz = std::abs((std::floor(10.0 / Cell) + J + 0.5) * Cell - 10.0);
				const bool bHas = Lone.PrintAt(Tx, Ty, 0) != 0.0f;
				if (Dz > 0.1 + 0.7072 * Cell) Far += bHas;
				else Near += bHas;
			}
			SIMTEST_CHECK(Far == 0 && Near > 0, "a live print only over the cells its tread reaches");
		}
	}

	SIMTEST_SECTION("None off the ways, in the yard, on the bridges or in the fords; the same on every machine");
	{
		const Json* Start = F.Get("start");
		SIMTEST_CHECK(Start && G.Worn.Change(Start->Num("x"), Start->Num("z"), 0) == 0, "the yard is as laid");
		bool bDecks = true, bFords = true;
		if (const Json* Bs = F.Get("bridges"))
			for (const Json& B : Bs->A) bDecks = bDecks && G.Worn.Change(B.Num("x"), B.Num("z"), 0) == 0;
		if (const Json* Fs = F.Get("fords"))
			for (const Json& Fd : Fs->A) bFords = bFords && G.Worn.Change(Fd.Num("x"), Fd.Num("z"), 0) == 0;
		SIMTEST_CHECK(bDecks, "no wear on a bridge's deck");
		SIMTEST_CHECK(bFords, "none in a ford");
		const Json& W0 = Ws->A[0];
		const Json& P = W0.Get("line")->A[10];
		SIMTEST_CHECK(G.Worn.Change(P.At(0) + 15, P.At(1) + 15, 0) == 0 || G.Worn.AnyIn(P.At(0) + 14, P.At(1) + 14, P.At(0) + 16, P.At(1) + 16), "off the way, the land as it was");
		FWornWays Again;
		SIMTEST_CHECK(Again.Load(std::string(Dir) + "/features.json", G), "built again from the file");
		bool bSame = true;
		const Json& L = *Ws->A[5].Get("line");
		for (size_t K = 0; K < L.A.size(); ++K)
			for (double C = -2; C <= 2; C += 0.3) bSame = bSame && Again.Change(L.A[K].At(0) + C, L.A[K].At(1) - C, 2) == G.Worn.Change(L.A[K].At(0) + C, L.A[K].At(1) - C, 2);
		SIMTEST_CHECK(bSame, "point for point the same (no randomness but the ways' own ids)");
		// Its cost: what the drawing and the trucks' ground pay for it.
		int N = 0;
		double Sum = 0;
		const auto T0 = std::chrono::steady_clock::now();
		for (const Json& W : Ws->A)
			for (const Json& Pt : W.Get("line")->A)
				for (double C = -2; C <= 2; C += 0.25, ++N) Sum += G.Worn.Change(Pt.At(0) + C, Pt.At(1), 0);
		const double Ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - T0).count() / N;
		std::printf("  %.0f ns a point on the ways (%d points, %.1f)\n", Ns, N, Sum);
		SIMTEST_CHECK(Ns < 3000, "under 3 us a point");
	}

	SIMTEST_SECTION("Puddles: after hours of rain water stands in the ways' ruts, in patches, and drains away after");
	{
		// Patches of way, 4 m square, all over the estate: how much of each is under water, as the rut picture and
		// the ground's materials work it out (RutPatch.cpp, Tools/ue_build_ground.py).
		constexpr int N = 32, R = Puddle::Reach, Pn = N + 2 * R;
		const double Cell = 0.125;
		const FEstateSurvey Survey(G);
		struct FPatch { double X, Z, Grade; bool bLevel; };
		std::vector<FPatch> Places;
		for (const Json& W : Ws->A)
		{
			const Json* L = W.Get("line");
			for (size_t K = 3; L && K + 3 < L->A.size(); K += 9)
			{
				const double X = L->A[K].At(0), Z = L->A[K].At(1), Gr = Survey.Grade(X, Z);
				Places.push_back({X, Z, Gr, Gr < 0.04});
			}
		}
		struct FSeen { double Level = 0, Slope = 0, Share = 0, Most = 0, Deepest = 0; };
		auto See = [&](double Open, double Rain) {
			FDigMap Map;
			Map.SetWorn(&G.Worn);
			Map.SetWornWet(FDigMap::WornLevelOf(Open, 0));
			const double Fill = Puddle::Fill(Open, Rain), Soaked = Puddle::Soaked(WetLookOf(Open));
			FSeen S;
			std::vector<float> Pad(Pn * Pn), Hol(N * N);
			int Lv = 0, Sl = 0, With = 0;
			for (const FPatch& P : Places)
			{
				const int I0 = int(std::floor(P.X / Cell)) - N / 2, J0 = int(std::floor(P.Z / Cell)) - N / 2;
				Map.SampleChange(I0 - R, J0 - R, Pn, Pn, Pad.data());
				Puddle::Hollows(Pad.data(), N, N, Hol.data());
				int Wet = 0;
				for (int J = 0; J < N; ++J)
					for (int I = 0; I < N; ++I)
					{
						const double H = Hol[size_t(J * N + I)];
						if (H <= Puddle::Least) continue;
						const double Px = (I0 + I + 0.5) * Cell, Pz = (J0 + J + 0.5) * Cell;
						const double Holds = Puddle::HoldingOn(Survey.DrySoftness(Px, Pz), Survey.Grade(Px, Pz));
						const double D = Puddle::Depth(Pad[size_t((J + R) * Pn + I + R)], H, Puddle::Held(Holds, Soaked), Fill);
						Wet += Puddle::Look(D) > 0.5;
						S.Deepest = std::max(S.Deepest, D);
					}
				const double Share = double(Wet) / (N * N);
				(P.bLevel ? S.Level : S.Slope) += Share;
				++(P.bLevel ? Lv : Sl);
				With += P.bLevel && Share > 0.02;
				S.Most = std::max(S.Most, Share);
			}
			S.Level /= std::max(1, Lv);
			S.Slope /= std::max(1, Sl);
			S.Share = double(With) / std::max(1, Lv);
			return S;
		};
		// The weather itself, hour by hour: a spell of rain, then dry.
		auto Open = [](EWeatherKind Kind, double Hours, double DryHours) {
			FWeatherState W = NewWeather(1, EWeatherDifficulty::Changeable, EWeatherKind::Dry);
			W.Hours = 0;
			W.Spells = {{Kind, 0.0, Hours}, {EWeatherKind::Dry, Hours, Hours + 100.0}};
			for (int I = 0; I < int((Hours + DryHours) * 60 + 0.5); ++I) StepWeather(W, 1.0 / 60);
			return W.Open;
		};
		auto Say = [&](const char* What, double O, double Rain) {
			const FSeen S = See(O, Rain);
			std::printf("  %-28s wetness %.2f: %4.1f%% of level way under water, %4.1f%% of sloping; %3.0f%% of level places have a puddle; most %.0f%%, deepest %.1f cm\n",
				What, O, 100 * S.Level, 100 * S.Slope, 100 * S.Share, 100 * S.Most, 100 * S.Deepest);
			return S;
		};
		std::printf("  %zu places\n", Places.size());
		const FSeen Usual = Say("as the map was made", 0.35, 0);
		const FSeen Shower = Say("half an hour's heavy rain", Open(EWeatherKind::Heavy, 0.5, 0), 1);
		Say("an hour's heavy rain", Open(EWeatherKind::Heavy, 1, 0), 1);
		const FSeen Two = Say("two hours' heavy rain", Open(EWeatherKind::Heavy, 2, 0), 1);
		const FSeen Four = Say("four hours' heavy rain", Open(EWeatherKind::Heavy, 4, 0), 1);
		const FSeen Steady = Say("four hours' steady rain", Open(EWeatherKind::Steady, 4, 0), 0.45);
		Say("four hours of showers", Open(EWeatherKind::Showers, 4, 0), 0);
		const FSeen After1 = Say("an hour after the four", Open(EWeatherKind::Heavy, 4, 1), 0);
		Say("four hours after", Open(EWeatherKind::Heavy, 4, 4), 0);
		const FSeen After12 = Say("twelve hours after", Open(EWeatherKind::Heavy, 4, 12), 0);
		SIMTEST_CHECK(Usual.Level < 0.01, "on an ordinary day the ways are dry");
		SIMTEST_CHECK(Shower.Level < 0.07, "half an hour's rain mostly drains away");
		SIMTEST_CHECK(Two.Level > 2.5 * Shower.Level && Two.Level > 0.12, "hours of heavy rain fill the ruts");
		SIMTEST_CHECK(Steady.Level > 0.10, "and so do hours of steady rain");
		SIMTEST_CHECK(Four.Level < 0.30 && Two.Level < 0.30, "in patches: never the whole way under water (build 9's mirror ground)");
		SIMTEST_CHECK(Four.Slope < 0.25 * Four.Level, "on a slope it runs off");
		SIMTEST_CHECK(After1.Level > 0.10, "they still stand an hour after the rain");
		SIMTEST_CHECK(After12.Level < 0.03, "and are gone by the next day");
		// What the rut picture pays for it, a point in a hollow (RutPatch.cpp Upload).
		double Sum = 0;
		int Asked = 0;
		const auto T0 = std::chrono::steady_clock::now();
		for (const FPatch& P : Places)
			for (int I = 0; I < 256; ++I, ++Asked)
				Sum += Puddle::HoldingOn(Survey.DrySoftness(P.X + 0.125 * (I & 15), P.Z + 0.125 * (I >> 4)), Survey.Grade(P.X + 0.125 * (I & 15), P.Z + 0.125 * (I >> 4)));
		const double Ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - T0).count() / Asked;
		std::printf("  %.0f ns a point for what it holds (%.1f)\n", Ns, Sum);
		SIMTEST_CHECK(Ns < 1500, "cheap beside the wear itself");
	}

	SIMTEST_SECTION("Driving on them: bumpier than a smooth way, less so really wet; the wheel lines carry her in the wet");
	{
		SimWorld World;
		VehicleSpec Spec;
		const bool L1 = SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err) && VehicleSpec::LoadFile("Data/Sim/Vehicles/ranger.json", Spec, &Err);
		SIMTEST_CHECK(L1, ("the Ranger loads " + Err).c_str());
		Json Fw;
		Json::Parse(R"({"ways":[{"id":"straight","kind":"track","width":4.2,"line":[[0,60],[0,-400]],"y":[0,0]}]})", Fw);
		FEstateGround NoGround;
		FWornWays Worn;
		Worn.Build(Fw, NoGround);
		TruckSim Sim(Spec, World);
		struct FRide { double Far = 0, Shake = 0; };
		auto Ride = [&](bool bWorn, double Soft, int Level) {
			FDigConfig C;
			C.bWork = true;
			C.bDeep = true;
			C.MaxSteps = 600;
			FDigMap Map(C);
			if (bWorn)
			{
				Map.SetWorn(&Worn);
				Map.SetWornWet(Level);
			}
			FFlat Ground;
			Ground.S = Soft;
			TruckState T = Sim.NewTruck("r", 0, 50, 0, Ground);
			double Acc2 = 0, PrevVy = T.Vel.y;
			int N = 0;
			for (int Tick = 0; Tick < 60 * 25; ++Tick)
			{
				T.Master = true;
				T.Starter = !T.Engine.Running && Tick < 240;
				if (Tick > 240) { T.Handbrake = false; T.Gear = 3; T.Range = 1; T.Throttle = 0.6; }
				T.Steer = std::clamp(-0.5 * T.Pos.x, -0.3, 0.3);
				for (int K = 0; K < 4; ++K) Sim.Step(T, 1.0 / 240, Ground, &Map);
				if (Tick > 600) { const double A = (T.Vel.y - PrevVy) * 60; Acc2 += A * A; ++N; }
				PrevVy = T.Vel.y;
			}
			FRide R;
			R.Far = 50 - T.Pos.z;
			R.Shake = std::sqrt(Acc2 / std::max(1, N));
			return R;
		};
		if (L1)
		{
			// Dry: a track's own soil (0.2); really wet: a track soaked to 0.5 (FEstateGround::WetSoftness at ~0.9 wetness).
			const FRide Smooth = Ride(false, 0.2, 0), Dry = Ride(true, 0.2, 0), Wet = Ride(true, 0.5, IWornGround::Levels - 1), SmoothWet = Ride(false, 0.5, 0);
			std::printf("  smooth dry %.0f m shake %.2f m/s2; worn dry %.0f m shake %.2f; worn really wet %.0f m shake %.2f; smooth wet %.0f m\n",
				Smooth.Far, Smooth.Shake, Dry.Far, Dry.Shake, Wet.Far, Wet.Shake, SmoothWet.Far);
			SIMTEST_CHECK(Dry.Shake > 2.5 * Smooth.Shake, "the worn way shakes her far more than a smooth one");
			SIMTEST_CHECK(Dry.Far > 0.9 * Smooth.Far, "but she makes her way along it all the same");
			SIMTEST_CHECK(Wet.Shake < 0.85 * Dry.Shake, "really wet, it is less bumpy");
			SIMTEST_CHECK(Wet.Far > 40, "and the pressed wheel lines carry her where the soaked way would bog her");
		}
	}
	return SimTest::Finish("worn_ways_test");
}
