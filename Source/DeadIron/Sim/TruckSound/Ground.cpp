#include "TruckSound/Ground.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
namespace
{
const double Pi = 3.141592653589793;
double Clamp(double V, double Lo, double Hi) { return std::min(Hi, std::max(Lo, V)); }

// config.audio.chassis (Dead Iron).
namespace K
{
const double Cool = 0.07;
const double HitFrom = 0.45, HitFull = 2.5, HitStop = 0.02, HitAir = 0.12, HitStep = 0.8;
const double TopoutFrom = 0.9;
const double LashFrom = 180, LashFull = 800;
const double RattleFrom = 0.2, RattleSpeed = 1;
const double SlideFrom = 1.2, SlideFull = 4;
const double WindFrom = 5, WindFull = 22;
const double CreakEase = 0.06, CreakHull = 0.15;
const double CargoKg = 1;
// The joints (creak) and the recordings (samples).
const double Grip0 = 0.93, Grip1 = 0.5, Heal0 = 0.15, Heal1 = 0.7, Rough = 0.008, FreshLeast = 0.06, FreshFull = 0.6;
const double On = 12, Full = 140, Release = 0.08, Spread = 0.04, Rest0 = 0.06, Rest1 = 0.45;
const double GainOf[int(EPieces::Count)] = {0.25, 0.15, 0.22, 0.7, 0.45, 0.4};   // leaf shackle frame bang rattle load
// (0.18.0: "the knocks and squeaks from the vehicle tend to be too far forward in the mix") every creak, knock and
// rattle 6 dB down, so they sit behind the engine.
const double PiecesMix = 0.5;
const double HitBang = 0.3, HitRattle = 0.5, HitLoad = 0.7, HitPieceFull = 1.3, Ring0 = 0.25, Ring1 = 0.6;
const double LooseRough = 16, LooseSpeed = 2.5, LooseGap = 0.05, LooseLen0 = 0.06, LooseLen1 = 0.2, LooseGain = 0.4, LooseBang = 0.45;
} // namespace K
} // namespace

const char* FChassisPieces::SetFor(EPieces P)
{
	switch (P)
	{
	case EPieces::Leaf: return "leaf-metal";
	case EPieces::Shackle: return "";   // (none chosen: the owner's pick)
	case EPieces::Frame: return "frame-girders";
	case EPieces::Bang: return "bang-shed";
	case EPieces::Rattle: return "rattle-truck";
	case EPieces::Load: return "load-scrap";
	default: return "";
	}
}

double Articulation(const std::vector<FChassisWheel>& W)
{
	if (W.size() < 4) return 0;
	double Rear = 0;
	int Axles = 0;
	for (size_t i = 2; i + 1 < W.size(); i += 2)
	{
		Rear += W[i].Length - W[i + 1].Length;
		Axles++;
	}
	return W[0].Length - W[1].Length - Rear / Axles;
}

// ---------------------------------------------------------------- the tracker (chassisModel.ts)

FFeel FChassisTracker::Update(const FChassisIn& T, double Dt)
{
	FFeel Out;
	const size_t N = T.Wheels.size();
	if (Dt <= 0 || Dt > 0.25 || T.Moved > 3 || Length.size() != N) bReady = false;
	const bool bFirst = !bReady;
	if (bFirst)
	{
		Length.assign(N, 0);
		Contact.assign(N, true);
		Air.assign(N, 0);
		AirDrop.assign(N, 0);
		Share.assign(N, 0);
		for (size_t i = 0; i < N; i++)
		{
			Length[i] = T.Wheels[i].Length;
			Contact[i] = T.Wheels[i].bContact;
			Share[i] = T.Wheels[i].Load;
		}
		LastTorque = T.Torque;
		LastTwist = Articulation(T.Wheels);
		LeafFNow = LeafRNow = TwistNow = 0;
		LoadFNow = LoadRNow = 1;
		bReady = true;
	}
	const double Step = std::max(Dt, 1e-3);
	Clock += Dt > 0 && Dt < 0.25 ? Dt : 0;
	auto May = [&](EBlow B) {
		const int I = int(B);
		if (bFirst || Clock - LastAt[I] < K::Cool) return false;
		LastAt[I] = Clock;
		return true;
	};
	double Work = 0, LeafF = 0, LeafR = 0, OnF = 0, OnR = 0, StandF = 0, StandR = 0;
	for (size_t i = 0; i < N; i++)
	{
		const FChassisWheel& W = T.Wheels[i];
		const double Len = W.Length;
		const double Comp = (Length[i] - Len) / Step;
		Work += std::fabs(Comp);
		if (!W.bContact) Air[i] += Dt;
		// (The fastest its hub came down while it was off the ground, and as it touched.)
		if (!W.bContact || !Contact[i]) AirDrop[i] = std::max(AirDrop[i], W.Drop);
		const double Aired = Air[i];
		const double Sh = Share[i];
		const bool bOnStop = Len <= T.MinLength + K::HitStop;
		auto Loud = [](double V) { return Clamp(V / K::HitFull, 0.08, 1.5); };
		if (!bFirst)
		{
			if (W.bContact && !Contact[i] && Aired >= K::HitAir)
			{
				const double Fell = 9.81 * std::min(Aired, 0.8) * 0.5;
				const double V = std::max(Comp, T.bHubSpeed ? std::min(AirDrop[i], 2.0 * Fell) : Fell);
				if (V > K::HitFrom && May(EBlow::Landing)) Out.Blows.push_back({EBlow::Landing, Loud(V) * (bOnStop ? 1.25 : 1), int(i)});
			}
			else if (W.bContact && Comp > K::HitFrom && bOnStop)
			{
				if (May(EBlow::Bump)) Out.Blows.push_back({EBlow::Bump, Loud(Comp), int(i)});
			}
			else if (W.bContact && Comp > K::HitFrom && Sh > 500 && W.Load - Sh > K::HitStep * Sh)
			{
				if (May(EBlow::Knock)) Out.Blows.push_back({EBlow::Knock, Loud(Comp), int(i)});
			}
			else if (-Comp > K::TopoutFrom && Len >= T.MaxLength - 0.015)
			{
				if (May(EBlow::Topout)) Out.Blows.push_back({EBlow::Topout, Loud(-Comp), int(i)});
			}
			if (W.bContact || Contact[i])
			{
				if (i < 2)
				{
					if (std::fabs(Comp) > std::fabs(LeafF)) LeafF = Comp;
				}
				else if (std::fabs(Comp) > std::fabs(LeafR))
					LeafR = Comp;
			}
		}
		if (i < 2)
		{
			OnF += W.bContact ? W.Load : 0;
			StandF += Sh;
		}
		else
		{
			OnR += W.bContact ? W.Load : 0;
			StandR += Sh;
		}
		if (W.bContact) Air[i] = 0, AirDrop[i] = 0;
		Length[i] = Len;
		Contact[i] = W.bContact;
		Share[i] = Sh + (W.Load - Sh) * std::min(1.0, Dt / 1.2);
	}
	const double Tw = Articulation(T.Wheels);
	const double TwistRate = bFirst ? 0 : (Tw - LastTwist) / Step;
	LastTwist = Tw;
	const double Leaves = T.bTracked ? 0 : 1;
	const double EaseC = std::min(1.0, Dt / K::CreakEase);
	LeafFNow += (Clamp(LeafF, -3, 3) * Leaves - LeafFNow) * EaseC;
	LeafRNow += (Clamp(LeafR, -3, 3) * Leaves - LeafRNow) * EaseC;
	LoadFNow += (Clamp(StandF > 100 ? OnF / StandF : 1, 0, 3) - LoadFNow) * EaseC;
	LoadRNow += (Clamp(StandR > 100 ? OnR / StandR : 1, 0, 3) - LoadRNow) * EaseC;
	TwistNow += (Clamp(TwistRate, -3, 3) * (T.bTracked ? K::CreakHull : 1) - TwistNow) * EaseC;
	// The driveline's slack: the torque through the clutch jumping is a clunk.
	const double Jump = std::fabs(T.Torque - LastTorque);
	LastTorque = T.Torque;
	if (!bFirst && T.bLocked && Jump > K::LashFrom && May(EBlow::Lash))
		Out.Blows.push_back({EBlow::Lash, Clamp((Jump - K::LashFrom) / (K::LashFull - K::LashFrom), 0.1, 1.2), -1});

	const double Avg = N > 0 ? Work / N : 0;
	RoughNow += (Clamp(Avg / 0.6, 0, 1) - RoughNow) * std::min(1.0, Dt / (Avg / 0.6 > RoughNow ? 0.08 : 0.4));
	const double V = std::fabs(T.Speed);
	const double Moving = Clamp((V - K::RattleSpeed) / 2, 0, 1);
	const double Rattle = RoughNow > K::RattleFrom ? Clamp((RoughNow - K::RattleFrom) / (1 - K::RattleFrom), 0, 1) * Moving : 0;

	const double Goal[4] = {T.Surface == 0 ? 1.0 : 0.0, T.Surface == 1 ? 1.0 : 0.0, T.Surface == 3 ? 1.0 : 0.0, T.Surface == 2 ? 1.0 : 0.0};
	const double Ease = std::min(1.0, Dt / 0.35);
	for (int k = 0; k < 4; k++) G[k] += (Goal[k] - G[k]) * Ease;
	int Down = 0;
	double Soft = 0, Spin = 0;
	for (const FChassisWheel& W : T.Wheels)
	{
		if (!W.bContact) continue;
		Down++;
		Soft += W.Soft;
		Spin = std::max(Spin, std::fabs(W.Slip));
	}
	const double On = N > 0 ? double(Down) / N : 0;
	const double Lateral = V > 1.5 || std::fabs(T.Side) > 1.2 ? std::fabs(T.Side) : 0;
	const double Slide = On * std::max(Clamp((Spin - K::SlideFrom) / K::SlideFull, 0, 1), Clamp((Lateral - K::SlideFrom) / K::SlideFull, 0, 1));
	const double Working = Clamp((std::max(V, Spin) - 0.2) / 1.3, 0, 1);
	const double Squelch = Down > 0 ? Clamp((Soft / Down - 0.4) / 0.5, 0, 1) * Working : 0;
	const double Scrape = Clamp(T.Touching / 3.0, 0, 1) * Clamp(V / 2.5, 0, 1);

	Out.Speed = V < 0.25 ? 0 : V;
	Out.On = On;
	Out.Grass = G[0] * On;
	Out.Gravel = G[1] * On;
	Out.Earth = G[2] * On;
	Out.Tarmac = G[3] * On;
	Out.Slide = Slide;
	Out.Squelch = Squelch;
	Out.Rough = RoughNow;
	Out.Rattle = Rattle;
	Out.Scrape = Scrape;
	const double Wd = Clamp((V - K::WindFrom) / (K::WindFull - K::WindFrom), 0, 1);
	Out.Wind = Wd * Wd;
	Out.LeafF = LeafFNow;
	Out.LeafR = LeafRNow;
	Out.LoadF = LoadFNow;
	Out.LoadR = LoadRNow;
	Out.Twist = TwistNow;
	Out.Wear = Clamp(T.Age, 0, 1);
	Out.Cargo = T.CargoKg >= K::CargoKg ? 1 : 0;
	Out.Loose = Clamp(T.Loose, 0, 1);
	return Out;
}

