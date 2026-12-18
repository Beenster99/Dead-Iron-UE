#include "TruckSound/EngineVoice.h"

#include "TruckSound/Granular.h"   // ReadWav16
#include "Vehicle/SimJson.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>

namespace DeadIronSim
{
namespace
{
constexpr double Pi = 3.14159265358979323846;
constexpr double HealthyCrank = 165;   // the model's healthy starter speed (engines.json crank_rpm)
constexpr double MaxStretch = 1.6;     // a simulated loop is never played faster or slower than this

struct Clip
{
	std::vector<int16_t> Pcm;
	int Rate = 48000;
	double Rpm = 0;
	uint32_t LoopLen = 0;   // 0: the whole clip
	double Catch = 0;       // (a catch) seconds into it where it fires
	double At(double Pos) const
	{
		const size_t I = size_t(Pos);
		if (I + 1 >= Pcm.size()) return 0;
		const double F = Pos - double(I);
		return (Pcm[I] * (1 - F) + Pcm[I + 1] * F) / 32768.0;
	}
	double Len() const { return double(LoopLen ? LoopLen : uint32_t(Pcm.size())); }
};

bool ReadClip(const std::string& Path, Clip& Out, std::string* Error)
{
	std::vector<float> F;
	int Rate = 0;
	if (!ReadWav16(Path, F, Rate, Error)) return false;
	Out.Rate = Rate;
	Out.Pcm.resize(F.size());
	for (size_t I = 0; I < F.size(); ++I) Out.Pcm[I] = int16_t(std::clamp(F[I] * 32767.f, -32767.f, 32767.f));
	return true;
}

// A loop's sample: wrapped round its loop, with a short crossfade over the seam (its first 10 ms after its end).
double LoopAt(const Clip& C, double& Pos, double Step)
{
	const double L = C.Len();
	if (L < 4) return 0;
	while (Pos >= L) Pos -= L;
	const double Xf = std::min(0.01 * C.Rate, L * 0.25);
	double S = C.At(Pos);
	if (Pos > L - Xf && size_t(Pos - L + Xf) + 1 < C.Pcm.size())
	{
		const double U = (Pos - (L - Xf)) / Xf;
		S = S * std::cos(U * Pi / 2) + C.At(Pos - (L - Xf)) * std::sin(U * Pi / 2);
	}
	Pos += Step;
	return S;
}

struct Rng
{
	uint64_t S;
	explicit Rng(uint64_t Seed = 1) : S(Seed * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull) {}
	double Next()
	{
		S ^= S << 13;
		S ^= S >> 7;
		S ^= S << 17;
		return double(S >> 11) / double(1ull << 53);
	}
	double Range(double A, double B) { return A + (B - A) * Next(); }
};

struct Biquad
{
	double B0 = 1, B1 = 0, B2 = 0, A1 = 0, A2 = 0, Z1 = 0, Z2 = 0;
	void Peak(double Hz, double Q, double Db, double Rate)
	{
		const double A = std::pow(10, Db / 40), W = 2 * Pi * Hz / Rate, Al = std::sin(W) / (2 * Q), C = std::cos(W);
		const double A0 = 1 + Al / A;
		B0 = (1 + Al * A) / A0, B1 = -2 * C / A0, B2 = (1 - Al * A) / A0, A1 = -2 * C / A0, A2 = (1 - Al / A) / A0;
	}
	double Run(double X)
	{
		const double Y = B0 * X + Z1;
		Z1 = B1 * X - A1 * Y + Z2;
		Z2 = B2 * X - A2 * Y;
		return Y;
	}
};
} // namespace

struct VoiceSet
{
	bool Simulated = false;
	int Cylinders = 4;
	// Recorded: the take and its firings.
	Clip Take;
	double TakeRpm = 0, Period = 0;
	std::vector<uint32_t> Marks;
	std::vector<float> MarkGain;   // each firing brought to the take's middle level (her own unevenness is the truck's, not the take's)
	struct Crank
	{
		Clip C;
		double Speed = 1;   // of a healthy crank
	};
	std::vector<Crank> Cranks;   // slowest first
	// Simulated: its loops by layer (coast, part, full), slowest first, its idle, catch, and cranks by starter rpm.
	std::vector<Clip> Layer[3];
	Clip Idle, CatchClip;
	double CatchGain = 1;   // its catch's flare held to 3 dB over its idle
	std::vector<Clip> SimCranks;   // by rpm, slowest first
	double IdleRpm = 600, MaxRpm = 2600;
};

struct VoiceLibrary::Impl
{
	std::string Dir;
	std::map<std::string, VoiceKind> Kinds;
	std::map<std::string, Json> SetPlans;
	mutable std::map<std::string, std::unique_ptr<VoiceSet>> Sets;
	mutable std::mutex Lock;

