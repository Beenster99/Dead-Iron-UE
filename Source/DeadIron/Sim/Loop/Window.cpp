// See Window.h.
#include "Loop/Window.h"

#include "Vehicle/SimJson.h"
#include "Weather/Snow.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace DeadIronLoop
{
using DeadIronSim::FWeatherState;

namespace
{
double WindowHard(const FWeatherState& W, const WindowTuning& T)
{
	const int D = std::min(2, std::max(0, int(W.Difficulty)));
	return T.Difficulty[D] > 0.0 ? T.Difficulty[D] : 1.0;
}

// "06:00", and "tomorrow" or "in two days" when it is past midnight.
std::string WindowWhen(double Clock, double In)
{
	const double At = Clock + In;
	const int Days = int(std::floor(At / 24.0));
	double H = std::fmod(At, 24.0);
	if (H < 0) H += 24.0;
	int Hh = int(std::floor(H)), Mm = int(std::lround((H - Hh) * 60.0 / 15.0)) * 15;
	if (Mm >= 60)
	{
		Mm = 0;
		Hh = (Hh + 1) % 24;
	}
	char Buf[32];
	std::snprintf(Buf, sizeof(Buf), "%02d:%02d", Hh, Mm);
	std::string Out = std::string("about ") + Buf;
	if (Days == 1) Out += " tomorrow";
	else if (Days >= 2) Out += " in " + std::to_string(Days) + " days";
	return Out;
}

std::string WindowCap(std::string S)
{
	if (!S.empty() && S[0] >= 'a' && S[0] <= 'z') S[0] = char(S[0] - 'a' + 'A');
	return S;
}
} // namespace

const char* WindowKey(EWindow W)
{
	switch (W)
	{
	case EWindow::Flood: return "flood";
	case EWindow::High: return "high";
	case EWindow::Bog: return "bog";
	default: return "none";
	}
}

const char* ReachKey(EReach R)
{
	switch (R)
	{
	case EReach::Best: return "best";
	case EReach::Hard: return "hard";
	case EReach::Shut: return "shut";
	default: return "open";
	}
}

void WindowTuning::Read(const DeadIronSim::Json& J)
{
	HighFrom = J.Num("highFrom", HighFrom);
	FloodHard = J.Num("floodHard", FloodHard);
	FloodShut = J.Num("floodShut", FloodShut);
	FloodShutKit = J.Num("floodShutKit", FloodShutKit);
	WadeKit = J.Num("wadeKit", WadeKit);
	OpenHard = J.Num("openHard", OpenHard);
	SnowHard = J.Num("snowHard", SnowHard);
	SnowShut = J.Num("snowShut", SnowShut);
	SnowShutKit = J.Num("snowShutKit", SnowShutKit);
	IceHard = J.Num("iceHard", IceHard);
	SnowKit = int(J.Num("snowKit", SnowKit));
	BogHard = J.Num("bogHard", BogHard);
	BogShut = J.Num("bogShut", BogShut);
	BogShutKit = J.Num("bogShutKit", BogShutKit);
	LineKit = J.Num("lineKit", LineKit);
	FrostBest = J.Num("frostBest", FrostBest);
	if (const DeadIronSim::Json* D = J.Get("difficulty"))
		for (size_t I = 0; I < 3 && I < D->Size(); ++I) Difficulty[I] = D->At(I, Difficulty[I]);
	AgeWet = J.Num("ageWet", AgeWet);
	RustWet = J.Num("rustWet", RustWet);
	RustUnder = J.Num("rustUnder", RustUnder);
	GrimeUnder = J.Num("grimeUnder", GrimeUnder);
	RustCap = J.Num("rustCap", RustCap);
	GrimeCap = J.Num("grimeCap", GrimeCap);
	Ahead = J.Num("ahead", Ahead);
	Step = std::max(0.05, J.Num("step", Step));
	if (const DeadIronSim::Json* L = J.Get("lines"))
		for (const auto& KV : L->O)
		{
			std::vector<std::string>& Out = Lines[KV.first];
			Out.clear();
			for (const DeadIronSim::Json& S : KV.second.A)
				if (!S.S.empty()) Out.push_back(S.S);
		}
}

Place PlaceOf(const std::string& Spot, const std::string& Lie, double HeightM, const WindowTuning& T)
{
	Place P;
	P.Height = HeightM;
	if (Spot == "ford" || Lie == "flood") P.Kind = EWindow::Flood;
	else if (HeightM >= T.HighFrom) P.Kind = EWindow::High;
	else if (Spot == "soft" || Lie == "buried") P.Kind = EWindow::Bog;
	return P;
}

void WindowFleet::Add(const Capabilities& C)
{
	WadeM = std::max(WadeM, C.WadeM);
	if (C.WinchKg > 0) WinchLine = std::max(WinchLine, C.WinchLine);
	Snow = std::max(Snow, C.Snow);
	Tracked = Tracked || C.Tracked;
}

double FrostAt(const FWeatherState& W, double HeightM) { return DeadIronSim::GroundSnowOf(W).FrostAt(HeightM); }

Reach ReachOf(const Place& P, const FWeatherState& W, const WindowFleet& F, const WindowTuning& T)
{
	Reach R;
	const double D = WindowHard(W, T);
	switch (P.Kind)
	{
	case EWindow::Flood:
		if (W.Flood >= T.FloodShut * D)
		{
			if (F.WadeM >= T.WadeKit && W.Flood < T.FloodShutKit * D)
			{
				R.At = EReach::Hard;
				R.bKit = true;
				R.Why = "the burn is up over it, but your deepest wader can get through";
			}
			else
			{
				R.At = EReach::Shut;
				R.Why = "the burn is up over it";
			}
		}
		else if (W.Flood >= T.FloodHard * D)
		{
			R.At = EReach::Hard;
			R.Why = "the burn is up";
		}
		else if (W.Open >= std::min(0.99, T.OpenHard * D))
		{
			R.At = EReach::Hard;
			R.Why = "the ground by the water is sodden";
		}
		break;
	case EWindow::High:
	{
		const double S = DeadIronSim::SnowDepthAt(W, P.Height);
		if (S >= T.SnowShut * D)
		{
			if ((F.Snow >= T.SnowKit || F.Tracked) && S < T.SnowShutKit * D)
			{
				R.At = EReach::Hard;
				R.bKit = true;
				R.Why = "deep snow lies up there, but your trucks are fit for it";
			}
			else
			{
				R.At = EReach::Shut;
				R.Why = "deep snow lies up there";
			}
		}
		else if (S >= T.SnowHard * D)
		{
			R.At = EReach::Hard;
			R.Why = "there's snow lying up there";
		}
		else if (W.Ice >= T.IceHard && S > 0.01)
		{
			R.At = EReach::Hard;
			R.Why = "it's icy up there";
		}
		break;
	}
	case EWindow::Bog:
		if (FrostAt(W, P.Height) >= T.FrostBest)
		{
			R.At = EReach::Best;
			R.Why = "the ground is frozen hard";
		}
		else if (W.Open >= std::min(0.99, T.BogShut * D))
		{
			if (F.WinchLine >= T.LineKit && W.Open < std::min(1.0, T.BogShutKit * D))
			{
				R.At = EReach::Hard;
				R.bKit = true;
				R.Why = "the bog is waterlogged, but your longest winch line reaches it from the track";
			}
			else
			{
				R.At = EReach::Shut;
				R.Why = "the bog round it is waterlogged";
			}
		}
		else if (W.Open >= std::min(0.99, T.BogHard * D))
		{
			R.At = EReach::Hard;
			R.Why = "the ground round it is soft and wet";
		}
		break;
	default:
		break;
	}
	return R;
}

int ReachGroup(EReach R) { return R == EReach::Shut ? 2 : R == EReach::Best ? 0 : 1; }

Outlook OutlookOf(const Place& P, const FWeatherState& W, const DeadIronSim::FEstateCalendar& C, const WindowFleet& F, const WindowTuning& T)
{
	Outlook O;
	O.Now = ReachOf(P, W, F, T);
	O.Then = O.Now;
	if (P.Kind == EWindow::None) return O;
	FWeatherState Ahead = W;
	const int Group = ReachGroup(O.Now.At);
	for (double H = T.Step; H <= T.Ahead + 1e-9; H += T.Step)
	{
		DeadIronSim::StepWeather(Ahead, T.Step);
		DeadIronSim::StepSnow(Ahead, C, T.Step);
		const Reach R = ReachOf(P, Ahead, F, T);
		if (ReachGroup(R.At) != Group)
		{
			O.ChangeIn = H;
			O.Then = R;
			break;
		}
	}
	return O;
}

std::string OutlookLine(const Place& P, const Outlook& O, double Clock)
{
	if (P.Kind == EWindow::None) return std::string();
	std::string Out;
	switch (O.Now.At)
	{
	case EReach::Best: Out = "Best now: " + O.Now.Why + "."; break;
	case EReach::Open: Out = "Open."; break;
	case EReach::Hard: Out = "Hard going: " + O.Now.Why + "."; break;
	case EReach::Shut: Out = "Shut: " + O.Now.Why + "."; break;
	}
	if (O.ChangeIn < 0)
	{
		Out += " No change likely in the next two days.";
		return Out;
	}
	const std::string At = WindowWhen(Clock, O.ChangeIn);
	switch (O.Then.At)
	{
	case EReach::Shut: Out += " Likely shut " + At + " (" + O.Then.Why + ")."; break;
	case EReach::Best: Out += " Frost likely by " + At + ": the best time to go."; break;
	default: Out += O.Now.At == EReach::Best ? " The frost likely goes " + At + "." : " Likely open again " + At + "."; break;
	}
	return Out;
}

std::string CallerLine(const Place& P, const Outlook& O, const WindowTuning& T, uint32_t Luck)
{
	if (P.Kind == EWindow::None) return std::string();
	const std::string Base = std::string(WindowKey(P.Kind)) + "." + ReachKey(O.Now.At);
	auto Pick = [&](const std::string& Key) -> std::string {
		const auto It = T.Lines.find(Key);
		if (It == T.Lines.end() || It->second.empty()) return std::string();
		return It->second[Luck % It->second.size()];
	};
	std::string Line = O.ChangeIn >= 0 ? Pick(Base + "." + ReachKey(O.Then.At)) : std::string();
	if (Line.empty()) Line = Pick(Base);
	return Line;
}

std::string SheetLine(const Place& P, const Outlook& O, double Clock) { return WindowCap(OutlookLine(P, O, Clock)); }

void Weathering::Step(const Place& P, const FWeatherState& W, double Dh, const WindowTuning& T)
{
	if (!(Dh > 0.0)) return;
	if (W.Open >= T.AgeWet) WetHours += Dh;
	if (P.Kind == EWindow::Flood && W.Flood >= T.FloodShut) UnderHours += Dh;
}

double Weathering::Rust(const WindowTuning& T) const { return std::min(T.RustCap, WetHours * T.RustWet + UnderHours * T.RustUnder); }
double Weathering::Grime(const WindowTuning& T) const { return std::min(T.GrimeCap, UnderHours * T.GrimeUnder); }

std::string Weathering::Save() const
{
	char Buf[64];
	std::snprintf(Buf, sizeof(Buf), "%.4f,%.4f", WetHours, UnderHours);
	return Buf;
}

bool Weathering::Load(const std::string& Text)
{
	double A = 0, B = 0;
	if (std::sscanf(Text.c_str(), "%lf,%lf", &A, &B) != 2 || !(A >= 0) || !(B >= 0)) return false;
	WetHours = A;
	UnderHours = B;
	return true;
}
} // namespace DeadIronLoop
