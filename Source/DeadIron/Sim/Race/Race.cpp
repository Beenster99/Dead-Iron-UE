#include "Race/Race.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

#include "Vehicle/Ground.h"

namespace DeadIronRace
{
namespace
{
double Dist(double Ax, double Az, double Bx, double Bz) { return std::sqrt((Ax - Bx) * (Ax - Bx) + (Az - Bz) * (Az - Bz)); }
const Point& PointNo(const Design& D, int I) { return I < int(D.Via.size()) ? D.Via[size_t(I)] : D.Finish; }
} // namespace

std::string Design::Key() const
{
	auto R = [](double V) { return long(std::lround(V / 20.0)) * 20; };
	char Buf[96];
	std::snprintf(Buf, sizeof Buf, "%ld,%ld>%ld,%ld", R(Start.X), R(Start.Z), R(Finish.X), R(Finish.Z));
	return Buf;
}

double Design::StraightM() const
{
	if (!Ready()) return 0;
	double M = 0, X = Start.X, Z = Start.Z;
	for (int I = 0; I <= int(Via.size()); ++I)
	{
		const Point& P = PointNo(*this, I);
		M += Dist(X, Z, P.X, P.Z);
		X = P.X;
		Z = P.Z;
	}
	return M;
}

double Design::ClimbM(const DeadIronSim::ITerrain& Ground, double Step) const
{
	if (!Ready()) return 0;
	double Up = 0, X = Start.X, Z = Start.Z, H = Ground.Height(X, Z);
	for (int I = 0; I <= int(Via.size()); ++I)
	{
		const Point& P = PointNo(*this, I);
		const double L = Dist(X, Z, P.X, P.Z);
		const int N = std::max(1, int(std::ceil(L / Step)));
		for (int K = 1; K <= N; ++K)
		{
			const double F = double(K) / N, Hk = Ground.Height(X + (P.X - X) * F, Z + (P.Z - Z) * F);
			if (Hk > H) Up += Hk - H;
			H = Hk;
		}
		X = P.X;
		Z = P.Z;
	}
	return Up;
}

bool Race::Begin(const std::vector<std::string>& Names, const std::vector<int>& Colours)
{
	if (!D.Ready() || Names.empty()) return false;
	Riders.clear();
	for (size_t I = 0; I < Names.size(); ++I)
	{
		Rider R;
		R.Name = Names[I];
		R.Colour = I < Colours.size() ? Colours[I] : int(I);
		Riders.push_back(R);
	}
	At = Phase::Countdown;
	Clock = -T.Countdown;
	return true;
}

void Race::Out(int I)
{
	if (I >= 0 && I < int(Riders.size()) && !Riders[size_t(I)].bFinished) Riders[size_t(I)].bOut = true;
}

void Race::Take(Rider& R, const Feel& F, double Dt)
{
	if (R.bFinished || R.bOut) return;
	R.TopSpeed = std::max(R.TopSpeed, F.Speed);
	// In the air: both wheels off (a jump); a wheelie: front up, rear down, moving.
	R.AirFor = !F.bFront && !F.bRear && !F.bCrashed ? R.AirFor + Dt : 0.0;
	R.BestAir = std::max(R.BestAir, R.AirFor);
	R.WheelieFor = !F.bFront && F.bRear && F.Speed >= T.WheelieFrom && !F.bCrashed ? R.WheelieFor + Dt : 0.0;
	R.BestWheelie = std::max(R.BestWheelie, R.WheelieFor);
	uint8_t Flags = 0;
	if (F.bCrashed && !R.bWasCrashed)
	{
		++R.Crashes;
		Flags |= FlagCrash;
	}
	R.bWasCrashed = F.bCrashed;
	const bool bWasStuck = R.StuckFor >= T.StuckAfter;
	R.StuckFor = F.Speed < T.StuckSpeed && !F.bCrashed ? R.StuckFor + Dt : 0.0;
	if (!bWasStuck && R.StuckFor >= T.StuckAfter) Flags |= FlagStuck;
	if (Clock >= R.NextSample || Flags)
	{
		R.Track.push_back({float(Clock), float(F.X), float(F.Z), float(F.Y), Flags});
		if (Clock >= R.NextSample) R.NextSample = Clock + T.SampleEvery;
	}
	// The points in order, then the finish.
	const Point& P = PointNo(D, R.NextVia);
	if (Dist(F.X, F.Z, P.X, P.Z) <= P.R)
	{
		if (R.NextVia < int(D.Via.size())) ++R.NextVia;
		else
		{
			R.bFinished = true;
			R.FinishT = Clock;
			R.Track.push_back({float(Clock), float(F.X), float(F.Z), float(F.Y), 0});
		}
	}
	R.LastT = Clock;
}

void Race::Step(double Dt, const std::vector<Feel>& Feels)
{
	if (At == Phase::Design || At == Phase::Done) return;
	Clock += Dt;
	if (At == Phase::Countdown)
	{
		if (Clock < 0) return;
		At = Phase::Running;
		for (size_t I = 0; I < Riders.size() && I < Feels.size(); ++I)
			Riders[I].Track.push_back({0.f, float(Feels[I].X), float(Feels[I].Z), float(Feels[I].Y), 0});
	}
	for (size_t I = 0; I < Riders.size() && I < Feels.size(); ++I) Take(Riders[I], Feels[I], Dt);
	bool bAll = true;
	for (const Rider& R : Riders) bAll = bAll && (R.bFinished || R.bOut);
	if (bAll || Clock >= T.MostSeconds)
	{
		for (Rider& R : Riders)
			if (!R.bFinished) R.bOut = true;
		At = Phase::Done;
	}
}

std::vector<Result> Race::Results() const
{
	std::vector<Result> Out;
	for (size_t I = 0; I < Riders.size(); ++I)
	{
		const Rider& R = Riders[I];
		Result Re;
		Re.Rider = int(I);
		Re.Time = R.bFinished ? R.FinishT : 0;
		Re.Points = R.bFinished ? int(D.Via.size()) + 1 : R.NextVia;
		if (!R.bFinished && !R.Track.empty())
		{
			const Point& P = PointNo(D, R.NextVia);
			Re.Left = Dist(R.Track.back().X, R.Track.back().Z, P.X, P.Z);
		}
		Out.push_back(Re);
	}
	std::sort(Out.begin(), Out.end(), [&](const Result& A, const Result& B) {
		const bool Af = Riders[size_t(A.Rider)].bFinished, Bf = Riders[size_t(B.Rider)].bFinished;
		if (Af != Bf) return Af;
		if (Af) return A.Time < B.Time;
		if (A.Points != B.Points) return A.Points > B.Points;
		return A.Left < B.Left;
	});
	int Place = 0;
	for (Result& R : Out)
		if (Riders[size_t(R.Rider)].bFinished) R.Place = ++Place;
	return Out;
}

std::string Race::TimeText(double S)
{
	char Buf[32];
	const int M = int(S / 60.0);
	std::snprintf(Buf, sizeof Buf, "%d:%04.1f", M, S - M * 60.0);
	return Buf;
}

std::vector<Award> Race::Awards() const
{
	std::vector<Award> A;
	char Buf[64];
	auto Best = [&](const char* Title, auto Score, auto Words, double Least) {
		int Who = -1;
		double Top = Least;
		for (size_t I = 0; I < Riders.size(); ++I)
			if (const double S = Score(Riders[I]); S > Top)
			{
				Top = S;
				Who = int(I);
			}
		if (Who >= 0) A.push_back({Title, Who, Words(Top)});
	};
	const std::vector<Result> Rs = Results();
	if (!Rs.empty() && Rs[0].Place == 1) A.push_back({"Fastest", Rs[0].Rider, TimeText(Rs[0].Time)});
	Best("Top speed", [](const Rider& R) { return R.TopSpeed; }, [&](double V) { std::snprintf(Buf, sizeof Buf, "%.0f km/h", V * 3.6); return std::string(Buf); }, 1.0);
	Best("Biggest jump", [](const Rider& R) { return R.BestAir; }, [&](double V) { std::snprintf(Buf, sizeof Buf, "%.1f s in the air", V); return std::string(Buf); }, 0.3);
	Best("Longest wheelie", [](const Rider& R) { return R.BestWheelie; }, [&](double V) { std::snprintf(Buf, sizeof Buf, "%.1f s", V); return std::string(Buf); }, 0.5);
	Best("Most crashes", [](const Rider& R) { return double(R.Crashes); }, [&](double V) { std::snprintf(Buf, sizeof Buf, "%.0f", V); return std::string(Buf); }, 0.5);
	return A;
}

bool PlaceAt(const std::vector<Sample>& Track, double T, double& X, double& Z)
{
	if (Track.empty()) return false;
	if (T <= Track.front().T)
	{
		X = Track.front().X;
		Z = Track.front().Z;
		return true;
	}
	for (size_t I = 1; I < Track.size(); ++I)
		if (Track[I].T >= T)
		{
			const Sample &A = Track[I - 1], &B = Track[I];
			const double F = B.T > A.T ? (T - A.T) / (B.T - A.T) : 1.0;
			X = A.X + (B.X - A.X) * F;
			Z = A.Z + (B.Z - A.Z) * F;
			return true;
		}
	X = Track.back().X;
	Z = Track.back().Z;
	return true;
}

std::vector<Sample> TrackTo(const std::vector<Sample>& Track, double T)
{
	std::vector<Sample> Out;
	for (const Sample& S : Track)
	{
		if (S.T > T) break;
		Out.push_back(S);
	}
	double X, Z;
	if (!Out.empty() && Out.back().T < T && Track.size() > Out.size() && PlaceAt(Track, T, X, Z)) Out.push_back({float(T), float(X), float(Z), Out.back().Y, 0});
	return Out;
}

bool Bests::Offer(const Race& R)
{
	const std::vector<Result> Rs = R.Results();
	if (Rs.empty() || Rs[0].Place != 1) return false;
	const Rider& W = R.Riders[size_t(Rs[0].Rider)];
	const std::string K = R.D.Key();
	const auto It = ByKey.find(K);
	if (It != ByKey.end() && It->second.Time <= W.FinishT) return false;
	ByKey[K] = {W.FinishT, W.Name, W.Track};
	return true;
}

const Best* Bests::Of(const std::string& Key) const
{
	const auto It = ByKey.find(Key);
	return It == ByKey.end() ? nullptr : &It->second;
}

std::string Bests::Write() const
{
	// One block a best: "best <key> <time> <name>", then "s t x z y flags" a sample, then "end".
	std::ostringstream O;
	for (const auto& KV : ByKey)
	{
		std::string Name = KV.second.Name;
		std::replace(Name.begin(), Name.end(), '\n', ' ');
		O << "best " << KV.first << " " << KV.second.Time << " " << Name << "\n";
		for (const Sample& S : KV.second.Track) O << "s " << S.T << " " << S.X << " " << S.Z << " " << S.Y << " " << int(S.Flags) << "\n";
		O << "end\n";
	}
	return O.str();
}

bool Bests::Read(const std::string& Text)
{
	ByKey.clear();
	std::istringstream In(Text);
	std::string Line, Key;
	Best B;
	bool bIn = false;
	while (std::getline(In, Line))
	{
		std::istringstream L(Line);
		std::string Tag;
		L >> Tag;
		if (Tag == "best")
		{
			L >> Key >> B.Time;
			std::getline(L, B.Name);
			if (!B.Name.empty() && B.Name[0] == ' ') B.Name.erase(0, 1);
			B.Track.clear();
			bIn = true;
		}
		else if (Tag == "s" && bIn)
		{
			Sample S;
			int F = 0;
			L >> S.T >> S.X >> S.Z >> S.Y >> F;
			S.Flags = uint8_t(F);
			B.Track.push_back(S);
		}
		else if (Tag == "end" && bIn)
		{
			ByKey[Key] = B;
			bIn = false;
		}
	}
	return true;
}
} // namespace DeadIronRace