	const VoiceSet* LoadSet(const std::string& Name) const
	{
		std::lock_guard<std::mutex> G(Lock);
		auto Have = Sets.find(Name);
		if (Have != Sets.end()) return Have->second.get();
		auto Plan = SetPlans.find(Name);
		if (Plan == SetPlans.end()) return nullptr;
		const Json& J = Plan->second;
		auto S = std::make_unique<VoiceSet>();
		std::string Err;
		bool Ok = true;
		S->Cylinders = int(J.Num("cylinders", 4));
		if (J.Str("type") == "recorded")
		{
			Ok = ReadClip(Dir + "/" + J.Str("take"), S->Take, &Err);
			S->TakeRpm = J.Num("rpm", 600);
			S->Period = J.Num("period", 2000);
			if (const Json* M = J.Get("marks"))
				for (size_t I = 0; I < M->Size(); ++I) S->Marks.push_back(uint32_t(M->At(I)));
			if (const Json* Cr = J.Get("cranks"))
				for (const Json& C : Cr->A)
				{
					VoiceSet::Crank K;
					K.Speed = C.Num("speed", 1);
					if (ReadClip(Dir + "/" + C.Str("file"), K.C, &Err)) S->Cranks.push_back(std::move(K));
				}
			std::sort(S->Cranks.begin(), S->Cranks.end(), [](const auto& A, const auto& B) { return A.Speed < B.Speed; });
			Ok = Ok && S->Marks.size() > 4 && S->Period > 10;
			if (Ok)
			{
				std::vector<double> L;
				for (uint32_t M : S->Marks)
				{
					double Sum = 0;
					const size_t A = size_t(std::max(0.0, M - S->Period * 0.5)), B = std::min(S->Take.Pcm.size(), size_t(M + S->Period * 0.5));
					for (size_t I = A; I < B; ++I) Sum += double(S->Take.Pcm[I]) * S->Take.Pcm[I];
					L.push_back(std::sqrt(Sum / std::max<size_t>(1, B - A)));
				}
				std::vector<double> Sorted = L;
				std::sort(Sorted.begin(), Sorted.end());
				const double Mid = Sorted[Sorted.size() / 2];
				for (double V : L) S->MarkGain.push_back(float(std::clamp(Mid / std::max(V, 1.0), 0.5, 2.0)));
			}
		}
		else
		{
			S->Simulated = true;
			S->IdleRpm = J.Num("idle_rpm", 600);
			S->MaxRpm = J.Num("max_rpm", 2600);
			const std::string D = Dir + "/" + J.Str("dir") + "/";
			if (const Json* Cl = J.Get("clips"))
				for (const Json& C : Cl->A)
				{
					Clip K;
					if (!ReadClip(D + C.Str("file"), K, &Err)) continue;
					K.Rpm = C.Num("rpm", 0);
					if (const Json* L = C.Get("loop")) K.LoopLen = uint32_t(L->Num("length", 0));
					const std::string Nm = C.Str("name"), Lay = C.Str("layer");
					if (Lay == "coast") S->Layer[0].push_back(std::move(K));
					else if (Lay == "part") S->Layer[1].push_back(std::move(K));
					else if (Lay == "full") S->Layer[2].push_back(std::move(K));
					else if (Nm == "idle") S->Idle = std::move(K);
					else if (Nm == "catch")
					{
						if (const Json* Ev = C.Get("events")) K.Catch = Ev->Num("catch", 0.2);
						K.LoopLen = 0;
						S->CatchClip = std::move(K);
					}
					else if (Nm.rfind("crank", 0) == 0) S->SimCranks.push_back(std::move(K));
				}
			for (auto& L : S->Layer) std::sort(L.begin(), L.end(), [](const Clip& A, const Clip& B) { return A.Rpm < B.Rpm; });
			std::sort(S->SimCranks.begin(), S->SimCranks.end(), [](const Clip& A, const Clip& B) { return A.Rpm < B.Rpm; });
			Ok = !S->Layer[0].empty() && !S->Layer[1].empty() && !S->Layer[2].empty();
			// Its catch's flare at most 3 dB over the idle it settles to (her part-throttle loop at idle: what she holds
			// herself up with), so the catch hands over to the idle with no drop (the person, 15 Dec).
			if (Ok && !S->CatchClip.Pcm.empty())
			{
				auto Rms = [](const Clip& C, double From, double Secs) {
					double Sum = 0;
					const size_t A = size_t(std::max(0.0, From * C.Rate)), B = std::min(C.Pcm.size(), size_t((From + Secs) * C.Rate));
					for (size_t I = A; I < B; ++I) Sum += double(C.Pcm[I]) * C.Pcm[I];
					return std::sqrt(Sum / std::max<size_t>(1, B - A));
				};
				const double Idle = Rms(S->Layer[1].front(), 0, 1.0), Flare = Rms(S->CatchClip, S->CatchClip.Catch, 0.5);
				S->CatchGain = std::min(1.0, 1.41 * Idle / std::max(Flare, 1.0));
			}
		}
		if (!Ok) return nullptr;
		return (Sets[Name] = std::move(S)).get();
	}
};

VoiceLibrary::VoiceLibrary() : P(std::make_unique<Impl>()) {}
VoiceLibrary::~VoiceLibrary() = default;

bool VoiceLibrary::Load(const std::string& Dir, std::string* Error)
{
	Json J;
	if (!Json::ParseFile(Dir + "/voice.json", J, Error)) return false;
	P->Dir = Dir;
	if (const Json* Ks = J.Get("kinds"))
		for (const auto& [KindName, K] : Ks->O)
		{
			VoiceKind V;
			V.Recorded = K.Str("recorded");
			V.Simulated = K.Str("simulated");
			V.Cylinders = int(K.Num("cylinders", 6));
			V.IdleRpm = K.Num("idle_rpm", 600);
			V.MaxRpm = K.Num("max_rpm", 2600);
			V.Pitch = K.Num("pitch", 1);
			V.Sub = K.Num("sub", 0.5);
			V.SubHz = K.Num("sub_hz", 48);
			V.BodyHz = K.Num("body_hz", 200);
			V.BodyDb = K.Num("body_db", 0);
			V.GainDb = K.Num("gain_db", 0);
			V.RevDb = K.Num("rev_db", 0);
			V.RevPitch = K.Num("rev_pitch", 0);
			P->Kinds[KindName] = V;
		}
	if (const Json* Ss = J.Get("sets"))
		for (const auto& [SetName, S] : Ss->O) P->SetPlans[SetName] = S;
	if (P->Kinds.empty() && Error) *Error = "voice.json names no kinds";
	return !P->Kinds.empty();
}

const VoiceKind* VoiceLibrary::Kind(const std::string& Name) const
{
	auto It = P->Kinds.find(Name);
	return It == P->Kinds.end() ? nullptr : &It->second;
}

const VoiceSet* VoiceLibrary::Set(const std::string& Name) const { return Name.empty() ? nullptr : P->LoadSet(Name); }

// ---------------------------------------------------------------------------------------------------------------------

struct EngineVoice::Impl
{
	const VoiceSet* Sets[2] = {nullptr, nullptr};
	VoiceKind K;
	EVoiceSource Source = EVoiceSource::Recorded;
	double SourceMix = 0;   // 0 recorded .. 1 simulated (eased: the switch crossfades)
	VoiceInput In;
	double Rpm = 0, Throttle = 0, Load = 0, CrankRpm = 0, LastCrank = 0;   // (LastCrank: the starter's speed as it was let go)   // eased per sample
	enum class EPhase { Off, Crank, Catch, Run, Die } Phase = EPhase::Off;
	double PhaseT = 0;
	Rng Life, Roll;

