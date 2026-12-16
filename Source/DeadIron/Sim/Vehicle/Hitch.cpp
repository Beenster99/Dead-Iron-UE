#include "Hitch.h"

#include "Fix/MachineRules.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "SimJson.h"

namespace DeadIronSim
{
// (No anonymous namespace: Unreal merges .cpp files, so the helpers are static and named Hitch*.)

static V3 HitchVec(const Json* A, const V3& Fallback = V3())
{
	return A && A->IsArray() && A->Size() >= 3 ? V3(A->At(0), A->At(1), A->At(2)) : Fallback;
}

static double HitchClamp(double V, double Lo, double Hi) { return V < Lo ? Lo : (V > Hi ? Hi : V); }

// How fast a point fixed to her is moving (world).
static V3 HitchVelocityAt(const TruckState& S, const V3& P) { return S.Vel + S.AngVel.Cross(P - S.Pos); }

// A trailer whose drawbar or coupling head has been taken off can't be towed.
static bool HitchBroken(const TruckState& S) { return S.IsGone("drawbar") || S.IsGone("hitch"); }

// The truck's handbrake holds her trailer too (a car's lever counts once it is well up).
static bool HitchTugHandbrake(const TruckState& T) { return T.Handbrake && (T.HandPull < 0 || T.HandPull > 0.5); }

bool HitchSpec::FromJson(const Json& J)
{
	*this = HitchSpec();
	if (const Json* Tp = J.Get("towPoints"))
		if (const Json* R = Tp->Get("rear"))
			if (R->IsArray())
			{
				HasHook = true;
				Hook = HitchVec(R);
			}
	// (V5) The towing kits, as a tug.
	if (const Json* Tw = J.Get("tow"); Tw && Tw->IsObject())
	{
		Rating = Tw->Num("rating", Rating);
		TrailerBrake = Tw->Num("trailerBrake", TrailerBrake);
	}
	if (const Json* U = J.Get("underlift"); U && U->IsObject() && U->Num("on") > 0.5)
	{
		HasUnderlift = true;
		Underlift = HitchVec(U->Get("at"), HasHook ? Hook : V3());
		UnderliftLift = U->Num("lift", UnderliftLift);
		UnderliftCapacity = U->Num("capacity", UnderliftCapacity);
	}
	if (const Json* B = J.Get("winchBar"); B && B->IsObject() && B->Num("on") > 0.5)
	{
		HasWinchBar = HasHook;
		WinchBar = B->Num("bar", WinchBar);
	}
	const Json* T = J.Get("trailer");
	IsTrailer = T && T->IsObject();
	if (!IsTrailer) return true;
	// (A trailer has no hook of her own that another trailer couples to.)
	HasHook = false;
	Ball = T->Bool("ball");
	Pivot = HitchVec(T->Get("pivot"));
	Bar = T->Num("bar");
	Reach = T->Num("reach", Reach);
	Lift = T->Num("lift", Ball ? Lift : 1e9);
	Stiffness = T->Num("stiffness");
	Damping = T->Num("damping");
	Most = T->Num("most", Most);
	CoupleSpeed = T->Num("coupleSpeed", CoupleSpeed);
	Settle = T->Num("settle", Settle);
	Clear = T->Num("clear", Clear);
	const Json* Jo = T->Get("jockey");
	HasJockey = Jo && Jo->IsArray();
	if (HasJockey)
	{
		Jockey = HitchVec(Jo);
		JockeyStiffness = T->Num("jockeyStiffness");
		JockeyDamping = T->Num("jockeyDamping");
		JockeyDrag = T->Num("jockeyDrag");
		JockeyRaise = T->Num("jockeyRaise", JockeyRaise);
	}
	HandStiffness = T->Num("handStiffness", HandStiffness);
	HandDamping = T->Num("handDamping", HandDamping);
	HandMost = T->Num("handMost", HandMost);
	HandLift = T->Num("handLift", HandLift);
	// A coupling that can't do anything (Dead Iron's engine crane: never coupled) is no trailer to tow.
	if (Stiffness <= 0 || Reach <= 0) IsTrailer = false;
	return true;
}

bool HitchSpec::LoadFile(const std::string& Path, HitchSpec& Out, std::string* Error)
{
	Json J;
	if (!Json::ParseFile(Path, J, Error)) return false;
	return Out.FromJson(J);
}

V3 HitchHeadWorld(const HitchMember& T) { return T.Sim->DesignToWorld(*T.S, T.Spec->Pivot); }
V3 HitchHookWorld(const HitchMember& T) { return T.Sim->DesignToWorld(*T.S, T.Spec->Hook); }

// The hook trailer (or towed truck) T goes on, on tug O: her tow hook, or her underlift's cradle raised.
static V3 HitchHookFor(const HitchMember& T, const HitchMember& O)
{
	if (T.Spec->OnUnderlift && O.Spec->HasUnderlift)
		return O.Sim->DesignToWorld(*O.S, O.Spec->Underlift + V3(0, O.Spec->UnderliftLift, 0));
	return HitchHookWorld(O);
}

static int HitchIndexOf(const std::vector<HitchMember>& M, const TruckState* S)
{
	if (!S) return -1;
	for (size_t i = 0; i < M.size(); i++)
		if (M[i].S == S) return int(i);
	return -1;
}

int HitchTugOf(const std::vector<HitchMember>& M, size_t I)
{
	return I < M.size() && M[I].H ? HitchIndexOf(M, M[I].H->Tug) : -1;
}

int HitchTrailerOf(const std::vector<HitchMember>& M, size_t I)
{
	if (I >= M.size()) return -1;
	for (size_t k = 0; k < M.size(); k++)
		if (M[k].H && M[k].H->Tug == M[I].S) return int(k);
	return -1;
}

std::vector<std::vector<size_t>> HitchStepOrder(const std::vector<HitchMember>& M)
{
	std::vector<std::vector<size_t>> Out;
	std::vector<bool> Done(M.size(), false);
	for (size_t i = 0; i < M.size(); i++)
	{
		if (Done[i]) continue;
		const int Tug = HitchTugOf(M, i), Tr = HitchTrailerOf(M, i);
		if (Tug >= 0 && !Done[size_t(Tug)])
			Out.push_back({size_t(Tug), i}), Done[size_t(Tug)] = true;
		else if (Tr >= 0 && !Done[size_t(Tr)])
			Out.push_back({i, size_t(Tr)}), Done[size_t(Tr)] = true;
		else
			Out.push_back({i});
		Done[i] = true;
	}
	return Out;
}

static bool HitchCanTow(const std::vector<HitchMember>& M, size_t J)
{
	const HitchMember& O = M[J];
	return O.S && O.Sim && O.Spec && !O.Spec->IsTrailer && O.Spec->HasHook && HitchTrailerOf(M, J) < 0;
}

double HitchMass(const HitchMember& T)
{
	return T.S && T.Sim ? T.Sim->Spec().Mass - T.S->MassOff + T.S->Cargo : 0;
}

double HitchFrontLoad(const HitchMember& T)
{
	if (!T.S || !T.Sim) return 0;
	const VehicleSpec& V = T.Sim->Spec();
	const double Rear = V.HasRear2 ? (V.Rear.Z + V.Rear2.Z) / 2 : V.Rear.Z;
	const double Base = Rear - V.Front.Z;
	const double Share = Base > 1e-6 ? HitchClamp((Rear - T.Sim->Kit().Com.z) / Base, 0, 1) : 0.5;
	return HitchMass(T) * Share;
}

std::string HitchWhyNot(const std::vector<HitchMember>& M, size_t I, size_t J)
{
	if (I >= M.size() || J >= M.size() || !M[J].Spec) return "";
	const HitchSpec& Tug = *M[J].Spec;
	char Buf[160];
	const double Kg = HitchMass(M[I]);
	if (Tug.Rating > 0 && Kg > Tug.Rating)
	{
		std::snprintf(Buf, sizeof Buf, "Too heavy for her drawbar (%.1f t; it's rated for %.1f t).", Kg / 1000, Tug.Rating / 1000);
		return Buf;
	}
	if (M[I].Spec && M[I].Spec->OnUnderlift && Tug.UnderliftCapacity > 0 && HitchFrontLoad(M[I]) > Tug.UnderliftCapacity)
	{
		std::snprintf(Buf, sizeof Buf, "Too heavy for her underlift (%.1f t on her front; it lifts %.1f t).", HitchFrontLoad(M[I]) / 1000, Tug.UnderliftCapacity / 1000);
		return Buf;
	}
	return "";
}

// How far truck j's hook is from trailer i's coupling: across the ground, and up or down (ball); or
// how far off the bar's length it is (bar), and whether it is ahead of her.
struct HitchGap
{
	double Across = 1e9, Up = 0, Ahead = 1;
};

static HitchGap HitchGapTo(const HitchMember& T, const HitchMember& O)
{
	const V3 Head = HitchHeadWorld(T), Hook = HitchHookFor(T, O);
	HitchGap G;
	const V3 D = Hook - Head;
	if (T.Spec->Ball)
	{
		G.Across = std::sqrt(D.x * D.x + D.z * D.z);
		G.Up = D.y;
		// (Facing more or less her way: nobody backs a car on to a trailer from her side.)
		const V3 Fa = V3(0, 0, -1).Rotated(T.S->Rot), Fb = V3(0, 0, -1).Rotated(O.S->Rot);
		G.Ahead = Fa.x * Fb.x + Fa.z * Fb.z;
	}
	else
	{
		const double L = D.Length();
		G.Across = std::fabs(L - T.Spec->Bar);
		// (Dead Iron: in front of her, within about fifty degrees of straight ahead.)
		const V3 Ahead = T.Sim->DesignToWorld(*T.S, T.Spec->Pivot + V3(0, 0, -1)) - Head;
		G.Ahead = (D.x * Ahead.x + D.z * Ahead.z) / (L > 0 ? L : 1);
	}
	return G;
}

static void HitchCouple(HitchMember& T, const HitchMember& O)
{
	HitchState& H = *T.H;
	H.Tug = O.S;
	H.Unhitched = false;
	const V3 Head = HitchHeadWorld(T), Hook = HitchHookFor(T, O);
	// (Where the head is now, less where it will sit: it slides home from here. On a bar, how much
	// longer or shorter than the bar the gap is, in Slide.x.)
	H.Slide = T.Spec->Ball ? Head - Hook : V3((Hook - Head).Length() - T.Spec->Bar, 0, 0);
	T.S->Handbrake = false;
	T.S->Events |= EvClunk;
}

void HitchTick(std::vector<HitchMember>& M, double Dt)
{
	for (size_t i = 0; i < M.size(); i++)
	{
		HitchMember& T = M[i];
		if (!T.S || !T.Sim || !T.Spec || !T.H || !T.Spec->IsTrailer) continue;
		HitchState& H = *T.H;
		const HitchSpec& Sp = *T.Spec;
		// (A coupling to a truck that has gone is no coupling; nor one with her drawbar or head off.)
		const int Tug = HitchIndexOf(M, H.Tug);
		if (H.Tug && (Tug < 0 || HitchBroken(*T.S)))
		{
			H.Tug = nullptr;
			H.Slide = V3();
			T.S->Handbrake = true;
		}
		// (V5: a truck on a tug's underlift or winch bar is only a trailer while she is on it.)
		if (Sp.Towed && !H.Tug)
		{
			H.IsTowed = false;
			continue;
		}
		if (H.Tug)
		{
			// The head sliding home.
			const double Step = Sp.Settle * Dt;
			if (Sp.Ball)
			{
				const double L = H.Slide.Length();
				H.Slide = L <= Step ? V3() : H.Slide * (1 - Step / L);
			}
			else
			{
				const double d = H.Slide.x;
				H.Slide.x = std::fabs(d) <= Step ? 0 : d - (d > 0 ? Step : -Step);
			}
			H.Jockey = std::min(Sp.JockeyRaise, H.Jockey + 0.3 * Dt);
		}
		else
		{
			H.Jockey = std::max(0.0, H.Jockey - 0.3 * Dt);
			if (!HitchBroken(*T.S))
			{
				// COUPLING BY NEARNESS: a hook within reach, the truck going slowly.
				bool Near = false;
				for (size_t j = 0; j < M.size(); j++)
				{
					if (j == i || !HitchCanTow(M, j) || !HitchWhyNot(M, i, j).empty()) continue;
					const HitchGap G = HitchGapTo(T, M[j]);
					if (G.Across < Sp.Reach + Sp.Clear) Near = true;
					const V3& V = M[j].S->Vel;
					if (H.Unhitched || G.Across > Sp.Reach || std::fabs(G.Up) > Sp.Lift) continue;
					if (G.Ahead < (Sp.Ball ? 0.0 : 0.64) || std::sqrt(V.x * V.x + V.z * V.z) > Sp.CoupleSpeed) continue;
					HitchCouple(T, M[j]);
					break;
				}
				// (Let go by hand, she may couple again once the truck has drawn clear.)
				if (H.Unhitched && !Near) H.Unhitched = false;
			}
		}
		// Her brakes are the truck's: its pedal, and its handbrake holds her too.
		const int Now = HitchIndexOf(M, H.Tug);
		if (Now >= 0)
		{
			const TruckState& G = *M[size_t(Now)].S;
			// (An air line to her brakes, V5's kit, bites harder for the same pedal.)
			const double Gain = M[size_t(Now)].Spec ? M[size_t(Now)].Spec->TrailerBrake : 1.0;
			T.S->Brake = std::max(std::min(1.0, G.Brake * Gain), HitchTugHandbrake(G) ? 1.0 : 0.0);
			T.S->Handbrake = false;
			H.Hand = false;
		}
		else
		{
			T.S->Brake = 0;
			// By hand at her drawbar: her handbrake off to move her, on again when she is let go.
			if (H.Hand) T.S->Handbrake = false;
			else if (H.WasHand) T.S->Handbrake = true;
		}
		H.WasHand = H.Hand;
	}
}

// The coupling's force on the trailer (world N) and where on each it acts.
static V3 HitchCouplingForce(const HitchMember& T, const HitchMember& O, V3& OnTrailer, V3& OnTug)
{
	const HitchSpec& Sp = *T.Spec;
	const V3 A = HitchHeadWorld(T), B = HitchHookFor(T, O);
	const V3 Va = HitchVelocityAt(*T.S, A), Vb = HitchVelocityAt(*O.S, B);
	OnTrailer = A;
	OnTug = B;
	// (D5) A worn towing eye's play: the coupling takes no load until it is taken up, then clunks
	// (Sim/Fix/MachineRules.h CouplingPlay; nothing on a sound one).
	const double Play = DeadIronFix::Machine::CouplingPlay(*T.S) - DeadIronFix::Machine::SoundPlay;
	if (Sp.Ball)
	{
		// The head held on the ball (as it slides home) by a stiff spring and damper, every way.
		V3 Gap = B + T.H->Slide - A;
		if (Play > 0)
		{
			const double G = Gap.Length();
			if (G <= Play) return V3();
			if ((Vb - Va).Length() > 0.3) T.S->Events |= EvClunk;
			Gap = Gap * ((G - Play) / G);
		}
		V3 F = Gap * Sp.Stiffness + (Vb - Va) * Sp.Damping;
		const double L = F.Length();
		if (L > Sp.Most) F = F * (Sp.Most / L);
		return F;
	}
	// Dead Iron's rod: along the bar, from the trailer toward the truck, positive draws her on.
	const V3 D = B - A;
	const double Len = D.Length() > 0 ? D.Length() : 1;
	const double Closing = (Vb - Va).Dot(D) / Len;
	double Stretch = Len - (Sp.Bar + T.H->Slide.x);
	if (Play > 0)
	{
		if (std::fabs(Stretch) <= Play) return V3();
		if (std::fabs(Closing) > 0.3) T.S->Events |= EvClunk;
		Stretch -= Stretch > 0 ? Play : -Play;
	}
	const double f = HitchClamp(Sp.Stiffness * Stretch + Sp.Damping * Closing, -Sp.Most, Sp.Most) / Len;
	V3 F = D * f;
	// The turntable's stops: her bar swings with her front axle only as far as its steering lock. Past
	// it the bar binds, and the hook is held on the line of the bar at full lock by a stiff spring
	// across it, both ways: the trailer is turned after the truck, and the truck feels her catch on
	// its side in too tight a turn (0.17.0, the person: the Sixty's bar stood out sideways from the
	// Drover's pintle; "it should move properly behind the truck and catch on the side if too tight an
	// angle is taken"). Within the lock the rod alone, as Dead Iron's.
	const double MaxRad = T.S->Spec ? T.S->Spec->Steering.MaxDeg * 3.14159265358979323846 / 180 : 0;
	if (MaxRad > 0)
	{
		const V3 Fwd = V3(0, 0, -1).Rotated(T.S->Rot), Right = V3(1, 0, 0).Rotated(T.S->Rot);
		const double Ang = std::atan2(D.Dot(Right), D.Dot(Fwd));
		if (std::fabs(Ang) > MaxRad)
		{
			const double Lock = Ang > 0 ? MaxRad : -MaxRad;
			// (Across the bar at full lock, in her own plane; positive where the hook has swung past it.)
			const V3 Across = Right * std::cos(Lock) - Fwd * std::sin(Lock);
			const double Past = D.Dot(Across), Rate = (Vb - Va).Dot(Across);
			double g = Sp.Stiffness * Past + Sp.Damping * Rate;
			// (A stop only pushes back: it never holds the bar to it as the turn opens again.)
			if (g * Past < 0) g = 0;
			F = F + Across * HitchClamp(g, -Sp.Most, Sp.Most);
		}
	}
	return F;
}

void HitchForces(const std::vector<HitchMember>& M, size_t I, const ITerrain& Ground, std::vector<OutsideForce>& Out)
{
	if (I >= M.size()) return;
	const HitchMember& T = M[I];
	if (!T.S || !T.Sim || !T.Spec) return;
	V3 At, Other;
	if (T.H && T.Spec->IsTrailer)
	{
		const int Tug = HitchIndexOf(M, T.H->Tug);
		if (Tug >= 0)
		{
			const V3 F = HitchCouplingForce(T, M[size_t(Tug)], At, Other);
			Out.push_back({F, At});
			if (!T.Spec->Ball)
			{
				// Her steering: where the bar points, in her own frame (to her right is positive).
				const V3 D = Other - At;
				const V3 Fwd = V3(0, 0, -1).Rotated(T.S->Rot), Right = V3(1, 0, 0).Rotated(T.S->Rot);
				const double MaxRad = T.S->Spec ? T.S->Spec->Steering.MaxDeg * 3.14159265358979323846 / 180 : 0;
				T.S->Steer = MaxRad > 0 ? HitchClamp(std::atan2(D.Dot(Right), D.Dot(Fwd)) / MaxRad, -1, 1) : 0;
			}
		}
		else if (T.H->Hand)
		{
			// By hand: her head drawn across the ground to the hands, as hard as a person shoves.
			const HitchSpec& Sp = *T.Spec;
			const V3 Head = HitchHeadWorld(T);
			const V3 V = HitchVelocityAt(*T.S, Head);
			V3 F((T.H->HandAt.x - Head.x) * Sp.HandStiffness - V.x * Sp.HandDamping, 0,
				(T.H->HandAt.z - Head.z) * Sp.HandStiffness - V.z * Sp.HandDamping);
			const double L = std::sqrt(F.x * F.x + F.z * F.z);
			if (L > Sp.HandMost && L > 0)
			{
				F.x *= Sp.HandMost / L;
				F.z *= Sp.HandMost / L;
			}
			// (And her nose held up at its coupled height if she has no jockey wheel to stand on.)
			if (!Sp.HasJockey || T.S->IsGone("jockey"))
			{
				const double Want = Ground.Height(Head.x, Head.z) + Sp.Pivot.y;
				F.y = std::clamp((Want - Head.y) * Sp.HandStiffness * 2.0 - V.y * Sp.HandDamping, 0.0, Sp.HandLift);
			}
			Out.push_back({F, Head});
		}
		if (Tug < 0 && T.Spec->HasJockey && !T.S->IsGone("jockey"))
		{
			// Let go: her nose on the jockey wheel, a stiff prop where it meets the ground that rolls.
			const V3 P = T.Sim->DesignToWorld(*T.S, T.Spec->Jockey + V3(0, T.H->Jockey, 0));
			const double Pen = Ground.Height(P.x, P.z) - P.y;
			if (Pen > 0)
			{
				const V3 V = HitchVelocityAt(*T.S, P);
				const double Up = std::max(0.0, T.Spec->JockeyStiffness * Pen - T.Spec->JockeyDamping * V.y);
				V3 F(-V.x * T.Spec->JockeyDrag, Up, -V.z * T.Spec->JockeyDrag);
				const double H = std::sqrt(F.x * F.x + F.z * F.z), Cap = 0.6 * Up;
				if (H > Cap && H > 0)
				{
					F.x *= Cap / H;
					F.z *= Cap / H;
				}
				Out.push_back({F, P});
			}
		}
	}
	// A truck towing: her end of it.
	const int Tr = HitchTrailerOf(M, I);
	if (Tr >= 0 && M[size_t(Tr)].Spec)
	{
		const V3 F = HitchCouplingForce(M[size_t(Tr)], T, At, Other);
		Out.push_back({-F, Other});
	}
}

bool HitchToggle(std::vector<HitchMember>& M, size_t I)
{
	if (I >= M.size()) return false;
	HitchMember& T = M[I];
	if (!T.S || !T.Spec || !T.H || !T.Spec->IsTrailer) return false;
	HitchState& H = *T.H;
	if (H.Tug)
	{
		H.Tug = nullptr;
		H.Slide = V3();
		// (And will not couple herself again until the truck has drawn clear; let go, she stands on her own parking brake.)
		H.Unhitched = true;
		T.S->Handbrake = true;
		T.S->Brake = 0;
		T.S->Events |= EvClunk;
		return true;
	}
	if (HitchBroken(*T.S)) return false;
	// The nearest hook within reach (by hand the truck may still be creeping).
	int Best = -1;
	double BestD = T.Spec->Reach;
	for (size_t j = 0; j < M.size(); j++)
	{
		if (j == I || !HitchCanTow(M, j) || !HitchWhyNot(M, I, j).empty()) continue;
		const HitchGap G = HitchGapTo(T, M[j]);
		if (std::fabs(G.Up) > T.Spec->Lift || G.Across >= BestD) continue;
		Best = int(j);
		BestD = G.Across;
	}
	if (Best < 0) return false;
	HitchCouple(T, M[size_t(Best)]);
	return true;
}
// ---- (V5) towing a truck ----

HitchSpec TowSpecFor(const Json& Tuning, const HitchSpec& Tug, bool OnUnderlift)
{
	HitchSpec S;
	S.IsTrailer = true;
	S.Towed = true;
	S.OnUnderlift = OnUnderlift;
	// Her coupling: the middle of her front tow points (one, if she has only one).
	V3 A, B;
	bool HasA = false, HasB = false;
	if (const Json* Tp = Tuning.Get("towPoints"))
	{
		if (const Json* F = Tp->Get("front"); F && F->IsArray()) A = HitchVec(F), HasA = true;
		if (const Json* F = Tp->Get("frontLeft"); F && F->IsArray()) B = HitchVec(F), HasB = true;
	}
	S.Pivot = HasA && HasB ? (A + B) * 0.5 : HasA ? A : B;
	S.Ball = OnUnderlift;
	S.Bar = OnUnderlift ? 0 : Tug.WinchBar;
	// (By hand only: nearness never puts a truck on.)
	S.Reach = 2.5;
	S.Lift = 1.2;
	S.Stiffness = OnUnderlift ? 6e5 : 4e5;
	S.Damping = OnUnderlift ? 6e4 : 4e4;
	S.Settle = OnUnderlift ? 0.25 : 0.4;
	S.Clear = 0;
	return S;
}

std::string TowToggle(std::vector<HitchMember>& M, size_t I, const Json& Tuning)
{
	if (I >= M.size() || !M[I].S || !M[I].Sim || !M[I].H) return "She can't be towed.";
	HitchMember& T = M[I];
	HitchState& H = *T.H;
	if (H.IsTowed && H.Tug)
	{
		// Let go: set down, her handbrake on.
		H.Tug = nullptr;
		H.Slide = V3();
		H.IsTowed = false;
		T.S->Handbrake = true;
		T.S->Brake = 0;
		T.S->Events |= EvClunk;
		return "";
	}
	if (T.Spec && T.Spec->IsTrailer && !T.Spec->Towed) return "She's a trailer: couple her at her drawbar.";
	if (T.Sim->Spec().Tracked) return "Not a tracked machine.";
	// The nearest tug's underlift or winch bar within reach of her front, facing her way.
	int Best = -1;
	bool BestLift = false;
	double BestD = 1e9;
	std::string Why = "No underlift or winch bar close enough to her front.";
	for (size_t j = 0; j < M.size(); j++)
	{
		if (j == I || !HitchCanTow(M, j) || !(M[j].Spec->HasUnderlift || M[j].Spec->HasWinchBar)) continue;
		for (int Lift = 1; Lift >= 0; Lift--)
		{
			if (Lift ? !M[j].Spec->HasUnderlift : !M[j].Spec->HasWinchBar) continue;
			HitchSpec Try = TowSpecFor(Tuning, *M[j].Spec, Lift != 0);
			const HitchSpec* Was = T.Spec;
			T.Spec = &Try;
			const HitchGap G = HitchGapTo(T, M[j]);
			const std::string No = HitchWhyNot(M, I, j);
			T.Spec = Was;
			if (G.Across > Try.Reach || G.Ahead < 0.64 || G.Across >= BestD) continue;
			if (!No.empty())
			{
				Why = No;
				continue;
			}
			Best = int(j);
			BestLift = Lift != 0;
			BestD = G.Across;
		}
	}
	if (Best < 0) return Why;
	H.Towed = TowSpecFor(Tuning, *M[size_t(Best)].Spec, BestLift);
	H.IsTowed = true;
	T.Spec = &H.Towed;
	HitchCouple(T, M[size_t(Best)]);
	return "";
}
} // namespace DeadIronSim