// ---------------------------------------------------------------- the voice (groundProcessor.js)

double FGroundVoice::Rnd()
{
	uint32_t X = Seed;
	X ^= X << 13;
	X ^= X >> 17;
	X ^= X << 5;
	Seed = X;
	return double(X) / 4294967296.0;
}

FGroundVoice::FMode FGroundVoice::Mode(double Hz, double T60, double Share) const
{
	const double W = 2 * Pi * std::min(Hz, Rate * 0.45) / Rate, R = std::exp(-6.91 / (T60 * Rate));
	FMode M;
	M.C = 2 * R * std::cos(W);
	M.R2 = R * R;
	M.K = std::sin(W) * Share;
	return M;
}

void FGroundVoice::Band(FBandS& F, double Hz, double Wide) const
{
	const double R = std::exp(-Pi * Wide / Rate);
	F.C = 2 * R * std::cos(2 * Pi * Hz / Rate);
	F.R2 = R * R;
	F.B = (1 - R) * 1.5;
}

void FGroundVoice::TuneGrain(FGrain& V)
{
	const double Hz = V.Lo * std::pow(V.Ratio, Rnd());
	Band(V, Hz, Hz * 0.3);
	V.B = 1 - std::sqrt(V.R2);
}

FGroundVoice::FJoint FGroundVoice::Joint(const FCreakSpec& C, double Cs, int Param, int Load, bool bFrame)
{
	FJoint J;
	J.Param = Param;
	J.Load = Load;
	J.bFrame = bFrame;
	J.Gain = C.Gain;
	J.W0 = (2 * Pi * (C.Hz / std::pow(Cs, 0.75)) * (0.85 + 0.3 * Rnd())) / Rate;
	J.W2 = J.W0 * J.W0;
	J.Damp = 2 * C.Damp * J.W0;
	J.Zeta2 = 2 * C.Damp;
	J.Xs = C.Slip * 0.001 * Cs * (0.8 + 0.4 * Rnd());
	J.Vs = C.Stribeck / Rate;
	J.Play = C.Play * 0.001 * Cs * (0.7 + 0.6 * Rnd());
	J.K1 = 35 + 50 * Rnd();
	J.K2 = 90 + 80 * Rnd();
	J.P1 = 6.28 * Rnd();
	J.P2 = 6.28 * Rnd();
	J.W2T = J.W0 * J.W0;
	return J;
}