	// The truck's own character, for life.
	double Pitch = 1;           // the take's tone and the loops' rate, a hair either way
	double CylGain[16];         // each cylinder's own strength (an engine is never quite even)
	double CylLate[16];         // and its timing, a little early or late (of a firing)
	Biquad Colour[2], Boom[2], Rasp[2];   // its exhaust's own colour, boom and rasp (each source its own filter state)
	Biquad Body;                          // the kind's recorded take's body (voice.json body_hz, body_db)
	int BodyTick = 64;
	double KindGain = 1;                  // the kind's gain_db
	double RevG = 1;                      // its rev_db now (eased with the revs)
	double SubHz = 48, Sub = 0.5;
	double TickLevel = 0;       // its tappets

	// This start's own rolls.
	double CatchSecs = 0.6, Miss0 = 0.4;

	// Recorded: the firings sounding, and the clock that sets them off.
	struct Firing
	{
		double Pos, End, Step, Gain, Win0, Len;
		bool Live = false;
	};
	Firing Firings[24];
	double FireClock = 0;
	int Cyl = 0, Missed = 0;
	size_t Mark = 0;
	struct Thump
	{
		double T = 0, Gain = 0;
		bool Live = false;
	};
	Thump Thumps[8];
	double Low1 = 0, Low2 = 0;
	double TickT = 1e9;
	// Cranks: where each loop is (recorded and simulated), and the catch clip's place.
	double CrankPos[8] = {0, 0, 0, 0, 0, 0, 0, 0}, SimCrankPos[4] = {0, 0, 0, 0};
	double CatchPos = -1;
	// Simulated loops' places.
	std::vector<double> LoopPos[3];
	double IdlePos = 0;
	double Dip = 1;   // the simulated voice's stumbles while catching or dying
	double DipT = 0, DipNow = 1;
	double CatchW = 0;   // the catch clip's weight now (the loops take the rest)
	double Tone = 0;  // a one-pole low-pass, for the throttle's tone (closed: duller)
	int OutRate = 48000;
	static constexpr double SimCrankGain = 1.0;   // (pack 0.1.1: its cranks already sit 2/4/6 dB under its idle, by battery)
	static constexpr double RecordedGain = 0.5;   // (the takes at -20 dBFS, firings overlapping: brought to the simulated voice's level)
	bool Valid = false;

