#include "Jet/Jet.h"

#include <algorithm>
#include <cmath>

namespace DeadIronJet
{
namespace
{
double Clamp01(double V) { return std::fmin(1.0, std::fmax(0.0, V)); }
}

JetTuning JetTuning::Grit()
{
	JetTuning T;
	// A 6 mm nozzle at blasting pressure: a tight cone, grit out at about 90 m/s (drawn slower so a
	// streak reads), most of it bouncing off as dust.
	// (0.13.0, the person: "the effect needs to be more air and less sand particles but much more paint dust and
	// rust dust which is beaten away from the surface": half the grit streaks, finer, and nearly every
	// one that lands beats a wisp of paint or rust dust off; the air drives it out harder and further.)
	T.Rate = 700;
	T.Speed = 3200;
	T.Cone = 0.075;
	T.Reach = 230;   // (the blaster cuts out to about 1.8 m, 1 Dec 2026)
	// (Fine, as the clip's: grit a millimetre across, dust coming off as many small soft wisps that
	// thin into a haze, not great globs. The stream itself is a soft cone, DIJetFx's.)
	T.Size = 0.08;
	T.Restitution = 0.22;
	T.PuffChance = 0.85;
	T.PuffSize = 1.0;
	T.PuffGrow = 9;
	T.PuffLife = 3.2;
	T.PuffDrag = 2.0;
	T.PuffFall = 7;
	T.MaxStreaks = 700;
	T.MaxPuffs = 1100;
	// The cloud the clip has: the air blast drives fine dust out along the surface, where it billows up to
	// about a metre across, hangs a few seconds and drifts off; the stream pushes it about as it goes through.
	T.HazeChance = 0.12;
	T.HazeSpeed = 620;
	T.HazeSize = 6;
	T.HazeGrow = 34;
	T.HazeLife = 4.6;
	T.HazeDrag = 1.3;
	T.AirPush = 2600;
	return T;
}

JetTuning JetTuning::Paint()
{
	JetTuning T;
	// An HVLP gun's fan: wider, softer, the droplets fine; a little of it comes back as mist.
	T.Rate = 650;
	T.Speed = 1500;
	T.Cone = 0.17;
	T.Reach = 150;
	T.Size = 0.1;
	T.Restitution = 0;
	T.PuffChance = 0.12;
	T.PuffSize = 1.2;
	T.PuffGrow = 9;
	T.PuffLife = 1.8;
	T.PuffDrag = 3.0;
	T.PuffFall = -2;
	T.MaxStreaks = 500;
	T.MaxPuffs = 300;
	return T;
}

JetTuning JetTuning::Oil()
{
	JetTuning T;
	// An aerosol of penetrating oil through its straw: a thin jet a few metres a second, the drops heavy
	// enough to droop over a metre, sticking where they land; a little fine mist comes back off it.
	T.Rate = 220;
	T.Speed = 520;
	T.Cone = 0.035;
	T.Reach = 95;
	T.Size = 0.22;
	T.Restitution = 0;
	T.PuffChance = 0.05;
	T.PuffSize = 1.2;
	T.PuffGrow = 4;
	T.PuffLife = 0.9;
	T.PuffDrag = 4.0;
	T.PuffFall = 30;
	T.MaxStreaks = 160;
	T.MaxPuffs = 40;
	T.Gravity = 980;
	return T;
}

JetTuning JetTuning::Water()
{
	JetTuning T;
	// A domestic washer's zero-degree nozzle at about 130 bar: water out at well over 100 m/s, drawn
	// slower so a streak reads; a pencil of a jet that carries 4 m (Data/Washer/washer.json reachCm), and
	// shatters on what it meets into a spray thrown back and a light mist. (0.8.0, the person: "too much spray, I
	// couldn't see what I was doing": the mist was a wall of 360 puffs swelling past a metre across; now fewer,
	// smaller and gone sooner, so the panel and its mud show through.)
	T.Rate = 1100;
	T.Speed = 3600;
	T.Cone = 0.022;
	T.Reach = 400;
	T.Size = 0.45;
	T.Restitution = 0.25;
	T.PuffChance = 0.1;
	T.PuffSize = 3;
	T.PuffGrow = 14;
	T.PuffLife = 1.2;
	T.PuffDrag = 3.0;
	T.PuffFall = -4;
	T.MaxStreaks = 800;
	T.MaxPuffs = 110;
	T.TrailMist = 0.06;
	return T;
}

JetTuning JetTuning::Of(EJet Kind) { return Kind == EJet::Grit ? Grit() : Kind == EJet::Oil ? Oil() : Kind == EJet::Water ? Water() : Paint(); }

double Bit::Alpha() const
{
	const double U = Clamp01(Age / std::fmax(1e-3, Life));
	switch (Kind)
	{
	case EBit::Streak: return 1.0 - U * U;
	case EBit::Dust: return std::fmin(1.0, U * 8.0) * (1.0 - U) * (1.0 - U);
	case EBit::Haze: return std::fmin(1.0, U * 4.0) * (1.0 - U);
	default: return std::fmin(1.0, U * 6.0) * (1.0 - U);
	}
}

Jet::Jet(EJet InKind, uint32_t Seed) : T(JetTuning::Of(InKind)), Type(InKind), Rng(Seed ? Seed : 1) {}

double Jet::Rand()
{
	// xorshift32
	Rng ^= Rng << 13;
	Rng ^= Rng >> 17;
	Rng ^= Rng << 5;
	return double(Rng) / 4294967296.0;
}

V3 Jet::InCone(const V3& Dir, double Half)
{
	// A direction within Half of Dir, denser in the middle (a jet's core).
	const V3 D = Dir.Normalized();
	const V3 A = std::fabs(D.z) < 0.9 ? V3(0, 0, 1) : V3(1, 0, 0);
	const V3 U = D.Cross(A).Normalized(), W = D.Cross(U);
	const double R = Half * std::sqrt(Rand()) * (0.55 + 0.45 * Rand());
	const double Phi = Rand() * 2.0 * DeadIronSim::Pi;
	return (D + U * (std::cos(Phi) * std::tan(R)) + W * (std::sin(Phi) * std::tan(R))).Normalized();
}

void Jet::Puff(std::vector<Bit>& Into, const V3& At, const V3& N, const V3& In)
{
	Bit B;
	B.Kind = Type == EJet::Grit ? EBit::Dust : EBit::Mist;
	const double Fast = Type == EJet::Grit ? 160.0 : Type == EJet::Water ? 120.0 : Type == EJet::Oil ? 20.0 : 60.0;
	const double Spread = Type == EJet::Grit ? 220.0 : Type == EJet::Water ? 200.0 : Type == EJet::Oil ? 30.0 : 90.0;
	// Off the surface, spread round it: a ring of dust where the grit lands.
	const V3 Out = (N * (0.6 + 0.6 * Rand()) + (In - N * In.Dot(N)).Normalized() * (0.5 * Rand()) +
		V3(Rand() - 0.5, Rand() - 0.5, Rand() - 0.5) * 0.9).Normalized();
	B.P = At + N * 1.5;
	B.V = Out * (Fast + Spread * Rand());
	B.Life = T.PuffLife * (0.7 + 0.6 * Rand());
	B.Size = T.PuffSize * (0.7 + 0.6 * Rand());
	Into.push_back(B);
	++Puffed;
}

void Jet::Step(double Dt, const V3& Nozzle, const V3& Dir, bool bFiring, const JetSurface& S)
{
	if (Dt <= 0) return;
	Dt = std::fmin(Dt, 0.1);
	// New streaks, spread through the frame so a slow frame doesn't fire in clumps.
	if (bFiring)
	{
		Owed += T.Rate * Dt;
		const int N = int(Owed);
		Owed -= N;
		for (int I = 0; I < N && NStreaks < T.MaxStreaks; ++I)
		{
			Bit B;
			B.Kind = EBit::Streak;
			const V3 D = InCone(Dir, T.Cone);
			B.V = D * (T.Speed * (0.85 + 0.3 * Rand()));
			B.P = Nozzle + B.V * (Dt * Rand());
			B.Life = T.Reach / B.V.Length() * (0.9 + 0.2 * Rand());
			B.Size = T.Size;
			All.push_back(B);
			++NStreaks;
		}
	}
	else Owed = 0;

	std::vector<Bit> Born;
	for (Bit& B : All)
	{
		B.Age += Dt;
		if (B.Kind == EBit::Streak)
		{
			const V3 Was = B.P;
			B.P.AddScaled(B.V, Dt);
			B.V.z -= T.Gravity * Dt;   // (grit and paint barely: they're fast; oil droops)
			if (S.bHit)
			{
				const double A = (Was - S.At).Dot(S.N), C = (B.P - S.At).Dot(S.N);
				if (A > 0 && C <= 0)
				{
					const double U = A / std::fmax(1e-9, A - C);
					const V3 At = Was + (B.P - Was) * U;
					if ((At - S.At).Length() <= S.Radius)
					{
						++Hits;
						const V3 In = B.V.Normalized();
						if (Rand() < T.PuffChance && Puffs() + int(Born.size()) < T.MaxPuffs) Puff(Born, At, S.N, In);
						if (T.HazeChance > 0 && Rand() < T.HazeChance && Puffs() + int(Born.size()) < T.MaxPuffs)
						{
							// Blown out along the surface, away from where the stream lands, lifting a little off it.
							V3 Along = (At - S.At) - S.N * (At - S.At).Dot(S.N);
							if (Along.Length() < 1.0) Along = (In - S.N * In.Dot(S.N)) + V3(Rand() - 0.5, Rand() - 0.5, Rand() - 0.5) * 0.6;
							Along = Along - S.N * Along.Dot(S.N);
							if (Along.Length() < 1e-6) Along = V3(1, 0, 0) - S.N * S.N.x;
							Bit H;
							H.Kind = EBit::Haze;
							H.P = At + S.N * 3.0;
							H.V = (Along.Normalized() + S.N * (0.25 + 0.3 * Rand())).Normalized() * (T.HazeSpeed * (0.6 + 0.8 * Rand()));
							H.Life = T.HazeLife * (0.7 + 0.6 * Rand());
							H.Size = T.HazeSize * (0.7 + 0.6 * Rand());
							Born.push_back(H);
						}
						if (Type != EJet::Paint && T.Restitution > 0)
						{
							// Ricochet: what's left of it off the surface, scattered, short lived.
							const V3 R = B.V - S.N * (2.0 * B.V.Dot(S.N));
							B.V = (R * T.Restitution + V3(Rand() - 0.5, Rand() - 0.5, Rand() - 0.5) * (T.Speed * 0.12));
							B.P = At + S.N * 0.5;
							B.Life = std::fmin(B.Life, B.Age + 0.05 + 0.08 * Rand());
						}
						else B.Age = B.Life;   // paint: it stuck
					}
				}
			}
			if (B.P.z < FloorZ) B.Age = B.Life;
			// (Water: the stream breaks up a little along its way, a wisp of mist off it.)
			if (T.TrailMist > 0 && B.Age < B.Life && Rand() < T.TrailMist * Dt && Puffs() + int(Born.size()) < T.MaxPuffs)
			{
				Bit M;
				M.Kind = EBit::Mist;
				M.P = B.P;
				M.V = B.V * 0.02 + V3(Rand() - 0.5, Rand() - 0.5, Rand() - 0.5) * 40.0;
				M.Life = T.PuffLife * (0.4 + 0.4 * Rand());
				M.Size = T.PuffSize * 0.5;
				Born.push_back(M);
			}
		}
		else
		{
			// Puffs: slowed by the air, grow, sink (dust) or lift (mist). The haze hangs and swells.
			const bool bHaze = B.Kind == EBit::Haze;
			const double K = std::exp(-(bHaze ? T.HazeDrag : T.PuffDrag) * Dt);
			B.V = B.V * K;
			B.V.z -= (bHaze ? T.PuffFall * 0.15 : T.PuffFall) * Dt;
			// The air in the stream: what it passes through is pushed on along it and out from its middle.
			if (bFiring && T.AirPush > 0)
			{
				const V3 Off = B.P - Nozzle;
				const double Along = Off.Dot(Dir);
				if (Along > 0 && Along < T.Reach)
				{
					const V3 Across = Off - Dir * Along;
					const double R = Across.Length(), Width = 12.0 + Along * 0.18;
					if (R < Width)
					{
						const double W = 1.0 - R / Width;
						const V3 Out = R > 1e-6 ? Across * (1.0 / R) : V3();
						V3 Push = Dir * 0.65 + Out * 0.35;
						// (At the surface the air turns along it: never pushed through it.)
						if (S.bHit && Push.Dot(S.N) < 0) Push = Push - S.N * Push.Dot(S.N);
						B.V.AddScaled(Push, T.AirPush * W * Dt);
					}
				}
			}
			B.P.AddScaled(B.V, Dt);
			B.Size += (bHaze ? T.HazeGrow : T.PuffGrow) * Dt * (1.0 - std::fmin(1.0, B.Age / B.Life));
			if (B.P.z < FloorZ + B.Size * 0.3)
			{
				B.P.z = FloorZ + B.Size * 0.3;
				if (B.V.z < 0) B.V.z = 0;
			}
		}
	}
	// Puffs born this frame.
	for (Bit& B : Born) All.push_back(B);
	All.erase(std::remove_if(All.begin(), All.end(), [](const Bit& B) { return B.Age >= B.Life; }), All.end());
	NStreaks = 0;
	for (const Bit& B : All) NStreaks += B.Kind == EBit::Streak;
	// Too many puffs (a long blast): the oldest go first.
	if (Puffs() > T.MaxPuffs)
	{
		int Over = Puffs() - T.MaxPuffs;
		for (Bit& B : All)
			if (Over > 0 && B.Kind != EBit::Streak)
			{
				B.Age = B.Life;
				--Over;
			}
		All.erase(std::remove_if(All.begin(), All.end(), [](const Bit& B) { return B.Age >= B.Life; }), All.end());
	}
}
} // namespace DeadIronJet