FGroundVoice::FGroundVoice(double InRate, double Size, double InCreakSize, const FChassisPieces* InPieces, uint32_t InSeed)
	: Rate(InRate), SizeNow(Size > 0 ? Size : 1), CreakSize(InCreakSize > 0 ? InCreakSize : 1), Pieces(InPieces), Seed(InSeed ? InSeed : 22222u)
{
	const double Sr = Rate;
	Ping.Lo = 1500;
	Ping.Ratio = 4200.0 / 1500.0;
	Ping.D = std::exp(-1 / (0.02 * Sr));
	TuneGrain(Ping);
	auto Dry = [Sr](double Hp) {
		FDry D;
		D.Hk = 1 - std::exp(-2 * Pi * Hp / Sr);
		return D;
	};
	GravelV = Dry(320);
	GritV = Dry(1400);
	KnockV = Dry(90);
	EarthV = Dry(110);
	GrassV = Dry(1200);
	RaspV = Dry(400);
	Carcass[0] = Mode(92 / SizeNow, 0.05, 1);
	Carcass[1] = Mode(205 / SizeNow, 0.035, 0.6);
	Band(Sizzle, 1150, 900);
	Band(Scrub, 1700, 1500);
	const double BodyM[8][3] = {{31, 0.34, 1}, {47, 0.3, 0.9}, {71, 0.27, 0.75}, {104, 0.22, 0.6}, {152, 0.17, 0.45}, {228, 0.13, 0.32}, {352, 0.1, 0.2}, {540, 0.07, 0.12}};
	for (const auto& M : BodyM) Body.push_back(Mode(M[0] / SizeNow, M[1], M[2]));
	const double SteelM[6][3] = {{430, 0.13, 1}, {690, 0.11, 0.9}, {1090, 0.09, 0.8}, {1620, 0.075, 0.6}, {2380, 0.055, 0.45}, {3450, 0.04, 0.3}};
	for (const auto& M : SteelM) Steel.push_back(Mode(M[0] / std::sqrt(SizeNow), M[1], M[2]));
	const double TinM[5][3] = {{190, 0.14, 1}, {305, 0.12, 0.8}, {470, 0.09, 0.7}, {820, 0.07, 0.5}, {1310, 0.05, 0.35}};
	for (const auto& M : TinM) Tin.push_back(Mode(M[0], M[1], M[2]));
	// The rubbing joints (config.audio.chassis.creak), dealt from a stream of their own.
	const FCreakSpec Leaf{850, 0.15, 10, 0.03, 0.05, 1}, Shackle{1300, 0.07, 6, 0.02, 0.03, 0.6}, Mount{650, 0.25, 12, 0.04, 0.06, 1}, Cab{1200, 0.1, 8, 0.03, 0.04, 0.7};
	const uint32_t Kept = Seed;
	Seed = (Kept ^ 0x9e3779b9u) ? (Kept ^ 0x9e3779b9u) : 1u;
	const double Cs = CreakSize;
	Joints.push_back(Joint(Leaf, Cs, 0, 0, false));
	Joints.push_back(Joint(Shackle, Cs, 0, 0, false));
	Joints.push_back(Joint(Leaf, Cs, 1, 1, false));
	Joints.push_back(Joint(Shackle, Cs, 1, 1, false));
	Joints.push_back(Joint(Mount, Cs, 2, -1, true));
	Joints.push_back(Joint(Cab, Cs, 2, -1, true));
	Seed = Kept;
	const EPieces Sets[6] = {EPieces::Leaf, EPieces::Shackle, EPieces::Leaf, EPieces::Shackle, EPieces::Frame, EPieces::Frame};
	for (size_t i = 0; i < Joints.size(); i++) Joints[i].Set = Sets[i];
	RelK = 1 - std::exp(-1 / (K::Release * Sr));
	Voices_.resize(12);
	Bursts.reserve(40);
	Pulses.reserve(8);
	Later.reserve(12);
	S.Wear = 0.5;
	Want.Wear = 0.5;
}

int FGroundVoice::Slips() const
{
	int N = 0;
	for (const FJoint& J : Joints) N += J.SlipCount;
	return N;
}

int FGroundVoice::Voices() const
{
	int N = 0;
	for (const FVoice& V : Voices_) N += V.bOn ? 1 : 0;
	return N;
}

void FGroundVoice::Set(const FFeel& F)
{
	Want = F;
	Want.Blows.clear();
	for (const FBlow& B : F.Blows) Strike(B.Kind, std::min(1.5, B.Mag));
}

// The recorded surfaces' levels: each loop (levelled to -14 dBFS rms) times its level here is as loud as the computed
// stream it replaces (SimTest truck_sound_test, "Recorded ground"); (10 Dec 2026) the same for the lugs, rumble, slide,
// air and scrape loops, and the stones', thuds' and clanks' takes (-20 dBFS over their loudest 50 ms).
namespace RecG
{
constexpr double Gravel = 0.316, Earth = 0.0596, Grass = 0.0155, Mud = 0.0313;
constexpr double Lugs = 14.3, Rumble = 0.127, Howl = 1.35, Air = 0.724, Scrape = 0.0285;
constexpr double Stones = 0.211, Thud = 0.00646, Clank = 0.00646, Kick = 1.86;
}

bool FGroundVoice::Take(const std::vector<std::vector<float>>& Set, int Which, double Air, double Str)
{
	const int N = int(Set.size());
	if (N == 0) return false;
	if (Air <= 0 && Str <= 0) return true;
	int I = int(Rnd() * N) % N;
	if (N > 1 && I == LastTake[Which]) I = (I + 1) % N;
	LastTake[Which] = I;
	for (FTakeV& T : TakesV)
		if (!T.S)
		{
			T = {&Set[size_t(I)], 0.0, Air, Str};
			return true;
		}
	if (TakesV.size() < 24) TakesV.push_back({&Set[size_t(I)], 0.0, Air, Str});
	return true;
}

double FGroundVoice::RecLoop(const std::vector<float>& X, int Which, double Speed)
{
	const size_t Nx = X.size();
	if (Nx < 2) return 0;
	double& P = GPos[Which];
	const size_t I = size_t(P);
	const double F = P - double(I);
	const double Y = X[I % Nx] * (1 - F) + X[(I + 1) % Nx] * F;
	P += Speed * Rec->Rate / Rate;
	if (P >= double(Nx)) P -= double(Nx);
	return Y;
}

void FGroundVoice::Strike(EBlow Kind, double Mag)
{
	const double Sr = Rate, Gb = 1;   // (levels.blows)
	auto Push = [&](double Ms, double Amp, double Bd, double St, double Tn) {
		// Recorded: a thud into her body (through her frame more than the air) and her steel and tin ringing.
		if (Rec && !Rec->Thud.empty() && !Rec->Clank.empty())
		{
			const double G = Amp * Gb * std::sqrt(std::max(1.0, Ms));
			if (Bd > 0.02) Take(Rec->Thud, 1, 0.4 * RecG::Thud * G * Bd, RecG::Thud * G * Bd);
			if (St + Tn > 0.05) Take(Rec->Clank, 2, RecG::Clank * G * (0.8 * St + 0.6 * Tn), RecG::Clank * G * (0.35 * St + 0.5 * Tn));
			return;
		}
		const int NN = std::max(8, int(std::lround(Ms * (0.7 + 0.7 * Rnd()) * 0.001 * Sr)));
		if (Pulses.size() < 8) Pulses.push_back({0, NN, (Amp * Gb * 0.013) / NN, Bd, St, Tn});
		for (size_t j = 0; j < Body.size(); j++) Body[j].Take = (0.35 + 1.1 * Rnd()) * (j > 0 && Rnd() < 0.4 ? -1 : 1);
		for (FMode& M : Steel) M.Take = 0.3 + 1.4 * Rnd();
		for (FMode& M : Tin) M.Take = 0.3 + 1.4 * Rnd();
		Live = Sr * 1.2;
	};
	auto Settle = [&](int Count, double M2) {
		for (int i = 0; i < Count && Later.size() < 12; i++) Later.push_back({int(std::lround((0.03 + 0.2 * Rnd() * Rnd()) * Sr)), M2 * (0.3 + 0.7 * Rnd())});
	};
	switch (Kind)
	{
	case EBlow::Bump:
		Push(14, 60 * Mag, 1, 0.05, 0.25);
		Push(3, 9 * Mag, 0.2, 0.5, 0.3);
		Settle(int(std::lround(2 * Mag)), 0.25 * Mag);
		Hit(Mag);
		break;
	case EBlow::Landing:
		Push(22, 75 * Mag, 1, 0.04, 0.3);
		Push(4, 12 * Mag, 0.2, 0.7, 0.5);
		Settle(1 + int(std::lround(3 * Mag)), 0.4 * Mag);
		Hit(Mag);
		break;
	case EBlow::Knock:
		Push(5, 13 * Mag, 0.6, 0.35, 0.2);
		Push(1.2, 9 * Mag, 0, 0.6, 0.15);
		break;
	case EBlow::Topout:
		Push(1.5, 12 * Mag, 0.1, 1, 0.2);
		Push(8, 9 * Mag, 0.5, 0, 0.1);
		break;
	case EBlow::Lash:
		Push(6, 12 * Mag, 0.7, 0.25, 0.05);
		Push(1, 5 * Mag, 0, 0.8, 0);
		break;
	case EBlow::Settle: Push(1.5 + 2 * Rnd(), 6 * Mag, 0.05, Rnd(), Rnd()); break;
	}
}