	double Level(double R) const
	{
		// Louder up the revs (the person's rule, 11 Dec): the firings' own overlap adds some; this the rest, so idle to the
		// governed top is about 14 dB with the throttle open (pulling about 6 more than coasting).
		const double U = std::clamp(std::log(std::max(R, 1.0) / K.IdleRpm) / std::log(K.MaxRpm / K.IdleRpm), -1.0, 1.2);
		return std::pow(10, 3 * U / 20);
	}

	void StartRolls()
	{
		// Each start its own: a cold one slow and rough, a hot one quick (coolant), and this morning's own luck.
		const double Cold = std::clamp((60 - In.CoolantC) / 50, 0.0, 1.0);
		CatchSecs = (0.35 + 1.3 * Cold) * Roll.Range(0.7, 1.4);
		Miss0 = std::clamp((0.2 + 0.3 * Cold) * Roll.Range(0.6, 1.3), 0.05, 0.5);
	}

	double MissChance() const
	{
		double M = In.Rough * 0.25;
		if (Phase == EPhase::Catch) M += Miss0 * std::pow(1 - std::clamp(PhaseT / CatchSecs, 0.0, 1.0), 1.5);
		if (Phase == EPhase::Die) M += std::clamp(1 - Rpm / (0.8 * K.IdleRpm), 0.0, 1.0) * 0.8;
		return std::clamp(M, 0.0, 0.95);
	}

	void Fire(const VoiceSet& S, double Gain)
	{
		// One firing of the take, at its mark: a window two of the take's firings long round it (TD-PSOLA), the next mark
		// along (now and then one further, so the take never repeats in step), with this cylinder's own strength.
		Mark = (Mark + 1 + (Roll.Next() < 0.15 ? 1 : 0)) % S.Marks.size();
		for (Firing& F : Firings)
			if (!F.Live)
			{
				// Its window: two of the take's firings, or two of the firings asked for where they come faster (so the
				// take's own rhythm never shows through a quicker one: the firing heard is the revs').
				const double C = S.Marks[Mark];
				const double Want = Rpm > 1 ? S.Take.Rate * 120.0 / (Rpm * K.Cylinders) : S.Period;
				// (0.18.0: "the kintail recorded sounds seems to just grow in amplitude but has no pitch increase during the rev
				// phase") Its tone rises with the revs too, by rev_pitch (0 keeps the take's tone: the firing alone rises).
				const double Up = K.RevPitch > 0 ? std::clamp(std::pow(std::max(Rpm, 1.0) / K.IdleRpm, K.RevPitch), 1.0, 1.9) : 1.0;
				const double Half = std::min(S.Period, Want * Pitch * K.Pitch * Up);
				F.Win0 = C - Half;
				F.Pos = F.Win0;
				F.End = C + Half;
				F.Len = 2 * Half;
				F.Step = Pitch * K.Pitch * Up * double(S.Take.Rate) / OutRate;
				F.Gain = Gain * CylGain[Cyl % 16] * S.MarkGain[Mark];
				F.Live = true;
				break;
			}
		for (Thump& T : Thumps)
			if (!T.Live)
			{
				T = {0, Gain * CylGain[Cyl % 16], true};
				break;
			}
	}

