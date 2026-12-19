#include "Director/Sites.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "Vehicle/SimJson.h"

namespace DeadIronDirector
{
namespace
{
constexpr double Pi = 3.14159265358979323846;

// The ground's classes the director cares about (Sim/Map/EstateGround.h EGroundClass).
enum : int
{
	Peat = 2,
	Forest = 3,
	Wood = 4,
	Track = 5,
	Road = 6,
	Yard = 7,
	Rock = 8,
	Bed = 9,
	Shore = 10,
	Seabed = 11,
	Rush = 12,
	Mud = 13,
	Bridge = 14,
};

bool IsWet(int C) { return C == Bed || C == Seabed || C == Shore; }
bool IsWay(int C) { return C == Track || C == Road || C == Yard || C == Bridge; }

double Grade(const IGround& G, double X, double Z, double H = 3.0)
{
	const double Gx = (G.Height(X + H, Z) - G.Height(X - H, Z)) / (2 * H);
	const double Gz = (G.Height(X, Z + H) - G.Height(X, Z - H)) / (2 * H);
	return std::sqrt(Gx * Gx + Gz * Gz);
}

std::string Setting(const IGround& G, double X, double Z, double Wood)
{
	// (Every place is by a way, so Dead Iron's "track" setting says nothing here: in the trees, or in the open.)
	return G.TreesWithin(X, Z, 25) >= Wood ? "trees" : "open";
}

void ReadLine(const DeadIronSim::Json& J, Line& L)
{
	L.Id = J.Str("id");
	L.Kind = J.Str("kind");
	L.Name = J.Str("name");
	L.Width = J.Num("width", 3);
	if (const DeadIronSim::Json* P = J.Get("line"))
		for (const DeadIronSim::Json& Q : P->A)
			if (Q.Size() >= 2) L.Pts.push_back({Q.At(0), Q.At(1)});
}

// The way's points every Step m along it, with the way's heading there (radians from north, clockwise).
struct Along
{
	double X, Z, Yaw;
};
std::vector<Along> Walk(const Line& L, double Step)
{
	std::vector<Along> Out;
	double Carry = Step * 0.5;
	for (size_t I = 1; I < L.Pts.size(); ++I)
	{
		const Point A = L.Pts[I - 1], B = L.Pts[I];
		const double Dx = B.X - A.X, Dz = B.Z - A.Z, Len = std::sqrt(Dx * Dx + Dz * Dz);
		if (Len < 1e-6) continue;
		const double Yaw = std::atan2(Dx, -Dz);
		double S = Carry;
		while (S <= Len)
		{
			Out.push_back({A.X + Dx * S / Len, A.Z + Dz * S / Len, Yaw});
			S += Step;
		}
		Carry = S - Len;
	}
	return Out;
}
} // namespace

const char* SpotName(Spot S)
{
	switch (S)
	{
	case Spot::Track: return "track";
	case Spot::Soft: return "soft";
	case Spot::Edge: return "edge";
	case Spot::Slope: return "slope";
	case Spot::Ford: return "ford";
	case Spot::Wild: return "wild";
	default: return "?";
	}
}

bool SpotByName(const std::string& Name, Spot& Out)
{
	for (int I = 0; I < int(Spot::Count); ++I)
		if (Name == SpotName(Spot(I)))
		{
			Out = Spot(I);
			return true;
		}
	return false;
}

double BearingTo(double Fx, double Fz, double X, double Z)
{
	double D = std::atan2(X - Fx, -(Z - Fz)) * 180.0 / Pi;
	if (D < 0) D += 360.0;
	return D;
}

double DistanceTo(double Fx, double Fz, double X, double Z) { return std::hypot(X - Fx, Z - Fz); }

bool Features::Read(const DeadIronSim::Json& J, std::string* Error)
{
	if (!J.IsObject())
	{
		if (Error) *Error = "features: not an object";
		return false;
	}
	Ways.clear();
	Streams.clear();
	Fords.clear();
	Bridges.clear();
	SeaLevel = J.Num("seaLevel", 0);
	if (const DeadIronSim::Json* W = J.Get("ways"))
		for (const DeadIronSim::Json& Q : W->A)
		{
			Line L;
			ReadLine(Q, L);
			if (L.Pts.size() >= 2) Ways.push_back(std::move(L));
		}
	if (const DeadIronSim::Json* W = J.Get("streams"))
		for (const DeadIronSim::Json& Q : W->A)
		{
			Line L;
			ReadLine(Q, L);
			if (L.Pts.size() >= 2) Streams.push_back(std::move(L));
		}
	auto Named = [](const std::string& Stream) { return Stream.empty() || Stream == "stream" || Stream == "river" ? std::string() : Stream; };
	if (const DeadIronSim::Json* W = J.Get("fords"))
		for (const DeadIronSim::Json& Q : W->A)
		{
			const std::string S = Named(Q.Str("stream"));
			Fords.push_back({"ford", S.empty() ? "a ford" : "the ford on the " + S, Q.Num("x"), Q.Num("z"), 0});
		}
	if (const DeadIronSim::Json* W = J.Get("bridges"))
		for (const DeadIronSim::Json& Q : W->A)
		{
			const std::string S = Named(Q.Str("stream"));
			Bridges.push_back({"bridge", S.empty() ? "a bridge" : "the bridge over the " + S, Q.Num("x"), Q.Num("z"), 0});
		}
	if (const DeadIronSim::Json* S = J.Get("sites"))
	{
		if (const DeadIronSim::Json* Y = S->Get("yard"))
		{
			Yard = {Y->Num("x"), Y->Num("z")};
			YardR = Y->Num("radius", 34);
		}
		for (const auto& KV : S->O)
			if (KV.first == "yard") Landmarks.push_back({"yard", "your yard", KV.second.Num("x"), KV.second.Num("z"), 0});
			// (A made map's places and finds say their own names: "the old fank", "the rusting tractor".)
			else Landmarks.push_back({KV.second.Str("kind", KV.first), KV.second.Str("name", "the " + KV.first), KV.second.Num("x"), KV.second.Num("z"), 0});
	}
	if (const DeadIronSim::Json* W = J.Get("lochs"))
		for (const DeadIronSim::Json& Q : W->A)
			if (Q.Num("cells") >= 12) Landmarks.push_back({"loch", "a lochan", Q.Num("x"), Q.Num("z"), 0});
	for (const Landmark& L : Fords) Landmarks.push_back(L);
	for (const Landmark& L : Bridges) Landmarks.push_back(L);
	// (A named burn: a point every 400 m along it, so "by the Saddell Water" can be said near any of it.)
	for (const Line& L : Streams)
	{
		if (L.Name.empty()) continue;
		for (const Along& A : Walk(L, 400)) Landmarks.push_back({"burn", "the " + L.Name, A.X, A.Z, 0});
	}
	for (const Line& L : Ways)
	{
		if (L.Kind != "secondary" && L.Kind != "unclassified") continue;
		for (const Along& A : Walk(L, 300)) Landmarks.push_back({"road", "the road", A.X, A.Z, 0});
	}
	return true;
}

void Features::ReadLandmarks(const DeadIronSim::Json& J)
{
	if (const DeadIronSim::Json* W = J.Get("landmarks"))
		for (const DeadIronSim::Json& Q : W->A) Landmarks.push_back({Q.Str("kind", "place"), Q.Str("name"), Q.Num("x"), Q.Num("z"), 0});
}

bool Features::Load(const std::string& FeaturesPath, const std::string& LandmarksPath, std::string* Error)
{
	DeadIronSim::Json J;
	if (!DeadIronSim::Json::ParseFile(FeaturesPath, J, Error)) return false;
	Landmarks.clear();
	if (!Read(J, Error)) return false;
	DeadIronSim::Json L;
	if (!LandmarksPath.empty() && DeadIronSim::Json::ParseFile(LandmarksPath, L, nullptr)) ReadLandmarks(L);
	// (E5, Docs/Episodes.md) The wild sites, beside features.json. A map without them deals by the tracks only.
	Wild.clear();
	Trails.clear();
	const size_t Slash = FeaturesPath.find_last_of("/\\");
	// (Motorbikes M5, Docs/Trails.md) The trails, for the paper map's top layers (Sim/Chart/MapLayers).
	DeadIronSim::Json Tr;
	if (Slash != std::string::npos && DeadIronSim::Json::ParseFile(FeaturesPath.substr(0, Slash + 1) + "Trails/trails.json", Tr, nullptr))
		if (const DeadIronSim::Json* Ts = Tr.Get("trails"))
			for (const DeadIronSim::Json& Q : Ts->A)
			{
				Line Tl;
				ReadLine(Q, Tl);
				if (const DeadIronSim::Json* R = Q.Get("rocky"))
					for (const DeadIronSim::Json& V : R->A) Tl.Rocky.push_back(float(V.N));
				if (Tl.Pts.size() >= 2) Trails.push_back(std::move(Tl));
			}
	DeadIronSim::Json E;
	if (Slash != std::string::npos && DeadIronSim::Json::ParseFile(FeaturesPath.substr(0, Slash + 1) + "episodes.json", E, nullptr))
		if (const DeadIronSim::Json* Ss = E.Get("sites"))
			for (const DeadIronSim::Json& Q : Ss->A)
			{
				WildSite W;
				W.X = Q.Num("x");
				W.Z = Q.Num("z");
				W.Difficulty = std::clamp(int(Q.Num("difficulty", 1)), 1, 3);
				if (const DeadIronSim::Json* Wy = Q.Get("way"))
				{
					W.WayX = Wy->Num("x");
					W.WayZ = Wy->Num("z");
				}
				if (const DeadIronSim::Json* Ty = Q.Get("type"); Ty && !Ty->IsNull()) W.Type = Ty->S;
				Wild.push_back(W);
			}
	return true;
}

void SiteTuning::Read(const DeadIronSim::Json& J)
{
	auto Pair = [&J](const char* K, double* Out) {
		if (const DeadIronSim::Json* P = J.Get(K))
			if (P->Size() >= 2)
			{
				Out[0] = P->At(0);
				Out[1] = P->At(1);
			}
	};
	Along = J.Num("along", Along);
	FromYard = J.Num("fromYard", FromYard);
	Margin = J.Num("margin", Margin);
	MapHalf = J.Num("mapHalf", MapHalf);
	AboveSea = J.Num("aboveSea", AboveSea);
	Slope = J.Num("slope", Slope);
	Clear = J.Num("clear", Clear);
	Wood = J.Num("wood", Wood);
	Pair("trackOff", TrackOff);
	Pair("softOff", SoftOff);
	SoftMin = J.Num("softMin", SoftMin);
	Pair("edgeOff", EdgeOff);
	EdgeDrop = J.Num("edgeDrop", EdgeDrop);
	EdgeSlopeMost = J.Num("edgeSlopeMost", EdgeSlopeMost);
	Pair("slopeOff", SlopeOff);
	Pair("slopeRange", SlopeRange);
	TopGain = J.Num("topGain", TopGain);
	TopReach = J.Num("topReach", TopReach);
	TopFlat = J.Num("topFlat", TopFlat);
	JoinWays = J.Num("joinWays", JoinWays);
	Apart = J.Num("apart", Apart);
	if (const DeadIronSim::Json* A = J.Get("avoid"))
	{
		Avoids.clear();
		for (const DeadIronSim::Json& Q : A->A) Avoids.push_back({Q.Num("x"), Q.Num("z"), Q.Num("r", 150)});
	}
}

std::vector<bool> Reachable(const Features& F, double JoinWays)
{
	const size_t N = F.Ways.size();
	// Every point of every way (and the middle of every stretch) by square, to join ways that meet.
	const double Cell = std::max(JoinWays, 1.0);
	auto Key = [Cell](double X, double Z) { return (long long)std::floor(X / Cell) * 1000003LL + (long long)std::floor(Z / Cell); };
	std::unordered_map<long long, std::vector<int>> Squares;
	auto Each = [&](const Line& L, auto&& Fn) {
		for (size_t I = 0; I < L.Pts.size(); ++I)
		{
			Fn(L.Pts[I].X, L.Pts[I].Z);
			if (I + 1 < L.Pts.size())
			{
				const Point A = L.Pts[I], B = L.Pts[I + 1];
				const double Len = std::hypot(B.X - A.X, B.Z - A.Z);
				for (double S = Cell; S < Len; S += Cell) Fn(A.X + (B.X - A.X) * S / Len, A.Z + (B.Z - A.Z) * S / Len);
			}
		}
	};
	for (size_t W = 0; W < N; ++W)
		Each(F.Ways[W], [&](double X, double Z) {
			std::vector<int>& L = Squares[Key(X, Z)];
			if (L.empty() || L.back() != int(W)) L.push_back(int(W));
		});
	std::vector<bool> Out(N, false);
	std::vector<int> Todo;
	for (size_t W = 0; W < N; ++W)
		for (const Point& P : F.Ways[W].Pts)
			if (!Out[W] && DistanceTo(P.X, P.Z, F.Yard.X, F.Yard.Z) < F.YardR + 40)
			{
				Out[W] = true;
				Todo.push_back(int(W));
			}
	while (!Todo.empty())
	{
		const int W = Todo.back();
		Todo.pop_back();
		Each(F.Ways[size_t(W)], [&](double X, double Z) {
			const long long Kx = (long long)std::floor(X / Cell), Kz = (long long)std::floor(Z / Cell);
			for (long long I = Kx - 1; I <= Kx + 1; ++I)
				for (long long J = Kz - 1; J <= Kz + 1; ++J)
				{
					auto It = Squares.find(I * 1000003LL + J);
					if (It == Squares.end()) continue;
					for (const int O : It->second)
						if (!Out[size_t(O)])
						{
							Out[size_t(O)] = true;
							Todo.push_back(O);
						}
				}
		});
	}
	return Out;
}

std::vector<Site> FindSites(const IGround& G, const Features& F, const SiteTuning& T)
{
	const std::vector<bool> Reach = Reachable(F, T.JoinWays);
	std::vector<Site> Out;
	// (Places of one spot, by 100 m square, to keep them Apart.)
	std::unordered_map<long long, std::vector<size_t>> Taken[int(Spot::Count)];
	auto Sq = [](double X, double Z) { return (long long)std::floor(X / 100.0) * 1000003LL + (long long)std::floor(Z / 100.0); };
	auto Free = [&](Spot K, double X, double Z) {
		const long long Kx = (long long)std::floor(X / 100.0), Kz = (long long)std::floor(Z / 100.0);
		for (long long I = Kx - 1; I <= Kx + 1; ++I)
			for (long long J = Kz - 1; J <= Kz + 1; ++J)
			{
				auto It = Taken[int(K)].find(I * 1000003LL + J);
				if (It == Taken[int(K)].end()) continue;
				for (const size_t S : It->second)
					if (DistanceTo(Out[S].X, Out[S].Z, X, Z) < T.Apart) return false;
			}
		return true;
	};
	auto Allowed = [&](double X, double Z) {
		if (std::fabs(X) > T.MapHalf - T.Margin || std::fabs(Z) > T.MapHalf - T.Margin) return false;
		if (DistanceTo(X, Z, F.Yard.X, F.Yard.Z) < T.FromYard) return false;
		for (const SiteTuning::Avoid& A : T.Avoids)
			if (DistanceTo(X, Z, A.X, A.Z) < A.R) return false;
		return true;
	};
	auto Add = [&](Spot K, double X, double Z, double Yaw, double Gx, double Gz, double Gr, int Way) {
		Site S;
		S.Id = int(Out.size());
		S.Kind = K;
		S.X = std::round(X * 10) / 10;
		S.Z = std::round(Z * 10) / 10;
		S.Yaw = Yaw;
		S.GoalX = std::round(Gx * 10) / 10;
		S.GoalZ = std::round(Gz * 10) / 10;
		S.GoalR = Gr;
		S.Y = G.Height(X, Z);
		S.Setting = Setting(G, X, Z, T.Wood);
		S.Way = Way;
		S.FromYard = DistanceTo(X, Z, F.Yard.X, F.Yard.Z);
		Taken[int(K)][Sq(S.X, S.Z)].push_back(Out.size());
		Out.push_back(S);
	};
	// Whether the ground at (X, Z) can take a standing truck at all.
	auto Standable = [&](double X, double Z) {
		const int C = G.Class(X, Z);
		if (IsWet(C) || C == Rock || C == Forest || C == Wood) return false;
		if (G.Height(X, Z) < F.SeaLevel + T.AboveSea) return false;
		return G.TreesWithin(X, Z, T.Clear) == 0;
	};

	for (size_t W = 0; W < F.Ways.size(); ++W)
	{
		if (!Reach[W]) continue;
		const Line& L = F.Ways[W];
		int N = 0;
		for (const Along& P : Walk(L, T.Along))
		{
			++N;
			if (!Allowed(P.X, P.Z)) continue;
			const double Yh = G.Height(P.X, P.Z);
			// (Each side of the way in turn, starting from a side that changes along the way.)
			for (int Side = 0; Side < 2; ++Side)
			{
				const double S = ((N + Side) % 2) ? 1.0 : -1.0;
				// The way's right is (cos yaw, sin yaw) in (x, z) with yaw from north clockwise.
				const double Rx = std::cos(P.Yaw) * S, Rz = std::sin(P.Yaw) * S;
				const double Yaw = P.Yaw;
				// Track: level, firm, clear, by the way.
				for (double Off = T.TrackOff[0]; Off <= T.TrackOff[1]; Off += 3)
				{
					const double X = P.X + Rx * Off, Z = P.Z + Rz * Off;
					if (!Standable(X, Z) || IsWay(G.Class(X, Z)) || G.Softness(X, Z) > T.SoftMin * 0.8) continue;
					if (Grade(G, X, Z) > T.Slope || !Free(Spot::Track, X, Z) || !Allowed(X, Z)) continue;
					Add(Spot::Track, X, Z, Yaw, P.X, P.Z, 6, int(W));
					break;
				}
				// Soft: a bog beside the way, the way her goal.
				for (double Off = T.SoftOff[0]; Off <= T.SoftOff[1]; Off += 3)
				{
					const double X = P.X + Rx * Off, Z = P.Z + Rz * Off;
					const int C = G.Class(X, Z);
					const bool bSoft = C == Peat || C == Mud || C == Rush || G.Softness(X, Z) >= T.SoftMin;
					if (!bSoft || IsWet(C) || G.Height(X, Z) < F.SeaLevel + T.AboveSea || G.TreesWithin(X, Z, T.Clear) > 0) continue;
					if (Grade(G, X, Z) > T.Slope * 1.3 || !Free(Spot::Soft, X, Z) || !Allowed(X, Z)) continue;
					// (Facing off the way, as a truck that left it would.)
					Add(Spot::Soft, X, Z, Yaw + S * Pi / 2, P.X, P.Z, 5, int(W));
					break;
				}
				// Edge: the ground falls away below the way.
				for (double Off = T.EdgeOff[0]; Off <= T.EdgeOff[1]; Off += 3)
				{
					const double X = P.X + Rx * Off, Z = P.Z + Rz * Off;
					if (!Standable(X, Z) || Yh - G.Height(X, Z) < T.EdgeDrop) continue;
					if (Grade(G, X, Z) > T.EdgeSlopeMost || !Free(Spot::Edge, X, Z) || !Allowed(X, Z)) continue;
					Add(Spot::Edge, X, Z, Yaw, X, Z, 10, int(W));
					break;
				}
			}
			// Slope: a steep face off the way with a flat top above it (only every third place: they are big).
			if (N % 3 != 0) continue;
			for (int Side = 0; Side < 2; ++Side)
			{
				const double S = Side ? 1.0 : -1.0;
				const double Rx = std::cos(P.Yaw) * S, Rz = std::sin(P.Yaw) * S;
				bool bDone = false;
				for (double Off = T.SlopeOff[0]; Off <= T.SlopeOff[1] && !bDone; Off += 10)
				{
					const double X = P.X + Rx * Off, Z = P.Z + Rz * Off;
					const double Gr = Grade(G, X, Z, 4);
					if (Gr < T.SlopeRange[0] || Gr > T.SlopeRange[1] || !Standable(X, Z) || !Allowed(X, Z) || !Free(Spot::Slope, X, Z)) continue;
					// Up the slope in 5 m steps to where it flattens.
					double Cx = X, Cz = Z;
					const double H0 = G.Height(X, Z);
					for (double Walked = 0; Walked < T.TopReach; Walked += 5)
					{
						const double Gx = (G.Height(Cx + 3, Cz) - G.Height(Cx - 3, Cz)) / 6;
						const double Gz = (G.Height(Cx, Cz + 3) - G.Height(Cx, Cz - 3)) / 6;
						const double M = std::hypot(Gx, Gz);
						if (M < T.TopFlat)
						{
							if (G.Height(Cx, Cz) - H0 >= T.TopGain && Standable(Cx, Cz))
							{
								// (Facing up the slope: nose towards the top.)
								Add(Spot::Slope, X, Z, std::atan2(Cx - X, -(Cz - Z)), Cx, Cz, 8, int(W));
								bDone = true;
							}
							break;
						}
						Cx += Gx / M * 5;
						Cz += Gz / M * 5;
					}
				}
			}
		}
	}
	// Ford: every ford on a way a truck can reach, the far bank her goal (15 m on along the way).
	for (const Landmark& Fd : F.Fords)
	{
		if (!Allowed(Fd.X, Fd.Z)) continue;
		int Way = -1;
		double Best = 30, Yaw = 0;
		for (size_t W = 0; W < F.Ways.size(); ++W)
		{
			if (!Reach[W]) continue;
			const Line& L = F.Ways[W];
			for (size_t I = 1; I < L.Pts.size(); ++I)
			{
				const double D = DistanceTo(L.Pts[I].X, L.Pts[I].Z, Fd.X, Fd.Z);
				if (D < Best)
				{
					Best = D;
					Way = int(W);
					Yaw = std::atan2(L.Pts[I].X - L.Pts[I - 1].X, -(L.Pts[I].Z - L.Pts[I - 1].Z));
				}
			}
		}
		if (Way < 0) continue;
		Add(Spot::Ford, Fd.X, Fd.Z, Yaw, Fd.X + std::sin(Yaw) * 15, Fd.Z - std::cos(Yaw) * 15, 6, Way);
	}
	// (E5, Docs/Episodes.md) The wild sites: off the tracks, anywhere a truck can get to. She faces away from where
	// you leave the track (the way she went in); no way of her own.
	for (const WildSite& W : F.Wild)
	{
		// Off the tracks, so the map's rules chose the ground; still never in water, below the sea or on a trunk.
		if (IsWet(G.Class(W.X, W.Z)) || G.Height(W.X, W.Z) < F.SeaLevel + T.AboveSea || G.TreesWithin(W.X, W.Z, T.Clear) > 0) continue;
		if (!Allowed(W.X, W.Z) || !Free(Spot::Wild, W.X, W.Z)) continue;
		const double Yaw = std::atan2(W.X - W.WayX, -(W.Z - W.WayZ));
		Add(Spot::Wild, W.X, W.Z, Yaw, W.X, W.Z, 6, -1);
		Out.back().Difficulty = W.Difficulty;
		Out.back().WayX = W.WayX;
		Out.back().WayZ = W.WayZ;
	}
	return Out;
}

void FillHeights(const IGround& G, Features& F)
{
	for (Landmark& L : F.Landmarks) L.Height = G.Height(L.X, L.Z);
}
} // namespace DeadIronDirector