void FGroundVoice::Hit(double Mag)
{
	const double Sr = Rate;
	auto Kf = [Mag](double From) { return Clamp((Mag - From) / (K::HitPieceFull - From), 0, 1); };
	if (Mag >= K::HitBang)
	{
		const double U = Kf(K::HitBang);
		Sound(EPieces::Bang, U, K::GainOf[int(EPieces::Bang)] * (0.25 + 0.75 * std::pow(U, 0.7)), 0.006 * Sr, 0, 1, 0.6, nullptr);
	}
	if (Mag >= K::HitRattle)
	{
		const double U = Kf(K::HitRattle);
		Sound(EPieces::Rattle, U, K::GainOf[int(EPieces::Rattle)] * (0.3 + 0.7 * U) * (0.5 + 0.5 * S.Wear), 0.035 * Sr, (K::Ring0 + (K::Ring1 - K::Ring0) * U) * Sr, 1, 0.5, nullptr);
	}
	if (Mag >= K::HitBang && S.Loose > 0.01)
	{
		const double U = Kf(K::HitBang);
		Sound(EPieces::Bang, U, K::LooseBang * std::sqrt(S.Loose) * (0.3 + 0.7 * U), (0.01 + 0.03 * Rnd()) * Sr, 0, 1, 0.5, nullptr);
	}
	if (Mag >= K::HitLoad && S.Cargo > 0.5)
	{
		const double U = Kf(K::HitLoad);
		Sound(EPieces::Load, U, K::GainOf[int(EPieces::Load)] * (0.3 + 0.7 * U), 0.05 * Sr, (0.3 + 0.3 * U) * Sr, 1, 0.4, nullptr);
	}
}

FGroundVoice::FVoice* FGroundVoice::Sound(EPieces Set, double E, double Gain, double Wait, double Len, double AirShare, double StrShare, FJoint* J)
{
	const FPieceSet* Ps = Pieces ? &Pieces->Sets[int(Set)] : nullptr;
	if (!Ps || Ps->Empty()) return nullptr;
	FVoice* V = nullptr;
	for (FVoice& X : Voices_)
		if (!X.bOn)
		{
			V = &X;
			break;
		}
	if (!V) return nullptr;
	const int N = int(Ps->N.size()), Last = LastPiece[int(Set)];
	int Best = 0;
	double Score = 9;
	for (int i = 0; i < N; i++)
	{
		if (i == Last && N > 1) continue;
		const double Sc = std::fabs(Ps->E[i] - E) + 0.3 * Rnd();
		if (Sc < Score)
		{
			Score = Sc;
			Best = i;
		}
	}
	LastPiece[int(Set)] = Best;
	V->bOn = true;
	V->D = Ps;
	V->Pos = Ps->At[Best];
	V->End = double(Ps->At[Best] + Ps->N[Best]);
	// (Slower and lower for a heavy truck; the recording's own rate against ours.)
	V->Step = (1 / CreakSize) * (1 + K::Spread * (Rnd() * 2 - 1)) * (Ps->Rate / Rate);
	V->Gain = Gain * K::PiecesMix;
	V->G = J ? 0 : V->Gain;
	V->Wait = int(Wait);
	V->Air = AirShare;
	V->Str = StrShare;
	V->Joint = J;
	V->Fade = Len > 0 ? Len : 0;
	V->FadeK = 1;
	return V;
}

void FGroundVoice::LooseBlock(int N)
{
	const double Sr = Rate;
	if (LooseWait > 0) LooseWait -= N;
	if (S.Loose < 0.01 || LooseWait > 0) return;
	const double V = S.Speed, Shake = std::min(1.0, S.Rough * 3);
	const double RateNow = S.Loose * (K::LooseRough * S.Rough + K::LooseSpeed * std::min(1.0, V / 10)) * (V > 0.3 || S.Rough > 0.02 ? 1 : 0);
	if (RateNow <= 0 || Rnd() >= (RateNow * N) / Sr) return;
	const double U = std::min(1.0, 0.25 + 0.75 * Shake) * (0.5 + 0.5 * Rnd());
	const double Len = (K::LooseLen0 + (K::LooseLen1 - K::LooseLen0) * Rnd() * Shake) * Sr;
	if (Sound(EPieces::Rattle, U, K::LooseGain * (0.35 + 0.65 * U) * (0.5 + 0.5 * std::sqrt(S.Loose)), Rnd() * N, Len, 1, 0.6, nullptr))
		LooseWait = K::LooseGap * Sr * (0.6 + 0.8 * Rnd());
}

void FGroundVoice::VoiceSample()
{
	double A = 0, B = 0;
	for (FVoice& V : Voices_)
	{
		if (!V.bOn) continue;
		if (V.Wait > 0)
		{
			V.Wait--;
			continue;
		}
		if (V.Joint) V.G += (V.Gain * V.Joint->Level - V.G) * RelK;
		if (V.Fade > 0)
		{
			V.Fade--;
			if (V.Fade < 0.2 * Rate) V.FadeK *= 0.9995;
		}
		const std::vector<float>& D = V.D->Data;
		const int I = int(V.Pos);
		const double F = V.Pos - I;
		const double D0 = I < int(D.size()) ? D[I] : 0, D1 = I + 1 < int(D.size()) ? D[I + 1] : D0;
		const double X = (D0 + (D1 - D0) * F) * V.G * V.FadeK;
		A += X * V.Air;
		B += X * V.Str;
		V.Pos += V.Step;
		if (V.Pos >= V.End - 1 || (V.Joint && V.G < 1e-4 && V.Joint->Level <= 0) || (V.Fade <= 0 && V.FadeK < 1))
		{
			V.bOn = false;
			if (V.Joint && V.Joint->Voice == &V) V.Joint->Voice = nullptr;
			V.Joint = nullptr;
		}
	}
	VAir = A;
	VStr = B;
}

bool FGroundVoice::NearEnd(const FVoice* V) const { return !V->bOn || V->End - V->Pos < 0.06 * Rate * V->Step; }