	double RecordedSample(const VoiceSet& S, double Dt)
	{
		double Out = 0;
		const bool bFiring = Phase == EPhase::Catch || Phase == EPhase::Run || Phase == EPhase::Die;
		if (bFiring && Rpm > 30)
		{
			const double Hz = Rpm * K.Cylinders / 120.0;
			FireClock += Hz * Dt;
			const double Due = 1 + CylLate[Cyl % 16];
			if (FireClock >= Due)
			{
				FireClock -= Due;
				Cyl = (Cyl + 1) % std::max(K.Cylinders, 1);
				const bool bMiss = Phase != EPhase::Die && Missed < 1 ? Roll.Next() < MissChance() : (Phase == EPhase::Die && Roll.Next() < MissChance());
				Missed = bMiss ? Missed + 1 : 0;   // (never two misses running while she runs: a stumble, not a gap)
				if (!bMiss)
				{
					const double Pull = std::max(Load, Throttle);
					double G = Level(Rpm) * (0.5 + 0.5 * Pull) * Roll.Range(0.9, 1.1);
					if (Phase == EPhase::Catch) G *= Roll.Range(0.85, 1.3) * (1 + 0.6 * std::clamp(1 - PhaseT / std::max(CatchSecs, 0.05), 0.0, 1.0));   // (her first firings are hard ones)
					if (Phase == EPhase::Die) G *= std::clamp(Rpm / K.IdleRpm, 0.2, 1.0);
					Fire(S, G);
				}
			}
		}
		// The firings sounding: each under its Hann window, the take's own sound.
		for (Firing& F : Firings)
		{
			if (!F.Live) continue;
			const double U = (F.Pos - F.Win0) / F.Len;
			Out += S.Take.At(F.Pos) * 0.5 * (1 - std::cos(2 * Pi * U)) * F.Gain;
			F.Pos += F.Step;
			if (F.Pos >= F.End) F.Live = false;
		}
		// The bass: each firing's push through the exhaust, a short pulse filtered low (her size's note sets how low), so
		// the low end is the firing rhythm itself and keeps up at any revs.
		double Push = 0;
		for (Thump& T : Thumps)
		{
			if (!T.Live) continue;
			Push += T.Gain * std::sin(Pi * T.T / 0.007);
			T.T += Dt;
			if (T.T >= 0.007) T.Live = false;
		}
		const double Kl = 1 - std::exp(-2 * Pi * 1.6 * SubHz * Dt);
		Low1 += (Push - Low1) * Kl;
		Low2 += (Low1 - Low2) * Kl;
		Out += Sub * 0.3 * Low2;
		// The tappets: a faint tick at the camshaft's speed, hers alone.
		if (bFiring && TickLevel > 0 && Rpm > 30)
		{
			TickT += Dt;
			if (TickT >= 120.0 / Rpm / std::max(K.Cylinders, 1) * 2) TickT = 0;
			if (TickT < 0.002) Out += TickLevel * (Roll.Next() * 2 - 1) * (1 - TickT / 0.002);
		}
		// The starter: its recorded turning, only while the model cranks, at the model's speed.
		const double Starter = Phase == EPhase::Crank ? 1.0 : (Phase == EPhase::Catch && PhaseT < 0.25 ? 1 - PhaseT / 0.25 : 0.0);
		if (Starter > 0 && !S.Cranks.empty() && LastCrank > 5)
		{
			const double Speed = LastCrank / HealthyCrank;
			size_t Best = 0;
			for (size_t I = 1; I < S.Cranks.size(); ++I)
				if (std::fabs(S.Cranks[I].Speed - Speed) < std::fabs(S.Cranks[Best].Speed - Speed)) Best = I;
			const VoiceSet::Crank& C = S.Cranks[Best];
			const double Rate = std::clamp(Speed / C.Speed, 0.7, 1.4) * double(C.C.Rate) / OutRate;
			Out += LoopAt(C.C, CrankPos[Best % 8], Rate) * 2.2 * Starter;
		}
		return Out;
	}

