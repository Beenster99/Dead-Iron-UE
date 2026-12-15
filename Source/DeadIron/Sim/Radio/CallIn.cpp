#include "Radio/CallIn.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

#include "Vehicle/SimJson.h"

namespace DeadIronRadio
{
using namespace DeadIronDirector;

namespace
{
constexpr double Pi = 3.14159265358979323846;

double Wrap(double D)
{
	D = std::fmod(D, 360.0);
	return D < 0 ? D + 360.0 : D;
}

template <typename T>
const T& PickOf(const std::vector<T>& L, Stream& R)
{
	static const T None{};
	return L.empty() ? None : L[size_t(R.Pick(int(L.size())))];
}

std::string Cap(std::string S)
{
	if (!S.empty() && S[0] >= 'a' && S[0] <= 'z') S[0] = char(S[0] - 'a' + 'A');
	return S;
}


void Strings(const DeadIronSim::Json* J, std::vector<std::string>& Out)
{
	if (!J) return;
	for (const DeadIronSim::Json& V : J->A) Out.push_back(V.S);
}

void ByKey(const DeadIronSim::Json* J, std::map<std::string, std::vector<std::string>>& Out)
{
	if (!J) return;
	for (const auto& KV : J->O) Strings(&KV.second, Out[KV.first]);
}
} // namespace

bool InWedge(const Wedge& W, double X, double Z)
{
	const double D = DistanceTo(W.FromX, W.FromZ, X, Z);
	if (D < W.DistMin || D > W.DistMax) return false;
	const double B = BearingTo(W.FromX, W.FromZ, X, Z);
	const double Lo = W.BearingMin, Span = W.BearingMax - W.BearingMin;
	return Wrap(B - Lo) <= Span;
}

std::vector<Point> Outline(const Wedge& W, int Steps)
{
	std::vector<Point> Out;
	Steps = std::max(Steps, 2);
	auto At = [&W](double Deg, double R) {
		const double A = Deg * Pi / 180.0;
		return Point{W.FromX + std::sin(A) * R, W.FromZ - std::cos(A) * R};
	};
	for (int I = 0; I <= Steps; ++I) Out.push_back(At(W.BearingMin + (W.BearingMax - W.BearingMin) * I / Steps, W.DistMin));
	for (int I = Steps; I >= 0; --I) Out.push_back(At(W.BearingMin + (W.BearingMax - W.BearingMin) * I / Steps, W.DistMax));
	Out.push_back(Out.front());
	return Out;
}

double Area(const Wedge& W)
{
	return 0.5 * (W.BearingMax - W.BearingMin) * Pi / 180.0 * (W.DistMax * W.DistMax - W.DistMin * W.DistMin);
}

std::string Compass(double Deg)
{
	static const char* P[] = {"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"};
	return P[int(std::lround(Wrap(Deg) / 45.0)) % 8];
}

std::string Roughly(double M)
{
	const double Yards = M * 1.0936;
	if (Yards < 150) return "just a stone's throw";
	if (Yards < 900) return "maybe " + std::to_string(int(std::lround(Yards / 100.0) * 100)) + " yards";
	const double Miles = std::lround(M / 1609.344 * 2.0) / 2.0;
	if (Miles <= 0.5) return "half a mile";
	if (Miles == 1.0) return "about a mile";
	if (Miles == 1.5) return "a mile and a half";
	const int Whole = int(Miles);
	static const char* N[] = {"", "one", "two", "three", "four", "five", "six", "seven"};
	const std::string W = Whole < 8 ? N[Whole] : std::to_string(Whole);
	return (Miles - Whole > 0.25 ? W + " and a half mile" : "about " + W + " mile");
}

void Tuning::Read(const DeadIronSim::Json& J)
{
	Skew = J.Num("skew", Skew);
	Spread = J.Num("spread", Spread);
	Far = J.Num("far", Far);
	Depth = J.Num("depth", Depth);
	Narrow = J.Num("narrow", Narrow);
	MinSpread = J.Num("minSpread", MinSpread);
	MinDepth = J.Num("minDepth", MinDepth);
	MostCallBacks = int(J.Num("mostCallBacks", MostCallBacks));
	PayCut = J.Num("payCut", PayCut);
	CallBackWait = J.Num("callBackWait", CallBackWait);
	BearingSpread = J.Num("bearingSpread", BearingSpread);
	BearingSkew = J.Num("bearingSkew", BearingSkew);
	BearingReach = J.Num("bearingReach", BearingReach);
	BearingApart = J.Num("bearingApart", BearingApart);
	LandmarkReach = J.Num("landmarkReach", LandmarkReach);
	FromYardNear = J.Num("fromYardNear", FromYardNear);
}

bool Radio::Read(const DeadIronSim::Json& TuneJson, const DeadIronSim::Json& LinesJson, std::string* Error)
{
	T.Read(TuneJson);
	L = Lines();
	if (const DeadIronSim::Json* C = LinesJson.Get("callers"))
		for (const DeadIronSim::Json& Q : C->A) L.Callers.push_back({Q.Str("name"), Q.Str("from")});
	ByKey(LinesJson.Get("trouble"), L.Trouble);
	ByKey(LinesJson.Get("setting"), L.Setting);
	ByKey(LinesJson.Get("spot"), L.Spot);
	Strings(LinesJson.Get("opening"), L.Opening);
	Strings(LinesJson.Get("again"), L.Again);
	Strings(LinesJson.Get("relay"), L.Relay);
	if (L.Callers.empty())
	{
		if (Error) *Error = "radio: no callers in the lines";
		return false;
	}
	return true;
}

bool Radio::Load(const std::string& TuningPath, const std::string& LinesPath, std::string* Error)
{
	DeadIronSim::Json Tj, Lj;
	if (!DeadIronSim::Json::ParseFile(TuningPath, Tj, Error) || !DeadIronSim::Json::ParseFile(LinesPath, Lj, Error)) return false;
	const DeadIronSim::Json* R = Tj.Get("radio");
	return Read(R ? *R : Tj, Lj, Error);
}

std::string Radio::CallerOf(const Deal& D) const
{
	Stream R(Mix(D.Luck, 1));
	const Caller& C = PickOf(L.Callers, R);
	return C.From.empty() ? C.Name : C.Name + " " + C.From;
}

Wedge Radio::Around(const Deal& D, double TrueX, double TrueZ, Point From, int N, double& SaidBearing, double& SaidDist) const
{
	const double K = std::pow(T.Narrow, double(N)) * WedgeTimes;
	const double TrueDeg = BearingTo(From.X, From.Z, TrueX, TrueZ);
	const double TrueDist = DistanceTo(From.X, From.Z, TrueX, TrueZ);
	const double Spread = std::max(T.MinSpread, T.Spread * K);
	const double Depth = std::max(T.MinDepth, T.Depth * K);
	// The caller is a little off both ways, as people's words are, but never so far that she's outside
	// what the map draws; the same way off each time they are asked, and less so each time (they have
	// thought about it), so the wedges close in on her.
	Stream R(Mix(D.Luck, 11));
	SaidBearing = TrueDeg + R.Signed() * std::min(T.Skew * K, Spread * 0.8);
	SaidDist = TrueDist * (1.0 + R.Signed() * std::min(T.Far * K, Depth * 0.4));
	Wedge W;
	W.FromX = From.X;
	W.FromZ = From.Z;
	W.BearingMin = std::round(SaidBearing - Spread);
	W.BearingMax = std::round(SaidBearing + Spread);
	W.DistMin = std::round(std::max(40.0, SaidDist * (1 - Depth / 2)));
	W.DistMax = std::round(SaidDist * (1 + Depth / 2));
	// (Rounded for the map's pencil, then widened if that put her just outside.)
	if (!InWedge(W, TrueX, TrueZ))
	{
		W.BearingMin = std::floor(SaidBearing - Spread - 1);
		W.BearingMax = std::ceil(SaidBearing + Spread + 1);
		W.DistMin = std::min(W.DistMin, std::floor(TrueDist - 5));
		W.DistMax = std::max(W.DistMax, std::ceil(TrueDist + 5));
	}
	if (W.BearingMin < 0)
	{
		W.BearingMin += 360;
		W.BearingMax += 360;
	}
	return W;
}

bool Plot(const std::vector<Wedge>& All, Point& At, double& Radius, int Grid)
{
	if (All.empty() || Grid < 2) return false;
	double X0 = 1e18, Z0 = 1e18, X1 = -1e18, Z1 = -1e18;
	for (const Point& P : Outline(All[0], 16))
	{
		X0 = std::min(X0, P.X);
		Z0 = std::min(Z0, P.Z);
		X1 = std::max(X1, P.X);
		Z1 = std::max(Z1, P.Z);
	}
	const double Dx = (X1 - X0) / Grid, Dz = (Z1 - Z0) / Grid;
	std::vector<Point> In;
	for (int I = 0; I <= Grid; ++I)
		for (int J = 0; J <= Grid; ++J)
		{
			const double X = X0 + I * Dx, Z = Z0 + J * Dz;
			bool bAll = true;
			for (const Wedge& W : All) bAll = bAll && InWedge(W, X, Z);
			if (bAll) In.push_back({X, Z});
		}
	if (In.empty()) return false;
	double Sx = 0, Sz = 0;
	for (const Point& P : In)
	{
		Sx += P.X;
		Sz += P.Z;
	}
	At = {Sx / double(In.size()), Sz / double(In.size())};
	// The ring takes in nine in ten of the agreeing points: a long thin sliver where two bearings cross
	// nearly in line would otherwise draw a ring wider than the call-in's own wedge.
	std::vector<double> Off;
	Off.reserve(In.size());
	for (const Point& P : In) Off.push_back(DistanceTo(P.X, P.Z, At.X, At.Z));
	const size_t K = std::min(Off.size() - 1, size_t(std::ceil(0.9 * double(Off.size()))) - 1);
	std::nth_element(Off.begin(), Off.begin() + K, Off.end());
	Radius = Off[K] + 0.75 * std::max(Dx, Dz);   // (the grid's own coarseness)
	return true;
}

std::vector<std::string> Radio::Clues(const Deal& D, const Site& S, const Features& F) const
{
	Stream R(Mix(D.Luck, 3));
	std::vector<std::string> Out;
	// What's round her, then the spot she's in.
	std::string First = PickOf(L.Setting.count(S.Setting) ? L.Setting.at(S.Setting) : std::vector<std::string>{}, R);
	const auto Sp = L.Spot.find(SpotName(S.Kind));
	if (Sp != L.Spot.end() && !Sp->second.empty()) First += (First.empty() ? "" : " ") + PickOf(Sp->second, R);
	if (!First.empty()) Out.push_back(First);
	// What she can see, nearest first, one of each name.
	struct Seen
	{
		const Landmark* L;
		double D;
	};
	std::vector<Seen> Near;
	for (const Landmark& M : F.Landmarks)
	{
		if (M.Kind == "yard") continue;
		const double Dist = DistanceTo(S.X, S.Z, M.X, M.Z);
		if (Dist <= T.LandmarkReach) Near.push_back({&M, Dist});
	}
	std::sort(Near.begin(), Near.end(), [](const Seen& A, const Seen& B) { return A.D < B.D; });
	std::set<std::string> Said;
	for (const Seen& N : Near)
	{
		if (!Said.insert(N.L->Name).second) continue;
		const double B = BearingTo(S.X, S.Z, N.L->X, N.L->Z);
		const double Up = N.L->Height - S.Y;
		std::string Line;
		if (N.L->Kind == "burn")
			Line = N.D < 150 ? "I can hear " + N.L->Name + " right beside me." : Cap(N.L->Name) + " is " + (Up < -15 ? "down below me" : "not far off") + ", off to the " + Compass(B) + ".";
		else if (N.L->Kind == "road")
			Line = N.D < 250 ? "I can hear the odd car on the road, it's that close." : "I can see the road from here, " + Roughly(N.D) + " off to the " + Compass(B) + ".";
		else
		{
			Line = Cap(N.L->Name) + " is " + Roughly(N.D) + " " + Compass(B) + " of me";
			Line += Up > 25 ? ", up above me." : Up < -25 ? ", down below me." : ".";
		}
		Out.push_back(Line);
		if (Out.size() >= 5) break;
	}
	// The track she's by.
	const double Ty = std::fmod(S.Yaw * 180.0 / Pi + 360.0, 180.0);
	Out.push_back("The track here runs " + Compass(Ty + 180) + " to " + Compass(Ty) + ".");
	// How high she is.
	Out.push_back(S.Y > 200 ? "I'm well up, I can see for miles." : S.Y > 80 ? "I'm a fair way up the hill here." : "I'm down low here, not much above the sea.");
	return Out;
}

namespace
{
// "Bearing 315 (north-west), about a mile from the yard": the list's line for a wedge's middle.
std::string BearingTitle(double Deg, double Dist, bool bAway)
{
	const int Whole = int(std::lround(std::fmod(Deg + 360.0, 360.0))) % 360;
	char Num[8];
	std::snprintf(Num, sizeof(Num), "%03d", Whole);
	return std::string("Bearing ") + Num + " (" + Compass(Deg) + "), " + Roughly(Dist) + (bAway ? " from where you took it" : " from the yard");
}
} // namespace

Call Radio::First(const Deal& D, const Site& S, const Features& F, Point Yard, double YardY, bool bAway) const
{
	Stream R(Mix(D.Luck, 2));
	Call C;
	C.Caller = CallerOf(D);
	double Deg = 0, Dist = 0;
	C.W = Around(D, S.X, S.Z, Yard, 0, Deg, Dist);
	C.Clue = 0;
	// (A wreck's lie has words of its own: "rumouredWreck.barn".)
	auto Tr = D.Lie.empty() ? L.Trouble.end() : L.Trouble.find(D.Type + "." + D.Lie);
	if (Tr == L.Trouble.end()) Tr = L.Trouble.find(D.Type);
	const std::string Trouble = Tr != L.Trouble.end() ? PickOf(Tr->second, R) : std::string("I've a truck in trouble.");
	const double Up = S.Y - YardY;
	const std::string Height = Up > 60 ? ", well up the hill" : Up < -30 ? (bAway ? ", down below you" : ", down below your yard") : "";
	const std::vector<std::string> Clue = Clues(D, S, F);
	if (D.From == DeadIronDirector::Source::Chance)
	{
		// Despatch to a cab out on the estate: who rang, their words, and where from the truck.
		const std::string Relay = PickOf(L.Relay, R);
		C.bDespatch = true;
		C.Text = (Relay.empty() ? std::string("Despatch to the truck, come in.") : Relay) + " " + C.Caller + " has been on, not far from you: \"" + Trouble + "\" By their reckoning that's " +
			Roughly(Dist) + " " + Compass(Deg) + " of where you are now" + Height + "." + (Clue.empty() ? "" : " They said: \"" + Clue[0] + "\"") + " Can you look in on it?";
		C.Title = BearingTitle(Deg, Dist, true);
		return C;
	}
	const std::string Opening = PickOf(L.Opening, R);
	C.Text = (Opening.empty() ? "" : Opening + " ") + "It's " + C.Caller + ". " + Trouble + " I'm " + Roughly(Dist) + " " + Compass(Deg) + (bAway ? " of where you are" : " of your yard") + Height + ", I'd say." +
		(Clue.empty() ? "" : " " + Clue[0]);
	C.Title = BearingTitle(Deg, Dist, bAway);
	return C;
}

Call Radio::Back(const Deal& D, const Site& S, const Features& F, Point Yard, int N, bool bAway) const
{
	Stream R(Mix(D.Luck, 100u + uint32_t(N)));
	Call C;
	C.Caller = CallerOf(D);
	C.Clue = N;
	double Deg = 0, Dist = 0;
	C.W = Around(D, S.X, S.Z, Yard, N, Deg, Dist);
	const std::vector<std::string> Clue = Clues(D, S, F);
	const std::string Next = size_t(N) < Clue.size() ? Clue[size_t(N)] : "That's all I can tell you, I'm afraid.";
	const std::string Again = PickOf(L.Again, R);
	C.Text = (Again.empty() ? "" : Again + " ") + Next + " Thinking about it, I'd say " + Roughly(Dist) + " " + Compass(Deg) + (bAway ? " of where you are, near enough." : " of the yard, near enough.");
	C.Title = BearingTitle(Deg, Dist, bAway);
	return C;
}

Call Radio::Bearing(const Deal& D, const Site& S, Point At, int K, double Sharp, double Range) const
{
	Stream R(Mix(D.Luck, 500u + uint32_t(K)));
	Call C;
	C.Caller = CallerOf(D);
	C.Clue = -1;
	const double TrueDeg = BearingTo(At.X, At.Z, S.X, S.Z);
	Sharp = std::min(1.0, std::max(0.1, Sharp)) * BearingTimes;   // (a truck's DF aerial, then the shed's loop)
	const double Deg = TrueDeg + R.Signed() * T.BearingSkew * Sharp;
	C.W.FromX = At.X;
	C.W.FromZ = At.Z;
	C.W.BearingMin = std::floor(Deg - T.BearingSpread * Sharp);
	C.W.BearingMax = std::ceil(Deg + T.BearingSpread * Sharp);
	if (C.W.BearingMin < 0)
	{
		C.W.BearingMin += 360;
		C.W.BearingMax += 360;
	}
	C.W.DistMin = 0;
	C.W.DistMax = std::max(T.BearingReach, DistanceTo(At.X, At.Z, S.X, S.Z) + 50);
	char B[16];
	std::snprintf(B, sizeof(B), "%03d", int(std::lround(Wrap(Deg))) % 360);
	C.Text = "Her signal's loudest on " + std::string(B) + " degrees from here (" + Compass(Deg) + ").";
	if (Range > 0)
	{
		// (Her strength read off the set: off by up to half the share, the stretch the share either side of
		// that, so she is always in it.)
		Range = std::min(0.8, Range);
		const double True = DistanceTo(At.X, At.Z, S.X, S.Z);
		const double Said = True * (1 + R.Signed() * Range * 0.5);
		C.W.DistMin = std::max(0.0, Said * (1 - Range));
		C.W.DistMax = std::max(C.W.DistMin + 100, Said * (1 + Range));
		char K2[64];
		std::snprintf(K2, sizeof(K2), " Strength says about %.1f km off.", Said / 1000.0);
		C.Text += K2;
	}
	C.Title = "Bearing " + std::string(B);
	return C;
}

int Radio::PayAfter(int Pay, int CallBacks) const
{
	const double K = std::max(0.0, 1.0 - T.PayCut * std::max(0, CallBacks));
	return int(std::lround(Pay * K));
}
} // namespace DeadIronRadio