bool FGroundVoice::CreakBlock()
{
	const double Wear = S.Wear, Sr = Rate;
	const double Fresh = K::FreshLeast + (1 - K::FreshLeast) * std::min(1.0, Wear / K::FreshFull);
	const double Blk = 128 / Sr;
	const double Ease = 1 - std::exp(-Blk / 0.04), On = K::On / CreakSize, Full = K::Full / CreakSize;
	const double Params[3] = {S.LeafF, S.LeafR, S.Twist};
	const double Loads[2] = {S.LoadF, S.LoadR};
	for (FJoint& J : Joints)
	{
		J.RateNow += (J.Count / Blk - J.RateNow) * Ease;
		J.Count = 0;
		J.Level = J.RateNow < On ? 0 : std::min(1.0, (J.RateNow - On) / (Full - On)) * Fresh;
		if (J.Rest > 0) J.Rest -= 128;
		if (J.Level > 0 && J.Rest <= 0 && (!J.Voice || NearEnd(J.Voice)))
		{
			const double AirS = J.bFrame ? 0.4 : 1, StrS = J.bFrame ? 1.2 : 0.5;
			const double Press = J.Load >= 0 ? std::sqrt(std::min(2.0, std::max(0.05, Loads[J.Load]))) : 1;
			if (FVoice* V = Sound(J.Set, J.Level, K::GainOf[int(J.Set)] * J.Amp * Press, 0, 0, AirS, StrS, &J))
			{
				J.Voice = V;
				const double Gap = (J.bFrame ? K::Rest1 : K::Rest0) * (0.5 + Rnd()) * (1.3 - 0.6 * J.Level);
				J.Rest = (V->End - V->Pos) / V->Step + Gap * Sr;
			}
		}
		const double U = Params[J.Param];
		J.Pos += U * Blk;
		double Dz = 0;
		if (J.Pos - J.Z > J.Play)
		{
			Dz = J.Pos - J.Play - J.Z;
			J.Z += Dz;
		}
		else if (J.Z - J.Pos > J.Play)
		{
			Dz = J.Pos + J.Play - J.Z;
			J.Z += Dz;
		}
		J.VT = std::fabs(Dz) < 0.004 * Blk ? 0 : Dz / 128;
		const double A = 0.5 + 0.5 * std::sin(J.Z * J.K1 + J.P1) * std::sin(J.Z * J.K2 + J.P2);
		const double Dry = K::Grip0 + (K::Grip1 - K::Grip0) * Wear;
		const double Bite = Clamp((A - 0.82 + 0.25 * Wear) / 0.12, 0, 1);
		J.RT = 1 - (1 - Dry) * Bite;
		const double Load = J.Load >= 0 ? std::max(0.05, Loads[J.Load]) : 1;
		J.HoldT = J.Xs * Load * (0.75 + 0.5 * A);
		const double Stiff = (0.82 + 0.18 * std::min(2.0, Load)) * (0.94 + 0.12 * A), W = J.W0 * Stiff;
		J.W2T = W * W;
		J.HealTo = 1 + K::Heal0 + (K::Heal1 - K::Heal0) * Wear;
		J.Rough = K::Rough * Wear * Bite;
		J.Amp = J.Gain;   // (levels.creak, levels.frame: 1)
		if (J.VT != 0 || !J.bStuck)
		{
			J.Live = Sr * 0.5;
			CLive = Sr * 0.6;
		}
	}
	return CLive > 0;
}

void FGroundVoice::CreakSample()
{
	const double Loads[2] = {S.LoadF, S.LoadR};
	for (FJoint& J : Joints)
	{
		if (J.Live <= 0) continue;
		J.Live--;
		const double V = (J.V += (J.VT - J.V) * 0.01);
		J.Hold += (J.HoldT - J.Hold) * 0.01;
		J.R += (J.RT - J.R) * 0.01;
		J.W2 += (J.W2T - J.W2) * 0.01;
		J.Damp = J.Zeta2 * std::sqrt(J.W2);
		if (J.bStuck)
		{
			J.Y = V;
			J.X += V;
			J.Heal += (J.HealTo - J.Heal) * 0.00002;
			const double F = J.W2 * J.X + J.Damp * V;
			if (F > J.W2 * J.Hold * J.Heal || -F > J.W2 * J.Hold * J.Heal)
			{
				J.bStuck = false;
				J.Count += J.Heal * (J.Load >= 0 ? std::min(2.0, std::max(0.05, Loads[J.Load])) : 1);
				J.Heal = 1;
				J.SlipCount++;
			}
		}
		else
		{
			const double Rel = V - J.Y, Q = Rel / J.Vs;
			double Mu = J.R + (1 - J.R) / (1 + Q * Q);
			if (J.Rough > 0) Mu *= 1 + J.Rough * (Rnd() * 2 - 1);
			const double A = (Rel > 0 ? Mu : -Mu) * J.W2 * J.Hold - J.W2 * J.X - J.Damp * J.Y;
			J.Y += A;
			J.X += J.Y;
			if ((V - J.Y) * Rel <= 0)
			{
				const double F = J.W2 * J.X + J.Damp * V;
				if (J.R < 0.97 && F < 0.97 * J.W2 * J.Hold && -F < 0.97 * J.W2 * J.Hold)
				{
					J.bStuck = true;
					J.Y = V;
				}
			}
		}
	}
	CLive--;
}

void FGroundVoice::Crunch(FDry& V, double Amp, double N0, double N1, double Gap0, double Gap1, double Tau0, double Tau1, double Bright0, double Bright1)
{
	if (Bursts.size() >= 40) return;
	const double U = Rnd();
	const int N = int(std::lround(N0 + (N1 - N0) * U * U));
	const double Span = (Gap0 + (Gap1 - Gap0) * Rnd()) * Rate;
	const double Grow = 1.12 + 0.12 * Rnd();
	const double First = N > 1 ? Span * (Grow - 1) / (std::pow(Grow, N - 1) - 1) : 0;
	const double Big = Rnd();
	FBurst B;
	B.V = &V;
	B.N = N;
	B.Next = 0;
	B.Gap = std::max(2.0, First);
	B.Grow = Grow;
	B.Amp = Amp * (0.3 + 1.1 * Big * Big);
	B.Fall = 0.82 + 0.12 * Rnd();
	B.Tau0 = Tau0;
	B.Tau1 = Tau1;
	B.Bright0 = Bright0;
	B.Bright1 = Bright1 * (1 - 0.4 * Big);
	Bursts.push_back(B);
}

void FGroundVoice::RunBursts()
{
	for (int j = int(Bursts.size()) - 1; j >= 0; j--)
	{
		FBurst& B = Bursts[j];
		if (--B.Next > 0) continue;
		Click(*B.V, B.Amp * (0.35 + 0.65 * Rnd()), B.Tau0 + (B.Tau1 - B.Tau0) * Rnd(), B.Bright0 * std::pow(B.Bright1 / B.Bright0, Rnd()));
		B.Amp *= B.Fall;
		B.Next = B.Gap * (0.5 + Rnd());
		B.Gap *= B.Grow;
		if (--B.N <= 0) Bursts.erase(Bursts.begin() + j);
	}
}