	double SimSample(const VoiceSet& S, double Dt)
	{
		double Out = 0;
		const bool bFiring = Phase == EPhase::Catch || Phase == EPhase::Run || Phase == EPhase::Die;
		// Stumbles while catching or dying (and her faults): the loops dip as a firing would be missed.
		DipT -= Dt;
		if (DipT <= 0 && Rpm > 30)
		{
			const double Hz = Rpm * K.Cylinders / 120.0;
			DipT = 1 / std::max(Hz, 5.0);
			Dip = Roll.Next() < MissChance() ? 0.55 : 1.0;
		}
		DipNow += (Dip - DipNow) * std::min(1.0, Dt * 120);
		if (bFiring && Rpm > 30)
		{
			// Her loops: each layer the two either side of her revs (equal power on the log of the revs), at rate
			// revs / loop revs; the layers by how hard she pulls (coast, part, full).
			// (at idle she is holding herself up, not coasting: the part-throttle loops there, the pack's own idle level,
			// fading to the coast loops by 1.4 x idle with the foot off)
			const double Hold = 0.5 * std::clamp((1.4 - Rpm / K.IdleRpm) / 0.3, 0.0, 1.0);
			const double Pull = std::clamp(std::max({Load, Throttle, Hold}), 0.0, 1.0);
			const double W[3] = {std::clamp(1 - 2 * Pull, 0.0, 1.0), 1 - std::fabs(2 * Pull - 1), std::clamp(2 * Pull - 1, 0.0, 1.0)};
			for (int L = 0; L < 3; ++L)
			{
				if (W[L] <= 0.001) continue;
				const std::vector<Clip>& Ls = S.Layer[L];
				if (LoopPos[L].size() != Ls.size()) LoopPos[L].assign(Ls.size(), 0.0);
				size_t Hi = 0;
				while (Hi < Ls.size() && Ls[Hi].Rpm < Rpm) ++Hi;
				const size_t A = Hi == 0 ? 0 : Hi - 1, B = std::min(Hi, Ls.size() - 1);
				double U = 0;
				if (A != B) U = std::clamp(std::log(Rpm / Ls[A].Rpm) / std::log(Ls[B].Rpm / Ls[A].Rpm), 0.0, 1.0);
				const size_t Pick[2] = {A, B};
				const double G[2] = {std::cos(U * Pi / 2), std::sin(U * Pi / 2)};
				for (int J = 0; J < 2; ++J)
				{
					if (G[J] < 0.001 || (J == 1 && A == B)) continue;
					const Clip& C = Ls[Pick[J]];
					const double Rate = std::clamp(Rpm / C.Rpm, 1 / MaxStretch, MaxStretch) * Pitch * double(C.Rate) / OutRate;
					Out += LoopAt(C, LoopPos[L][Pick[J]], Rate) * G[J] * W[L];
				}
			}
			double G = 1;
			if (Phase == EPhase::Die) G *= std::clamp(Rpm / K.IdleRpm, 0.0, 1.0);
			if (CatchPos >= 0 && !S.CatchClip.Pcm.empty()) G *= std::sqrt(std::max(0.0, 1 - CatchW * CatchW));   // (the loops take over as the catch fades: equal power, no hole and no pile-up)
			Out *= G * DipNow;
		}
		// Its catch: only the firing (from just before it to 0.6 s after, fading), as she catches.
		if (CatchPos >= 0 && !S.CatchClip.Pcm.empty())
		{
			const double End = (S.CatchClip.Catch + 0.6) * S.CatchClip.Rate;
			const double Fade = std::clamp((End - CatchPos) / (0.3 * S.CatchClip.Rate), 0.0, 1.0);
			CatchW = Fade;
			Out += S.CatchClip.At(CatchPos) * Fade * S.CatchGain;
			CatchPos += Pitch * double(S.CatchClip.Rate) / OutRate;
			if (CatchPos >= End) CatchPos = -1;
		}
		// The starter: its three cranks (flat, weak, good battery) by the model's crank speed.
		const double Starter = Phase == EPhase::Crank ? 1.0 : (Phase == EPhase::Catch && PhaseT < 0.25 && S.CatchClip.Pcm.empty() ? 1 - PhaseT / 0.25 : 0.0);   // (its catch carries its own last turns)
		if (Starter > 0 && !S.SimCranks.empty() && LastCrank > 5)
		{
			const double TurnRpm = LastCrank;   // (not CrankRpm: that is the member, eased; MSVC C4458)
			const std::vector<Clip>& Cs = S.SimCranks;
			size_t Hi = 0;
			while (Hi < Cs.size() && Cs[Hi].Rpm < TurnRpm * 1.3) ++Hi;
			const size_t A = Hi == 0 ? 0 : Hi - 1, B = std::min(Hi, Cs.size() - 1);
			double U = 0;
			if (A != B) U = std::clamp((TurnRpm * 1.3 - Cs[A].Rpm) / (Cs[B].Rpm - Cs[A].Rpm), 0.0, 1.0);
			Out += LoopAt(Cs[A], SimCrankPos[A % 4], double(Cs[A].Rate) / OutRate) * std::cos(U * Pi / 2) * SimCrankGain * Starter;
			if (A != B) Out += LoopAt(Cs[B], SimCrankPos[B % 4], double(Cs[B].Rate) / OutRate) * std::sin(U * Pi / 2) * SimCrankGain * Starter;
		}
		return Out;
	}

