#include "TruckSound/Granular.h"

#include "Vehicle/SimJson.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace DeadIronSim
{
double GrainBank::Lowest() const
{
	double L = 1e9;
	for (const auto* V : {&Pull, &Coast})
		if (!V->empty()) L = std::min(L, double(V->front().Rpm));
	return L < 1e9 ? L : 0;
}

double GrainBank::Highest() const
{
	double H = 0;
	for (const auto* V : {&Pull, &Coast})
		if (!V->empty()) H = std::max(H, double(V->back().Rpm));
	return H;
}

bool ReadWav16(const std::string& Path, std::vector<float>& Out, int& Rate, std::string* Error)
{
	auto Fail = [&](const char* Why) {
		if (Error) *Error = Path + ": " + Why;
		return false;
	};
	FILE* F = std::fopen(Path.c_str(), "rb");
	if (!F) return Fail("can't open");
	std::vector<unsigned char> D;
	unsigned char Buf[65536];
	size_t Got;
	while ((Got = std::fread(Buf, 1, sizeof Buf, F)) > 0) D.insert(D.end(), Buf, Buf + Got);
	std::fclose(F);
	auto U32 = [&](size_t At) { return uint32_t(D[At]) | uint32_t(D[At + 1]) << 8 | uint32_t(D[At + 2]) << 16 | uint32_t(D[At + 3]) << 24; };
	auto U16 = [&](size_t At) { return uint16_t(D[At] | D[At + 1] << 8); };
	if (D.size() < 12 || std::memcmp(D.data(), "RIFF", 4) || std::memcmp(D.data() + 8, "WAVE", 4)) return Fail("not a wav");
	int Channels = 0, Bits = 0;
	Rate = 0;
	size_t At = 12;
	while (At + 8 <= D.size())
	{
		const uint32_t Len = U32(At + 4);
		const size_t Body = At + 8;
		if (!std::memcmp(D.data() + At, "fmt ", 4) && Body + 16 <= D.size())
		{
			if (U16(Body) != 1 && U16(Body) != 0xFFFE) return Fail("not PCM");
			Channels = U16(Body + 2);
			Rate = int(U32(Body + 4));
			Bits = U16(Body + 14);
		}
		else if (!std::memcmp(D.data() + At, "data", 4))
		{
			if (Bits != 16 || Channels < 1) return Fail("not 16-bit PCM");
			const size_t Frames = std::min<size_t>(Len, D.size() - Body) / (2 * size_t(Channels));
			Out.resize(Frames);
			for (size_t i = 0; i < Frames; i++)
			{
				float Sum = 0;
				for (int c = 0; c < Channels; c++) Sum += float(int16_t(U16(Body + (i * Channels + c) * 2))) / 32768.f;
				Out[i] = Sum / float(Channels);
			}
			return true;
		}
		At = Body + Len + (Len & 1);
	}
	return Fail("no data");
}

bool ReadGrainBank(const Json& J, const std::vector<float>& Pcm, int PcmRate, GrainBank& Out, std::string* Error)
{
	auto Fail = [&](const std::string& Why) {
		if (Error) *Error = Why;
		return false;
	};
	GrainBank B;
	B.Name = J.Str("bank", "");
	B.Rate = int(J.Num("rate", 48000));
	if (PcmRate != B.Rate) return Fail("its sound is at " + std::to_string(PcmRate) + " Hz, its plan says " + std::to_string(B.Rate));
	B.Cylinders = int(J.Num("cylinders", 4));
	B.Xfade = uint32_t(std::max(0.0, J.Num("xfade", 96)));
	B.IdleRpm = J.Num("idle_rpm", 0);
	B.TopRpm = J.Num("top_rpm", 0);
	B.RevDb = std::clamp(J.Num("rev_db", 10), 0.0, 20.0);
	B.Pcm = Pcm;
	const Json* G = J.Get("grains");
	if (!G || !G->IsArray()) return Fail("no grains");
	B.Take = J.Str("mode", "") == "take";
	std::vector<float> PullDb, CoastDb;
	for (const Json& E : G->A)
	{
		GrainBank::Grain Gr;
		const double Start = E.Num("start", -1), Len = E.Num("len", 0);
		Gr.Rpm = float(E.Num("rpm", 0));
		if (Start < 0 || Len < 16 || Gr.Rpm <= 0 || Start + Len + B.Xfade > B.Pcm.size()) return Fail("a grain lies outside its sound or has no revs");
		Gr.Start = uint32_t(Start), Gr.Len = uint32_t(Len);
		(E.Bool("pull", true) ? B.Pull : B.Coast).push_back(Gr);
		if (B.Take)
		{
			GrainBank::Mark M;
			M.Start = Gr.Start, M.Len = Gr.Len, M.Rpm = Gr.Rpm, M.Pull = E.Bool("pull", true);
			B.Seq.push_back(M);
		}
		(E.Bool("pull", true) ? PullDb : CoastDb).push_back(float(E.Num("db", -20)));
	}
	// By revs, each list, and each grain's gain to its neighbours' level: the median of the nine nearest in revs, so a
	// louder or quieter cycle (another take, a gust) never jumps out while the rise in level with the revs is kept.
	for (auto [L, Db] : {std::make_pair(&B.Pull, &PullDb), std::make_pair(&B.Coast, &CoastDb)})
	{
		std::vector<size_t> Ix(L->size());
		for (size_t i = 0; i < Ix.size(); i++) Ix[i] = i;
		std::sort(Ix.begin(), Ix.end(), [&](size_t a, size_t b) { return (*L)[a].Rpm < (*L)[b].Rpm; });
		std::vector<GrainBank::Grain> S;
		std::vector<float> D;
		for (size_t i : Ix) S.push_back((*L)[i]), D.push_back((*Db)[i]);
		for (size_t i = 0; i < S.size(); i++)
		{
			const size_t a = i >= 4 ? i - 4 : 0, b = std::min(S.size(), i + 5);
			std::vector<float> W(D.begin() + long(a), D.begin() + long(b));
			std::nth_element(W.begin(), W.begin() + long(W.size() / 2), W.end());
			S[i].Gain = float(std::pow(10.0, std::clamp(double(W[W.size() / 2] - D[i]), -6.0, 6.0) / 20.0));
		}
		*L = S;
	}
	if (B.Take)
	{
		// The take's own order: each cycle's successor where the recording runs straight on, and how long a steady run
		// starts there (a move goes to the start of a long one, so the head settles instead of hopping).
		for (size_t i = 0; i + 1 < B.Seq.size(); i++)
			if (B.Seq[i + 1].Start >= B.Seq[i].Start && B.Seq[i + 1].Start - B.Seq[i].Start <= B.Seq[i].Len + 2) B.Seq[i].Next = int(i + 1);
		for (size_t i = 0; i < B.Seq.size(); i++)
		{
			int n = 0;
			for (int k = B.Seq[i].Next; k >= 0 && n < 40 && std::fabs(std::log(B.Seq[size_t(k)].Rpm / B.Seq[i].Rpm)) < 0.08; k = B.Seq[size_t(k)].Next) n++;
			B.Seq[i].Run = n;
		}
		// Level: a take's loud and quiet moments (a mic gust, the engine turning away) jump out when the head moves between
		// them, so each cycle's level over its neighbourhood (+-3 cycles) is brought most of the way (power 0.85) to the
		// take's middle. The rise with the revs is RevDb's.
		std::vector<double> Rms(B.Seq.size());
		for (size_t i = 0; i < B.Seq.size(); i++)
		{
			double E = 0;
			const auto& M = B.Seq[i];
			for (uint32_t s = 0; s < M.Len; s++) E += double(B.Pcm[M.Start + s]) * B.Pcm[M.Start + s];
			Rms[i] = std::sqrt(E / std::max<uint32_t>(1, M.Len)) + 1e-6;
		}
		std::vector<double> Sm(Rms.size());
		for (size_t i = 0; i < Rms.size(); i++)
		{
			double S = 0;
			int n = 0;
			for (size_t k = i > 3 ? i - 3 : 0; k < std::min(Rms.size(), i + 4); k++) S += Rms[k], n++;
			Sm[i] = S / std::max(1, n);
		}
		std::vector<double> Sorted = Sm;
		std::sort(Sorted.begin(), Sorted.end());
		const double Mid = Sorted.empty() ? 0.1 : Sorted[Sorted.size() / 2];
		for (size_t i = 0; i < B.Seq.size(); i++) B.Seq[i].Gain = float(std::clamp(std::pow(Mid / Sm[i], 0.85), 0.25, 4.0));
		for (auto* L : {&B.Pull, &B.Coast})
			for (auto& Gr : *L) Gr.Gain = 1;
	}
	if (!B.Valid()) return Fail("no grains");
	Out = std::move(B);
	return true;
}

bool LoadGrainBank(const std::string& JsonPath, const std::string& WavPath, GrainBank& Out, std::string* Error)
{
	Json J;
	if (!Json::ParseFile(JsonPath, J, Error)) return false;
	std::vector<float> Pcm;
	int Rate = 0;
	if (!ReadWav16(WavPath, Pcm, Rate, Error)) return false;
	return ReadGrainBank(J, Pcm, Rate, Out, Error);
}

void GranularEngine::SetBank(const GrainBank* Bank, uint32_t Seed)
{
	B = Bank && Bank->Valid() ? Bank : nullptr;
	Rng = Seed * 2654435761u + 12345u;
	for (Stream& St : S) St = Stream();
	F = Follow();
	Played = 0;
	MovesMade = 0;
}

void GranularEngine::Set(double InRpm, double InLoad)
{
	Rpm = std::max(0.0, InRpm);
	Load = std::clamp(InLoad, 0.0, 1.0);
}

double GranularEngine::Next01()
{
	Rng ^= Rng << 13, Rng ^= Rng >> 17, Rng ^= Rng << 5;
	return (Rng & 0xFFFFFF) / double(0x1000000);
}

int GranularEngine::Pick(const std::vector<GrainBank::Grain>& L, int Prev)
{
	if (L.empty()) return -1;
	// The grains recorded nearest these revs: up to four within 3 % (a second within 8 % where they are sparse), never
	// the last again while there is another that near; where the recording has only the one, it repeats rather than
	// stretching a far one.
	const auto It = std::lower_bound(L.begin(), L.end(), Rpm, [](const GrainBank::Grain& G, double R) { return G.Rpm < R; });
	const int At = int(It - L.begin());
	auto Off = [&](int i) { return std::fabs(std::log(std::max(1.0, double(L[size_t(i)].Rpm)) / std::max(1.0, Rpm))); };
	int Lo = At >= int(L.size()) ? int(L.size()) - 1 : At > 0 && Off(At - 1) < Off(At) ? At - 1 : At;
	int Hi = Lo;
	while (Hi - Lo + 1 < 4)
	{
		const bool CanLo = Lo > 0, CanHi = Hi + 1 < int(L.size());
		if (!CanLo && !CanHi) break;
		const int Try = CanLo && (!CanHi || Off(Lo - 1) <= Off(Hi + 1)) ? Lo - 1 : Hi + 1;
		if (Off(Try) > (Hi == Lo ? 0.08 : 0.03)) break;
		(Try < Lo ? Lo : Hi) = Try;
	}
	int N = Hi - Lo + 1;
	int Pickd = Lo + std::min(N - 1, int(Next01() * N));
	if (Pickd == Prev && N > 1) Pickd = Lo + (Pickd - Lo + 1 + int(Next01() * (N - 1))) % N;
	return Pickd;
}

float GranularEngine::StreamSample(Stream& St, const std::vector<GrainBank::Grain>& L, double Step)
{
	if (L.empty()) return 0.f;
	const uint32_t X = std::max<uint32_t>(1, B->Xfade);
	auto At = [&](const GrainBank::Grain& G, double Pos) {
		const double P = std::min(Pos, double(G.Len + X) - 1.001);
		const uint32_t I = uint32_t(P);
		const double F = P - I;
		return float((B->Pcm[G.Start + I] * (1 - F) + B->Pcm[G.Start + I + 1] * F) * G.Gain);
	};
	if (St.Grain < 0)
	{
		St.Grain = Pick(L, -1);
		St.Pos = Next01() * L[size_t(St.Grain)].Len;
		St.Fade = X;
	}
	const GrainBank::Grain* G = &L[size_t(St.Grain)];
	if (St.Pos >= G->Len)
	{
		// This cycle is done: the next one starts here, the last one's tail (the Xfade that followed it on the recording)
		// fading out under it.
		St.Old = St.Grain;
		St.OldPos = St.Pos;
		St.Prev = St.Grain;
		St.Grain = Pick(L, St.Prev);
		St.Pos -= G->Len;
		St.Fade = 0;
		G = &L[size_t(St.Grain)];
		++Played;
	}
	const double Rate = std::clamp(Rpm / std::max(1.0, double(G->Rpm)), MinStretch, MaxStretch);
	LastStretch = Rate;
	float V = At(*G, St.Pos);
	if (St.Fade < X && St.Old >= 0)
	{
		const double U = (St.Fade + 0.5) / X;
		const float In = float(std::sin(U * 1.5707963267948966)), Out = float(std::cos(U * 1.5707963267948966));
		V = V * In + At(L[size_t(St.Old)], St.OldPos) * Out;
		St.OldPos += Step * Rate;
		++St.Fade;
	}
	St.Pos += Step * Rate;
	return V;
}

void GranularEngine::Render(float* Out, int N, int OutRate)
{
	if (!B || OutRate <= 0)
	{
		std::fill(Out, Out + N, 0.f);
		return;
	}
	const double Step = double(B->Rate) / OutRate;
	// Pulling and coasting at equal power by her load (one of them alone where the bank has only one).
	const bool HavePull = !B->Pull.empty(), HaveCoast = !B->Coast.empty();
	const double L = HavePull && HaveCoast ? Load : HavePull ? 1.0 : 0.0;
	const float WP = float(std::sin(L * 1.5707963267948966)), WC = float(std::cos(L * 1.5707963267948966));
	const float WantLoud = float(RevGain());
	if (Loud < 0) Loud = WantLoud;
	const float Ease = 1.f - std::exp(-1.f / (0.02f * float(OutRate)));   // (20 ms)
	for (int i = 0; i < N; i++)
	{
		float V = 0;
		if (B->Take) V = FollowSample(Step);   // (one head through one recording)
		else
		{
			if (HavePull && WP > 0.001f) V += WP * StreamSample(S[0], B->Pull, Step);
			if (HaveCoast && WC > 0.001f) V += WC * StreamSample(S[1], B->Coast, Step);
		}
		Loud += (WantLoud - Loud) * Ease;
		Out[i] = V * Loud;
	}
}

int GranularEngine::Move(int From)
{
	// Where in the take to go for these revs: a cycle recorded near them (pulling or coasting as she is), at the start
	// of a long steady run, never back where it was; a little chance among the best few so a long hold is not one loop.
	const bool WantPull = Load >= 0.5;
	int Best[3] = {-1, -1, -1};
	double Cost[3] = {1e9, 1e9, 1e9};
	for (size_t i = 0; i < B->Seq.size(); i++)
	{
		if (int(i) == From) continue;
		const GrainBank::Mark& M = B->Seq[i];
		const double C = std::fabs(std::log(std::max(1.0, Rpm) / M.Rpm)) + (M.Pull != WantPull ? 0.03 : 0.0) + 0.04 * (1.0 - std::min(1.0, M.Run / 12.0));
		for (int k = 0; k < 3; k++)
			if (C < Cost[k])
			{
				for (int m = 2; m > k; m--) Cost[m] = Cost[m - 1], Best[m] = Best[m - 1];
				Cost[k] = C, Best[k] = int(i);
				break;
			}
	}
	int N = 0;
	while (N < 3 && Best[N] >= 0 && Cost[N] <= Cost[0] + 0.02) N++;
	++MovesMade;
	return Best[std::min(N - 1, int(Next01() * N))];
}

float GranularEngine::FollowSample(double Step)
{
	const std::vector<GrainBank::Mark>& Q = B->Seq;
	if (Q.empty()) return 0.f;
	auto At = [&](uint32_t Start, double Pos) {
		const double P = std::min(double(Start) + Pos, double(B->Pcm.size()) - 2.001);
		const size_t I = size_t(P);
		const double Fr = P - double(I);
		return float(B->Pcm[I] * (1 - Fr) + B->Pcm[I + 1] * Fr);
	};
	if (F.Cur < 0)
	{
		F.Cur = Move(-1);
		F.Pos = 0;
	}
	if (F.Pos >= Q[size_t(F.Cur)].Len)
	{
		// The cycle is done: on along the recording if the next cycle is near enough the revs asked for (within 10 %: the
		// stretch covers it), else move, the old head reading on past the cycle's end (its own recording) as it fades.
		const int Nx = Q[size_t(F.Cur)].Next;
		const double Over = F.Pos - Q[size_t(F.Cur)].Len;
		++Played;
		if (Nx >= 0 && std::fabs(std::log(std::max(1.0, Rpm) / Q[size_t(Nx)].Rpm)) < 0.25)
		{
			F.Cur = Nx;
			F.Pos = Over;
		}
		else
		{
			F.Old = F.Cur;
			F.OldPos = F.Pos;
			F.Cur = Move(F.Cur);
			F.Pos = Over;
			F.FadeLen = std::max<uint32_t>(1, std::min<uint32_t>(B->Xfade, Q[size_t(F.Cur)].Len / 2));
			F.Fade = 0;
		}
	}
	const GrainBank::Mark& M = Q[size_t(F.Cur)];
	const double Rate = std::clamp(Rpm / std::max(1.0, double(M.Rpm)), MinStretch, MaxStretch);
	LastStretch = Rate;
	float V = At(M.Start, F.Pos);
	if (F.Old >= 0 && F.Fade < F.FadeLen)
	{
		const double U = (F.Fade + 0.5) / F.FadeLen;
		V = V * float(std::sin(U * 1.5707963267948966)) + At(Q[size_t(F.Old)].Start, F.OldPos) * float(std::cos(U * 1.5707963267948966));
		F.OldPos += Rate * Step;
		if (++F.Fade >= F.FadeLen) F.Old = -1;
	}
	F.Pos += Rate * Step;
	// the level eases to this cycle's over about 30 ms, so a move never steps it
	if (F.G < 0) F.G = M.Gain;
	F.G += (M.Gain - F.G) * std::min(1.0, Step / (0.03 * B->Rate));
	return V * float(F.G);
}

double GranularEngine::RevGain() const
{
	if (!B) return 1;
	const double Lo = B->IdleRpm > 0 ? B->IdleRpm : B->Lowest(), Hi = B->TopRpm > Lo ? B->TopRpm : std::max(Lo * 1.5, B->Highest());
	const double U = std::clamp(std::log(std::max(1.0, Rpm) / Lo) / std::log(Hi / Lo), 0.0, 1.0);
	return std::pow(10.0, B->RevDb * (U - 0.5) / 20);
}
} // namespace DeadIronSim