void FGroundVoice::Click(FDry& V, double Amp, double Ms, double Hz) const
{
	V.E += Amp;
	V.D = std::exp(-1 / (Ms * 0.001 * Rate));
	V.Lk = 1 - std::exp(-2 * Pi * std::min(Hz, Rate * 0.45) / Rate);
}

double FGroundVoice::DrySample(FDry& V, double N)
{
	if (V.E < 1e-6 && std::fabs(V.Lp) < 1e-7)
	{
		V.E = 0;
		return 0;
	}
	V.Lp += (N * V.E - V.Lp) * V.Lk;
	V.E *= V.D;
	V.Hs += (V.Lp - V.Hs) * V.Hk;
	return V.Lp - V.Hs;
}

double FGroundVoice::GrainSample(FGrain& V, double P, double Amp)
{
	if (P > 0 && Rnd() < P)
	{
		TuneGrain(V);
		const double U = Rnd();
		V.E += Amp * U * U * U * 4;
	}
	const double Y = V.C * V.Y1 - V.R2 * V.Y2 + V.B * (Rnd() * 2 - 1) * V.E;
	V.E *= V.D;
	V.Y2 = V.Y1;
	V.Y1 = Y;
	return Y;
}

void FGroundVoice::Kick(std::vector<FMode>& Set, double Amp)
{
	if (Rec && !Rec->Clank.empty() && Take(Rec->Clank, 2, RecG::Kick * Amp * 0.7, RecG::Kick * Amp * 0.4)) return;
	FMode& M = Set[size_t(Rnd() * Set.size()) % Set.size()];
	M.Y1 += Amp * M.K * (Rnd() < 0.5 ? -1 : 1);
}

// The recorded surfaces' levels: each loop (levelled to -14 dBFS rms) times its level here is as loud as the computed
// stream it replaces (SimTest truck_sound_test, "Recorded ground").

void FGroundVoice::Render(float* AirOut, float* StrOut, int N)
{
	for (int At = 0; At < N; At += 128) Block(AirOut + At, StrOut ? StrOut + At : nullptr, std::min(128, N - At));
}