	void Step(double Dt)
	{
		// The model's numbers, eased a little so a frame's step is never heard as a step.
		const double E = std::min(1.0, Dt * 40);
		Rpm += (In.Rpm - Rpm) * E;
		Throttle += (In.Throttle - Throttle) * E;
		Load += (In.Load - Load) * E;
		if (K.RevDb != 0)
		{
			const double U = std::clamp(std::log(std::max(Rpm, 1.0) / K.IdleRpm) / std::log(K.MaxRpm / K.IdleRpm), 0.0, 1.2);
			RevG = std::pow(10, K.RevDb * U / 20);
		}
		CrankRpm += (In.CrankRpm - CrankRpm) * E;
		if (In.Cranking) LastCrank = CrankRpm;
		SourceMix += ((Source == EVoiceSource::Simulated ? 1.0 : 0.0) - SourceMix) * std::min(1.0, Dt * 6);
		PhaseT += Dt;
		const EPhase Was = Phase;
		if (In.Running)
		{
			if (Phase == EPhase::Off || Phase == EPhase::Crank || Phase == EPhase::Die)
				Phase = (Phase == EPhase::Die && Rpm > 0.5 * K.IdleRpm) ? EPhase::Run : EPhase::Catch;
			else if (Phase == EPhase::Catch && PhaseT >= CatchSecs) Phase = EPhase::Run;
		}
		else if (In.Cranking) Phase = EPhase::Crank;
		else if (Phase == EPhase::Run || Phase == EPhase::Catch) Phase = EPhase::Die;
		else if (Phase == EPhase::Die && Rpm < 40) Phase = EPhase::Off;
		else if (Phase == EPhase::Crank) Phase = EPhase::Off;   // (let go of the key: the starter stops at once)
		if (Phase != Was)
		{
			PhaseT = 0;
			if (Phase == EPhase::Crank && Was == EPhase::Off) StartRolls();
			if (Phase == EPhase::Catch)
			{
				if (Was != EPhase::Crank) StartRolls();
				CatchPos = Sets[1] && !Sets[1]->CatchClip.Pcm.empty()
					? std::max(0.0, Sets[1]->CatchClip.Catch - 0.1) * Sets[1]->CatchClip.Rate : -1;
			}
		}
	}