void FGroundVoice::Block(float* AirO, float* StrO, int N)
{
	const double Sr = Rate;
	// The frame's numbers, eased (a frame is long beside a sample).
	{
		auto E = [](double& Now, double To) { Now += (To - Now) * 0.25; };
		E(S.Speed, Want.Speed);
		E(S.Gravel, Want.Gravel);
		E(S.Grass, Want.Grass);
		E(S.Earth, Want.Earth);
		E(S.Tarmac, Want.Tarmac);
		E(S.Slide, Want.Slide);
		E(S.Squelch, Want.Squelch);
		E(S.Rough, Want.Rattle);   // (the processor's "rough" is the feel's rattle)
		E(S.Scrape, Want.Scrape);
		E(S.Wind, Want.Wind);
		E(S.LeafF, Want.LeafF);
		E(S.LeafR, Want.LeafR);
		E(S.Twist, Want.Twist);
		E(S.Wear, Want.Wear);
		E(S.LoadF, Want.LoadF);
		E(S.LoadR, Want.LoadR);
		E(S.Cargo, Want.Cargo);
		E(S.Loose, Want.Loose);
	}
	const double V = S.Speed;
	const bool bQuiet = V < 0.08 && S.Slide < 0.01 && S.Scrape < 0.005 && S.Wind < 0.003;
	const bool bCreaking = CreakBlock();
	LooseBlock(N);
	bool bVoicing = false;
	for (const FVoice& X : Voices_)
		if (X.bOn)
		{
			bVoicing = true;
			break;
		}
	bool bTaking = false;
	for (const FTakeV& T : TakesV)
		if (T.S)
		{
			bTaking = true;
			break;
		}
	if (bQuiet && !bCreaking && !bVoicing && !bTaking && Live <= 0 && Later.empty() && Creaks.empty())
	{
		std::fill(AirO, AirO + N, 0.f);
		if (StrO) std::fill(StrO, StrO + N, 0.f);
		return;
	}
	const double Sl = S.Slide;
	const double Go = std::max(V, Sl * 6);
	const double Loud = std::pow(std::min(1.0, Go / 12), 0.35);
	const double PerS = 1 / Sr;
	const double Gv = S.Gravel, Er = S.Earth, Gs = S.Grass;
	// The recorded surfaces (when read): each loop's level from the same shares the computed streams used, its speed
	// with how fast she goes (0.75 to 1.4 times).
	const bool bRec = Rec != nullptr && Rec->Any();
	double RL[4] = {0, 0, 0, 0}, RStep = 0;
	if (bRec)
	{
		RL[0] = Rec->Gravel.empty() ? 0 : RecG::Gravel * Gv * Loud * (1 + 0.9 * Sl);
		RL[1] = Rec->Earth.empty() ? 0 : RecG::Earth * (Er + Gs * Sl) * Loud * (1 + Sl) * (1 - 0.8 * S.Squelch);
		RL[2] = Rec->Grass.empty() ? 0 : RecG::Grass * Gs * Loud;
		RL[3] = Rec->Mud.empty() ? 0 : RecG::Mud * S.Squelch * std::min(1.0, 0.15 + Go / 6 + Sl);
		RStep = Rec->Rate / Sr * std::min(1.4, std::max(0.75, 0.75 + 0.065 * Go));
	}
	// (10 Dec 2026) the rest, recorded where read.
	const bool bLugsR = Rec && !Rec->Lugs.empty(), bRumR = Rec && !Rec->Rumble.empty(), bHowlR = Rec && !Rec->Howl.empty();
	const bool bAirR = Rec && !Rec->Air.empty(), bScrapeR = Rec && !Rec->Scrape.empty(), bStonesR = Rec && !Rec->Stones.empty();
	const bool bTakes = !TakesV.empty();
	const double PCrunch = !bRec && Gv > 0.001 ? std::min(240.0, 3 + 13 * Go + 90 * Sl) * PerS : 0, ACrunch = 0.3 * Gv * Loud * (1 + 0.9 * Sl);
	const double PGrit = !bRec && Gv > 0.001 ? std::min(1400.0, 70 * Go + 250 * Sl) * PerS : 0, AGrit = 0.05 * Gv * Loud;
	const double PKnock = Gv > 0.001 ? std::min(40.0, 1 + 1.6 * Go + 14 * Sl) * PerS : 0, AKnock = 0.08 * Gv * Loud * (1 + Sl);
	const double PPing = Gv * Sl > 0.02 ? 26 * Sl * PerS : 0, APing = 0.1 * Gv;
	const double PClod = !bRec && (Er > 0.001 || Gs * Sl > 0.01) ? std::min(120.0, 1.5 + 6 * Go * Er + 50 * Sl) * PerS : 0,
				 AClod = 0.2 * (Er + Gs * Sl) * Loud * (1 + Sl) * (1 - 0.8 * S.Squelch);
	const double PBlade = !bRec && Gs > 0.001 ? std::min(1500.0, 140 * Go) * PerS : 0, ABlade = 0.03 * Gs * Loud;
	const double PRasp = !bScrapeR && S.Scrape > 0.005 ? (40 + 400 * S.Scrape) * PerS : 0, ARasp = S.Scrape * 0.05;
	const double PSuck = !bRec && S.Squelch > 0.01 ? std::min(9.0, 0.6 + 1.6 * Go) * S.Squelch * PerS : 0, ASuck = 0.05 * S.Squelch;
	const double PSpat = !bRec && S.Squelch * Sl > 0.01 ? 30 * S.Squelch * Sl * PerS : 0;
	const double ChurnStep = !bRec && S.Squelch * Sl > 0.01 ? (Sl * 6) / Lug / Sr : 0, AChurn = 0.035 * S.Squelch * Sl;
	const double LugStep = V / Lug / Sr;
	const double Hard = S.Tarmac + 0.3 * S.Gravel + 0.25 * S.Earth + 0.1 * S.Grass;
	const double LugAmp = Hard * std::min(1.0, V / 9) * 0.03;
	const double SizzleA = S.Tarmac * std::pow(std::min(1.0, V / 18), 1.5) * 0.07;
	const double RoughG = S.Gravel + 0.85 * S.Earth + 0.55 * S.Grass + 0.2 * S.Tarmac;
	const double RumAmp = RoughG * std::pow(std::min(1.5, Go / 9), 0.8) * 0.45 + S.Scrape * 0.25;
	const double RumK = 1 - std::exp(-2 * Pi * (22 + 5 * Go) / Sr);
	const double HowlA = S.Tarmac * Sl * 0.3;
	if (HowlA > 0.002)
	{
		if (--HowlN <= 0)
		{
			HowlN = 6 + int(Rnd() * 18);
			HowlTo = 640 + 520 * Rnd() + 260 * Sl;
		}
		HowlHz += (HowlTo - HowlHz) * 0.12;
		Band(Howl, HowlHz, 55);
	}
	const double PRat = S.Rough > 0.02 ? 46 * S.Rough * PerS : 0, ARat = 0.024 * (0.3 + S.Rough);
	const double WindAmp = S.Wind * 0.25;
	const double WK = 1 - std::exp(-2 * Pi * (260 + 700 * S.Wind) / Sr);
	const bool bRinging = Live > 0 || !Later.empty() || !Creaks.empty() || PRat > 0 || PPing > 0 || PRasp > 0 || PSpat > 0;
	if (bRinging && (PRat > 0 || PPing > 0 || PRasp > 0 || PSpat > 0)) Live = std::max(Live, Sr * 0.3);

	for (int i = 0; i < N; i++)
	{
		double A = 0, St = 0;
		const double N0 = Rnd() * 2 - 1;
		if (PCrunch > 0 && Rnd() < PCrunch) Crunch(GravelV, ACrunch, 3, 26, 0.004, 0.035, 0.12, 0.7, 2600, 11000);
		if (PClod > 0 && Rnd() < PClod) Crunch(EarthV, AClod, 1, 7, 0.006, 0.05, 0.5, 2.2, 700, 2600);
		if (PGrit > 0 && Rnd() < PGrit) Click(GritV, AGrit * Rnd(), 0.06 + 0.15 * Rnd(), 5000 + 7000 * Rnd());
		if (PKnock > 0 && Rnd() < PKnock)
		{
			const double U = Rnd();
			if (bStonesR) Take(Rec->Stones, 0, RecG::Stones * AKnock * (0.2 + U * U * 1.6), 0.5 * RecG::Stones * AKnock * (0.2 + U * U * 1.6));
			else Click(KnockV, AKnock * (0.2 + U * U * 1.6), 1.2 + 2.5 * Rnd(), 600 + 900 * Rnd());
		}
		if (PBlade > 0 && Rnd() < PBlade) Click(GrassV, ABlade * Rnd(), 0.1 + 0.3 * Rnd(), 3500 + 5000 * Rnd());
		if (PRasp > 0 && Rnd() < PRasp)
		{
			Click(RaspV, ARasp * (0.3 + Rnd()), 0.2 + 0.8 * Rnd(), 1800 + 5000 * Rnd());
			if (Rnd() < 0.06) Kick(Tin, 0.004 * S.Scrape);
		}
		if (PSpat > 0 && Rnd() < PSpat)
		{
			Click(EarthV, 0.05 * S.Squelch * (0.3 + Rnd()), 1 + 2 * Rnd(), 500 + 900 * Rnd());
			if (Rnd() < 0.2) Kick(Rnd() < 0.6 ? Tin : Steel, 0.004);
		}
		if (ChurnStep > 0)
		{
			Churn += ChurnStep;
			if (Churn >= 1)
			{
				Churn -= 1;
				if (Rnd() < 0.7) Click(EarthV, AChurn * (0.3 + Rnd()), 1.5 + 2 * Rnd(), 300 + 600 * Rnd());
			}
		}
		if (!Bursts.empty()) RunBursts();
		if (bRec)
		{
			const std::vector<float>* L[4] = {&Rec->Gravel, &Rec->Earth, &Rec->Grass, &Rec->Mud};
			for (int k = 0; k < 4; k++)
			{
				if (RL[k] < 1e-6) continue;
				const std::vector<float>& X = *L[k];
				const size_t Nx = X.size();
				double& P = GPos[k];
				const size_t I = size_t(P);
				const double F = P - double(I);
				const double Y = RL[k] * (X[I % Nx] * (1 - F) + X[(I + 1) % Nx] * F);
				P += RStep;
				if (P >= double(Nx)) P -= double(Nx);
				A += Y;
				if (k == 1 || k == 3) St += 0.3 * Y;
			}
		}
		const double DryA = DrySample(GravelV, N0) + DrySample(GritV, Rnd() * 2 - 1) + DrySample(GrassV, Rnd() * 2 - 1) + DrySample(RaspV, Rnd() * 2 - 1);
		const double LowA = DrySample(KnockV, Rnd() * 2 - 1) + DrySample(EarthV, Rnd() * 2 - 1);
		A += DryA + LowA;
		St += 0.5 * LowA;
		if (bStonesR)
		{
			if (PPing > 0 && Rnd() < PPing) Take(Rec->Stones, 0, RecG::Stones * APing * (0.5 + Rnd()), 0);
			if (PPing > 0 && Rnd() < PPing * 0.5) Kick(Rnd() < 0.5 ? Tin : Steel, 0.012);
		}
		else if (PPing > 0 || Ping.E > 1e-5)
		{
			A += GrainSample(Ping, PPing, APing);
			if (PPing > 0 && Rnd() < PPing * 0.5) Kick(Rnd() < 0.5 ? Tin : Steel, 0.012);
		}
		// The mud's suck.
		if (PSuck > 0 && Rnd() < PSuck)
		{
			const double Dur = 0.06 + 0.1 * Rnd();
			Suck.A = ASuck * (0.4 + 0.6 * Rnd());
			Suck.E = 0;
			Suck.Rise = 1 / (0.012 * Sr);
			Suck.D = std::exp(-1 / (Dur * 0.45 * Sr));
			Suck.Fc = 550 + 450 * Rnd();
			Suck.Fd = std::pow(190 / Suck.Fc, 1 / (Dur * Sr));
			Click(EarthV, Suck.A * 0.5, 2 + 2 * Rnd(), 450 + 300 * Rnd());
		}
		if (Suck.A > 1e-5)
		{
			if (Suck.Rise > 0)
			{
				Suck.E += Suck.Rise * Suck.A;
				if (Suck.E >= Suck.A)
				{
					Suck.E = Suck.A;
					Suck.Rise = 0;
				}
			}
			else
			{
				Suck.E *= Suck.D;
				if (Suck.E < 1e-5) Suck.A = 0;
			}
			Suck.Fc *= Suck.Fd;
			const double F = 2 * std::sin(Pi * std::max(60.0, Suck.Fc) / Sr);
			Suck.Lo += F * Suck.B;
			Suck.B += F * ((Rnd() * 2 - 1) * Suck.E - Suck.Lo - 1.6 * Suck.B);
			A += Suck.Lo * 1.4;
			St += Suck.Lo * 0.6;
		}
		// The tread's lugs on the carcass; the hiss of a hard road in time with them.
		double Tap = 0;
		LugA += LugStep;
		LugB += LugStep * 1.017;
		if (LugA >= 1)
		{
			LugA -= 1;
			Tap += LugAmp * (0.7 + 0.6 * Rnd());
		}
		if (LugB >= 1)
		{
			LugB -= 1;
			Tap += LugAmp * (0.7 + 0.6 * Rnd());
		}
		if (bLugsR)
		{
			const double G = RecG::Lugs * (LugAmp + 0.6 * SizzleA);
			if (G > 1e-6)
			{
				const double Y = G * RecLoop(Rec->Lugs, 4, std::min(1.4, std::max(0.7, 0.7 + V / 20)));
				A += 0.5 * Y;
				St += Y;
			}
		}
		else if (LugAmp > 0 || Carcass[0].Y1 != 0)
		{
			double Tt = 0;
			for (FMode& M : Carcass)
			{
				const double Y = M.C * M.Y1 - M.R2 * M.Y2 + Tap * M.K;
				M.Y2 = M.Y1;
				M.Y1 = std::fabs(Y) < 1e-9 ? 0 : Y;
				Tt += Y;
			}
			A += 0.5 * Tt;
			St += Tt;
		}
		if (!bLugsR && SizzleA > 0.0005)
		{
			FBandS& F = Sizzle;
			const double Y = F.C * F.Y1 - F.R2 * F.Y2 + F.B * N0 * SizzleA * (0.55 + 0.45 * std::sin(2 * Pi * LugA));
			F.Y2 = F.Y1;
			F.Y1 = Y;
			A += Y;
		}
		// Rumble up through her frame.
		if (bRumR)
		{
			if (RumAmp > 0.0005)
			{
				const double Y = RecG::Rumble * RumAmp * RecLoop(Rec->Rumble, 5, std::min(1.3, std::max(0.8, 0.8 + Go / 30)));
				St += Y * 2.4;
				A += Y * 0.8;
			}
		}
		else if (RumAmp > 0.0005 || std::fabs(R2v) > 1e-6)
		{
			R1 += (N0 * RumAmp - R1) * RumK;
			R2v += (R1 - R2v) * RumK;
			St += R2v * 2.4;
			A += R2v * 0.8;
		}
		// Rubber sliding on a hard road.
		if (bHowlR)
		{
			if (HowlA > 0.002) A += RecG::Howl * HowlA * RecLoop(Rec->Howl, 6, HowlHz / 820);
		}
		else if (HowlA > 0.002)
		{
			const double X = (Rnd() * 2 - 1) * HowlA;
			double Y = Howl.C * Howl.Y1 - Howl.R2 * Howl.Y2 + Howl.B * X * 0.7;
			Howl.Y2 = Howl.Y1;
			Howl.Y1 = Y;
			A += Y;
			Y = Scrub.C * Scrub.Y1 - Scrub.R2 * Scrub.Y2 + Scrub.B * X * 0.22;
			Scrub.Y2 = Scrub.Y1;
			Scrub.Y1 = Y;
			A += Y;
		}
		// The air past her.
		if (bAirR)
		{
			if (WindAmp > 0.0005) A += RecG::Air * WindAmp * RecLoop(Rec->Air, 7, 1.0);
		}
		else if (WindAmp > 0.0005 || std::fabs(W2v) > 1e-6)
		{
			W1 += (N0 * WindAmp - W1) * WK;
			W2v += (W1 - W2v) * WK;
			A += W2v * 1.6;
		}
		// What rings when she is struck.
		if (bRinging)
		{
			if (PRat > 0 && Rnd() < PRat)
			{
				const double U = Rnd();
				Kick(Rnd() < 0.55 ? Tin : Steel, ARat * U * U * 3);
			}
			for (int j = int(Later.size()) - 1; j >= 0; j--)
				if (--Later[j].At <= 0)
				{
					const double M = Later[j].Mag;
					Later.erase(Later.begin() + j);
					Strike(EBlow::Settle, M);
				}
			double Xb = 0, Xs = 0, Xt = 0;
			for (int j = int(Pulses.size()) - 1; j >= 0; j--)
			{
				FPulse& P = Pulses[j];
				const double X = P.Amp * (0.5 - 0.5 * std::cos(2 * Pi * P.Nn / P.NN));
				Xb += X * P.Body;
				Xs += X * P.Steel;
				Xt += X * P.Tin;
				if (++P.Nn >= P.NN) Pulses.erase(Pulses.begin() + j);
			}
			double Yb = 0, Ys = 0, Yt = 0;
			for (FMode& M : Body)
			{
				const double Y = M.C * M.Y1 - M.R2 * M.Y2 + Xb * M.K * M.Take;
				M.Y2 = M.Y1;
				M.Y1 = Y;
				Yb += Y;
			}
			for (FMode& M : Steel)
			{
				const double Y = M.C * M.Y1 - M.R2 * M.Y2 + Xs * M.K * M.Take;
				M.Y2 = M.Y1;
				M.Y1 = Y;
				Ys += Y;
			}
			for (FMode& M : Tin)
			{
				const double Y = M.C * M.Y1 - M.R2 * M.Y2 + Xt * M.K * M.Take;
				M.Y2 = M.Y1;
				M.Y1 = Y;
				Yt += Y;
			}
			A += 0.4 * Yb + 0.8 * Ys + 0.6 * Yt;
			St += Yb + 0.35 * Ys + 0.5 * Yt;
			Live--;
		}
		if (bScrapeR && S.Scrape > 0.005)
		{
			const double Y = RecG::Scrape * S.Scrape * RecLoop(Rec->Scrape, 8, 1.0);
			A += Y;
			St += 0.3 * Y;
		}
		if (bTakes)
			for (FTakeV& T : TakesV)
				if (T.S)
				{
					const size_t I = size_t(T.Pos);
					if (I + 1 >= T.S->size())
					{
						T.S = nullptr;
						continue;
					}
					const double F = T.Pos - double(I);
					const double Y = (*T.S)[I] * (1 - F) + (*T.S)[I + 1] * F;
					A += T.Air * Y;
					St += T.Str * Y;
					T.Pos += Rec->Rate / Rate;
				}
		if (bCreaking) CreakSample();
		if (bVoicing)
		{
			VoiceSample();
			A += VAir;
			St += VStr;
		}
		AirO[i] = float(A);
		if (StrO) StrO[i] = float(St);
	}
	if (Live <= 0 && !bRinging) Live = 0;
	if (Live <= 0)
		for (std::vector<FMode>* Set : {&Body, &Steel, &Tin})
			for (FMode& M : *Set)
				if (std::fabs(M.Y1) < 1e-7) M.Y1 = M.Y2 = 0;
}
} // namespace DeadIronSim