	void Render(float* Out, int N, int Rate)
	{
		OutRate = std::max(Rate, 8000);
		const double Dt = 1.0 / OutRate;
		for (int I = 0; I < N; ++I)
		{
			Step(Dt);
			double R = 0, S = 0;
			if (Sets[0] && SourceMix < 0.999)
			{
				double Rec = RecordedSample(*Sets[0], Dt);
				if (K.BodyDb != 0)
				{
					// Its body's note goes up with the revs as a real engine's does (a fixed one is heard as a held tone).
					if (++BodyTick >= 64)
					{
						BodyTick = 0;
						const double Up = std::clamp(std::pow(std::max(Rpm, 1.0) / K.IdleRpm, 0.6), 1.0, 2.6);
						Body.Peak(K.BodyHz * Up, 0.8, K.BodyDb, OutRate);
					}
					Rec = Body.Run(Rec);
				}
				R = Rasp[0].Run(Boom[0].Run(Colour[0].Run(Rec))) * RecordedGain;
			}
			if (Sets[1] && SourceMix > 0.001) S = Rasp[1].Run(Boom[1].Run(Colour[1].Run(SimSample(*Sets[1], Dt))));
			if (!Sets[1]) SourceMix = 0;
			if (!Sets[0]) SourceMix = 1;
			double X = (R * std::cos(SourceMix * Pi / 2) + S * std::sin(SourceMix * Pi / 2)) * KindGain * RevG;
			// The throttle's tone: closed she is duller (a gentle low-pass mixed in), open she is all there.
			const double A = 1 - std::exp(-2 * Pi * 900 / OutRate);
			Tone += (X - Tone) * A;
			const double Bright = 0.55 + 0.45 * std::clamp(std::max(Throttle, Load), 0.0, 1.0);
			X = Tone + (X - Tone) * Bright;
			Out[I] = float(std::clamp(X, -1.0, 1.0));
		}
	}
};

EngineVoice::EngineVoice() : P(std::make_unique<Impl>()) {}
EngineVoice::~EngineVoice() = default;

bool EngineVoice::Setup(const VoiceLibrary& Lib, const std::string& Kind, uint32_t Seed, EVoiceSource Source)
{
	const VoiceKind* K = Lib.Kind(Kind);
	if (!K) return false;
	Impl& I = *P;
	I.K = *K;
	I.Sets[0] = Lib.Set(K->Recorded);
	I.Sets[1] = Lib.Set(K->Simulated);
	I.Valid = I.Sets[0] || I.Sets[1];
	I.Source = Source;
	// (a kind with one source plays it on either setting: a motorbike is simulated only until its recordings come in)
	I.SourceMix = !I.Sets[0] || (Source == EVoiceSource::Simulated && I.Sets[1]) ? 1 : 0;
	// Her own character, for life (from her seed): a hair of pitch, each cylinder's strength and timing, her exhaust's
	// colour, her bass's note, her tappets.
	I.Life = Rng(uint64_t(Seed) * 2654435761ull + 7);
	I.Roll = Rng(uint64_t(Seed) ^ 0xA5A5F00Dull);
	// (the person, 15 Dec 20:21: "5-10 sound variations per vehicle (engine type) so that they don't always sound the
	// same": wide enough that two trucks of a kind are heard as two engines)
	I.Pitch = I.Life.Range(0.93, 1.07);
	const double Lumpy = I.Life.Range(0.4, 2.4);   // how uneven her cylinders are (a sweet one to a lumpy old one)
	for (int C = 0; C < 16; ++C)
	{
		I.CylGain[C] = std::pow(10, I.Life.Range(-Lumpy, Lumpy) / 20);
		I.CylLate[C] = I.Life.Range(-0.015, 0.015);
	}
	const double ColHz = I.Life.Range(250, 900), ColDb = I.Life.Range(-5, 5);
	const double BoomHz = I.Life.Range(70, 220), BoomDb = I.Life.Range(-3, 6);
	const double RaspHz = I.Life.Range(1800, 4500), RaspDb = I.Life.Range(-6, 5);
	for (int J = 0; J < 2; ++J)
	{
		I.Colour[J].Peak(ColHz, 0.9, ColDb, 48000);
		I.Boom[J].Peak(BoomHz, 1.2, BoomDb, 48000);
		I.Rasp[J].Peak(RaspHz, 0.7, RaspDb, 48000);
	}
	if (K->BodyDb != 0) I.Body.Peak(K->BodyHz, 0.8, K->BodyDb, 48000);
	I.KindGain = std::pow(10, K->GainDb / 20);
	I.SubHz = K->SubHz * I.Life.Range(0.9, 1.1);
	I.Sub = K->Sub;
	I.TickLevel = I.Life.Next() < 0.5 ? I.Life.Range(0.004, 0.02) : 0;
	return I.Valid;
}

void EngineVoice::SetSource(EVoiceSource Source) { P->Source = Source; }

void EngineVoice::Set(const VoiceInput& In) { P->In = In; }

void EngineVoice::Render(float* Out, int N, int Rate)
{
	if (!P->Valid)
	{
		std::fill(Out, Out + N, 0.f);
		return;
	}
	P->Render(Out, N, Rate);
}

double EngineVoice::FiringHz() const
{
	const Impl& I = *P;
	const bool bFiring = I.Phase == Impl::EPhase::Catch || I.Phase == Impl::EPhase::Run || I.Phase == Impl::EPhase::Die;
	return bFiring ? I.Rpm * I.K.Cylinders / 120.0 : 0;
}

const char* EngineVoice::Phase() const
{
	switch (P->Phase)
	{
	case Impl::EPhase::Crank: return "crank";
	case Impl::EPhase::Catch: return "catch";
	case Impl::EPhase::Run: return "run";
	case Impl::EPhase::Die: return "die";
	default: return "off";
	}
}
} // namespace DeadIronSim
