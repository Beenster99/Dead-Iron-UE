// A lorry that carries a dead truck on her deck: see Deck.h.
#include "Haul/Deck.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "Recovery/Recovery.h"
#include "Vehicle/SimJson.h"

namespace DeadIronSim
{
namespace
{
constexpr double G = 9.81;
constexpr double DeckPi = 3.14159265358979323846;

double Clamp01(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

// A point in the world in a truck's design frame (the inverse of TruckSim::DesignToWorld).
V3 WorldToDesign(const DeckMember& T, const V3& P)
{
	return (P - T.S->Pos).Rotated(T.S->Rot.Conjugate()) + T.Sim->Kit().Com;
}

// The rotation whose columns are x, y, z (unit and square to each other).
Quat FromBasis(const V3& x, const V3& y, const V3& z)
{
	const double m00 = x.x, m01 = y.x, m02 = z.x;
	const double m10 = x.y, m11 = y.y, m12 = z.y;
	const double m20 = x.z, m21 = y.z, m22 = z.z;
	const double Tr = m00 + m11 + m22;
	Quat q;
	if (Tr > 0)
	{
		const double s = 0.5 / std::sqrt(Tr + 1.0);
		q = Quat((m21 - m12) * s, (m02 - m20) * s, (m10 - m01) * s, 0.25 / s);
	}
	else if (m00 > m11 && m00 > m22)
	{
		const double s = 2.0 * std::sqrt(1.0 + m00 - m11 - m22);
		q = Quat(0.25 * s, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s);
	}
	else if (m11 > m22)
	{
		const double s = 2.0 * std::sqrt(1.0 + m11 - m00 - m22);
		q = Quat((m01 + m10) / s, 0.25 * s, (m12 + m21) / s, (m02 - m20) / s);
	}
	else
	{
		const double s = 2.0 * std::sqrt(1.0 + m22 - m00 - m11);
		q = Quat((m02 + m20) / s, (m12 + m21) / s, 0.25 * s, (m10 - m01) / s);
	}
	return q.Normalized();
}

Quat Slerp(Quat a, const Quat& b, double t)
{
	double c = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
	if (c < 0)
	{
		a = Quat(-a.x, -a.y, -a.z, -a.w);
		c = -c;
	}
	double ka = 1 - t, kb = t;
	if (c < 0.9995)
	{
		const double th = std::acos(c), s = std::sin(th);
		ka = std::sin((1 - t) * th) / s;
		kb = std::sin(t * th) / s;
	}
	return Quat(a.x * ka + b.x * kb, a.y * ka + b.y * kb, a.z * ka + b.z * kb, a.w * ka + b.w * kb).Normalized();
}

// Her leading and trailing axles along her own length: a six-wheeler's bogie bears at its middle.
void AxlesOf(const VehicleSpec& V, bool Front, double& Lead, double& Trail)
{
	const double Rear = V.HasRear2 ? (V.Rear.Z + V.Rear2.Z) / 2 : V.Rear.Z;
	Lead = Front ? V.Front.Z : Rear;
	Trail = Front ? Rear : V.Front.Z;
}

double MassOf(const TruckState& S) { return S.Spec ? S.Spec->Mass - S.MassOff + S.Cargo : 0; }

int Find(const std::vector<DeckMember>& M, const TruckState* S)
{
	for (size_t i = 0; i < M.size(); i++)
		if (M[i].S == S) return int(i);
	return -1;
}

int FindSlot(const std::vector<DeckMember>& M, int Slot)
{
	if (Slot < 0) return -1;
	for (size_t i = 0; i < M.size(); i++)
		if (M[i].Slot == Slot) return int(i);
	return -1;
}

const DeckSpec* DeckOf(const DeckMember& L) { return L.Deck && L.Haul && L.Haul->Deck.Has ? &L.Haul->Deck : nullptr; }

// Which of her ends a lorry's hook is on: 1 her front (either towing eye), -1 her rear, 0 neither.
int HookEnd(const RecoveryWorld& W, int TruckSlot, int Point)
{
	const RecoverySpec* R = W.SpecOf(TruckSlot);
	if (!R || Point < 0 || Point >= int(R->TowPoints.size())) return 0;
	const std::string& N = R->TowPoints[size_t(Point)].Name;
	if (N == "front" || N == "frontLeft") return 1;
	if (N == "rear") return -1;
	return 0;
}

// The lorry's winch, if its hook is on truck T: else null.
WinchState* HookedOn(RecoveryWorld* W, const DeckMember& L, const DeckMember& T)
{
	if (!W || L.Slot < 0 || T.Slot < 0) return nullptr;
	WinchState* w = W->Winch(L.Slot);
	if (!w || w->Hook != EHook::Anchored || !w->On.IsTruck() || w->On.Truck != T.Slot) return nullptr;
	return HookEnd(*W, T.Slot, w->On.Point) != 0 ? w : nullptr;
}

bool DrivesOff(const TruckState& S, bool Front)
{
	return S.Engine.Running && !S.Handbrake && S.Throttle > 0.05 && (Front ? S.Gear < 0 : S.Gear > 0);
}

double Flat(const V3& v) { return std::sqrt(v.x * v.x + v.z * v.z); }

// How fast a truck nothing holds rolls back along a deck that drives away under her (m/s).
constexpr double RollBackSpeed = 1.0;

// The furthest back along the rails her leading axle goes with the ramps up: her trailing axle at the hinge,
// the raised ramps standing behind it.
double TailS(const DeckSpec& D, const VehicleSpec& V, bool Front)
{
	double Lead, Trail;
	AxlesOf(V, Front, Lead, Trail);
	return D.FootZ() - D.HingeZ + std::fabs(Trail - Lead);
}

// A truck tipped off a leaning deck: moved out over its low side, clear of it, to fall beside it.
void TipOff(const DeckMember& L, DeckMember& T)
{
	if (!L.S || !L.S->Spec || !T.S || !T.S->Spec) return;
	const V3 Right = V3(1, 0, 0).Rotated(L.S->Rot);
	const double Side = Right.y < 0 ? 1.0 : -1.0;
	const VehicleSpec& LV = *L.S->Spec;
	const VehicleSpec& TV = *T.S->Spec;
	const double Out = LV.Front.HalfTrack + LV.Wheel.Width + TV.Front.HalfTrack + TV.Wheel.Width + 0.3;
	const V3 Flat(Right.x, 0, Right.z);
	const double n = std::sqrt(Flat.x * Flat.x + Flat.z * Flat.z);
	if (n < 1e-6) return;
	T.S->Pos = T.S->Pos + Flat * (Side * Out / n);
	T.S->Vel = L.S->Vel;
}

void LetGo(CarriedState& C)
{
	C = CarriedState();
}
} // namespace

// ---- the deck's numbers ----

double DeckSpec::FootZ() const
{
	return HingeZ + std::sqrt(std::max(0.0, RampLength * RampLength - HingeH * HingeH));
}

double DeckSpec::Rail(double Z, double Open) const
{
	const double Foot = FootZ();
	// Her rails as they are with no tilt: ramps, sloping tail, flat deck.
	double Level;
	if (Z >= Foot) Level = 0;
	else if (Z >= HingeZ) Level = HingeH * (Foot - Z) / std::max(1e-6, Foot - HingeZ);
	else if (Z >= CrestZ) Level = HingeH + (CrestH - HingeH) * (HingeZ - Z) / std::max(1e-6, HingeZ - CrestZ);
	else Level = CrestH;
	if (!Tilt) return Level;
	// A tilt bed let down: one straight slope from the foot to the headboard (level beyond it); on a pivot, the
	// whole bed's plate turned about it, so on past it, rising toward her front.
	const double Pivot = HasTiltPivot ? TiltPivotZ : Stop;
	double Tilted = Z >= Foot ? 0 : CrestH * (Foot - Z) / std::max(1e-6, Foot - Pivot);
	if (!HasTiltPivot && Z <= Stop) Tilted = CrestH;
	const double o = Clamp01(Open);
	return Level + (Tilted - Level) * o;
}

double DeckSpec::TiltDeg(double Open) const
{
	if (!Tilt || !HasTiltPivot) return 0;
	// (Each height along the bed is blended linearly from level to the tilted line, so the plate at `Open` is the
	// line through the pivot with `Open` of the full slope.)
	const double Slope = CrestH / std::max(1e-6, FootZ() - TiltPivotZ);
	return std::atan(Slope * Clamp01(Open)) * 180.0 / DeckPi;
}

int CarriedState::StrapCount() const
{
	int N = 0;
	for (unsigned b = Straps; b; b >>= 1) N += int(b & 1u);
	return N;
}

bool DeckSpec::FromJson(const Json& J)
{
	const Json* D = J.Get("deck");
	Has = D && D->IsObject();
	if (!Has) return true;
	if (const Json* H = D->Get("hinge"))
	{
		HingeZ = H->At(0, HingeZ);
		HingeH = H->At(1, HingeH);
	}
	if (const Json* C = D->Get("crest"))
	{
		CrestZ = C->At(0, CrestZ);
		CrestH = C->At(1, CrestH);
	}
	RampLength = D->Num("rampLength", RampLength);
	Stop = D->Num("stop", Stop);
	TailZ = D->Num("tail", TailZ);
	Capacity = D->Num("capacity", Capacity);
	Overhang = D->Num("overhang", Overhang);
	Catch = D->Num("catch", Catch);
	Side = D->Num("side", Side);
	AlignDeg = D->Num("alignDeg", AlignDeg);
	Settle = D->Num("settle", Settle);
	Off = D->Num("off", Off);
	Rolling = D->Num("rolling", Rolling);
	RampTime = D->Num("rampTime", RampTime);
	Powered = D->Num("powered", 0) > 0.5;
	Tilt = D->Num("tilt", 0) > 0.5;
	HoldDeg = D->Num("holdDeg", HoldDeg);
	Lashed = D->Num("lashed", 0) > 0.5;
	Slide = D->Num("slide", Slide);
	DriveOff = D->Num("driveOff", DriveOff);
	RampX = D->Num("rampX", RampX);
	RampWidth = D->Num("rampWidth", RampWidth);
	if (const Json* P = D->Get("tiltPivot"))
	{
		HasTiltPivot = true;
		TiltPivotZ = P->IsNumber() ? P->N : P->At(0, 0.0);
	}
	if (const Json* F = D->Get("bedFront"))
	{
		HasBedFront = true;
		BedFrontZ = F->IsNumber() ? F->N : F->At(0, 0.0);
	}
	Skids = D->Num("skids", 0) > 0.5;
	BedModelled = D->Num("bedModelled", 0) > 0.5;
	ControlModelled = D->Num("controlModelled", 0) > 0.5;
	DriveOn = D->Num("driveOn", 0) > 0.5;
	DriveOnSpeed = D->Num("driveOnSpeed", DriveOnSpeed);
	LashRings = int(D->Num("lashRings", 0));
	StrapsToLash = int(D->Num("strapsToLash", StrapsToLash));
	if (const Json* C = D->Get("control"); C && C->Size() >= 3)
	{
		HasControl = true;
		Control = V3(C->At(0, 0.0), C->At(1, 0.0), C->At(2, 0.0));
	}
	return true;
}

bool HaulSpec::FromJson(const Json& Tuning)
{
	return Deck.FromJson(Tuning);
}

bool HaulSpec::LoadFile(const std::string& Path, HaulSpec& Out, std::string* Error)
{
	Json J;
	if (!Json::ParseFile(Path, J, Error)) return false;
	return Out.FromJson(J);
}

// ---- the hands ----

std::string DeckToggleRamps(std::vector<DeckMember>& M, size_t Lorry)
{
	if (Lorry >= M.size() || !DeckOf(M[Lorry])) return "She has no ramps.";
	DeckMember& L = M[Lorry];
	const DeckSpec& D = L.Haul->Deck;
	if (L.Deck->Want)
		for (const DeckMember& T : M)
		{
			if (!T.C || T.C->Lorry != L.S || T.C->Home) continue;
			// (A tilt bed on a pivot comes up with a truck anywhere wholly on its bed, as a real one is pumped up
			// with the car stood on it short of the winch post; only one still on the skids stops it.)
			if (D.Tilt && D.HasTiltPivot && T.S && T.S->Spec)
			{
				double Lead, Trail;
				AxlesOf(*T.S->Spec, T.C->Front, Lead, Trail);
				const double TrailZ = D.FootZ() - T.C->S + std::fabs(Trail - Lead);
				if (TrailZ <= D.HingeZ - 0.05) continue;
			}
			return "Not with a truck on her ramps.";
		}
	L.Deck->Want = !L.Deck->Want;
	return std::string();
}

std::string DeckStrap(std::vector<DeckMember>& M, size_t Truck, int Wheel, bool On)
{
	if (Truck >= M.size() || !M[Truck].C || !M[Truck].C->Lorry || !M[Truck].S) return "She isn't on a deck.";
	DeckMember& T = M[Truck];
	const int Li = Find(M, T.C->Lorry);
	const DeckSpec* D = Li >= 0 ? DeckOf(M[size_t(Li)]) : nullptr;
	if (!D || D->LashRings <= 0) return "Her deck has no lashing rings.";
	if (Wheel < 0 || Wheel >= int(T.S->Wheels.size()) || Wheel >= 32) return "Not one of her wheels.";
	const unsigned Bit = 1u << unsigned(Wheel);
	if (On)
	{
		if (T.C->Straps & Bit) return "That wheel is strapped already.";
		T.C->Straps |= Bit;
	}
	else
	{
		if (!(T.C->Straps & Bit)) return "That wheel isn't strapped.";
		T.C->Straps &= ~Bit;
	}
	return std::string();
}

bool DeckStrappedDown(const std::vector<DeckMember>& M, size_t I)
{
	if (I >= M.size() || !M[I].C || !M[I].C->Lorry || !M[I].S) return false;
	const int Li = Find(M, M[I].C->Lorry);
	const DeckSpec* D = Li >= 0 ? DeckOf(M[size_t(Li)]) : nullptr;
	if (!D || D->LashRings <= 0) return false;
	const int Need = std::max(1, std::min(D->StrapsToLash, int(M[I].S->Wheels.size())));
	return M[I].C->StrapCount() >= Need;
}

std::string DeckWhyNot(const DeckMember& L, const DeckMember& T)
{
	const DeckSpec* D = DeckOf(L);
	if (!D) return "She has no deck.";
	if (!T.S || !T.S->Spec || !T.Sim) return "Not a truck.";
	const VehicleSpec& V = *T.S->Spec;
	if (V.Tracked) return "Not on her rails: she runs on tracks.";
	char Buf[160];
	const double Mass = MassOf(*T.S);
	if (Mass > D->Capacity + 1e-6)
	{
		std::snprintf(Buf, sizeof Buf, "Too heavy for her deck (%.1f t; she takes %.1f t).", Mass / 1000, D->Capacity / 1000);
		return Buf;
	}
	// Her length behind her leading axle, either way she goes up (the shorter way is the one asked).
	const double RearTail = V.Body.RubEnds1 - V.Front.Z;  // nose first: her tail behind her front axle
	double Lead, Trail;
	AxlesOf(V, false, Lead, Trail);
	const double NoseTail = Lead - V.Body.RubEnds0;      // tail first: her nose behind her rear axles
	const double Behind = std::min(RearTail, NoseTail);
	const double Over = D->Stop + Behind - (D->TailZ + D->Overhang);
	if (Over > 1e-6)
	{
		std::snprintf(Buf, sizeof Buf, "Too long for her deck (%.1f m past her tail).", D->Stop + Behind - D->TailZ);
		return Buf;
	}
	return std::string();
}

int DeckLorryOf(const std::vector<DeckMember>& M, size_t I)
{
	return I < M.size() && M[I].C && M[I].C->Lorry ? Find(M, M[I].C->Lorry) : -1;
}

// ---- placing on the rails (Dead Iron placeOnRails) ----

void DeckPlace(const DeckMember& L, DeckMember& T, double Roll)
{
	const DeckSpec* D = DeckOf(L);
	CarriedState* C = T.C;
	if (!D || !C || !T.S || !T.S->Spec) return;
	const VehicleSpec& V = *T.S->Spec;
	double Lead, Trail;
	AxlesOf(V, C->Front, Lead, Trail);
	const double Wb = std::fabs(Trail - Lead);
	const double Open = L.Deck->Open;
	const double Z1 = D->FootZ() - C->S;
	const double Z2 = Z1 + Wb;
	const double H1 = D->Rail(Z1, Open), H2 = D->Rail(Z2, Open);
	// Her own axes in the lorry's frame: z from her leading axle to her trailing one (her +z is her rear).
	V3 Zc = V3(0, H2 - H1, Z2 - Z1).Normalized();
	if (!C->Front) Zc = -Zc;
	const V3 Xc(C->Front ? 1 : -1, 0, 0);
	const V3 Yc = Zc.Cross(Xc);
	const Quat Rel = FromBasis(Xc, Yc, Zc);
	// Her centre of mass, from her leading axle's place on the rails.
	const V3 Com = T.Sim->Kit().Com;
	const V3 A = (V3(0, 0, -Lead) + Com).Rotated(Rel) + V3(0, H1, Z1);
	V3 At = L.Sim->DesignToWorld(*L.S, A);
	Quat Q = Quat::Mul(L.S->Rot, Rel).Normalized();
	if (C->Settle < 1)
	{
		// Just taken: brought square from where she stood, over her first moments on the rails.
		const double u = Clamp01(C->Settle);
		const double w = u * u * (3 - 2 * u);
		Q = Slerp(C->FromRot, Q, w);
		At = C->FromPos + (At - C->FromPos) * w;
	}
	TruckState& S = *T.S;
	S.Pos = At;
	S.Rot = Q;
	// She moves as that point of the lorry does.
	const V3 r = At - L.S->Pos;
	const V3& w = L.S->AngVel;
	S.Vel = L.S->Vel + w.Cross(r);
	S.AngVel = w;
	S.Speed = 0;
	// Her wheels roll along the rails as she goes up or down them (0.8.0, the person: "wheels should be turning
	// of lifted vehicle"): her tyres on the rails, so each turns at her speed along them over its radius.
	const double R = V.Wheel.Radius > 0.05 ? V.Wheel.Radius : 0.4;
	for (WheelState& Wh : S.Wheels) Wh.Omega = Roll / R;
}

// ---- the tick ----

// The least a winch cable holding a truck on the rails is drawn with (N): taut, for how it is drawn (over 500 N).
constexpr double HeldTension = 1000.0;

std::vector<DeckEvent> DeckTick(std::vector<DeckMember>& M, RecoveryWorld* W, double Dt)
{
	std::vector<DeckEvent> Ev;
	// The ramps go down or up at their pace.
	for (size_t i = 0; i < M.size(); i++)
	{
		const DeckSpec* D = DeckOf(M[i]);
		if (!D) continue;
		DeckState& K = *M[i].Deck;
		const double Want = K.Want ? 1.0 : 0.0;
		if (K.Open == Want) continue;
		const double Rate = 1.0 / std::max(0.2, D->RampTime);
		K.Open = K.Want ? std::min(1.0, K.Open + Rate * Dt) : std::max(0.0, K.Open - Rate * Dt);
		if (K.Open == Want) Ev.push_back({EDeckEvent::RampsMoved, int(i), -1, K.Want ? "down" : "up"});
	}
	if (W)
		for (const DeckMember& L : M)
			if (DeckOf(L) && L.Slot >= 0)
				if (WinchState* w = W->Winch(L.Slot)) w->Slack = false;

	// The trucks on the rails.
	for (size_t t = 0; t < M.size(); t++)
	{
		DeckMember& T = M[t];
		if (!T.C || !T.C->Lorry) continue;
		CarriedState& C = *T.C;
		const int Li = Find(M, C.Lorry);
		const DeckSpec* D = Li >= 0 ? DeckOf(M[size_t(Li)]) : nullptr;
		if (!D)
		{
			LetGo(C);
			Ev.push_back({EDeckEvent::LetGo, Li, int(t), "her lorry is gone"});
			continue;
		}
		DeckMember& L = M[size_t(Li)];
		const double S0 = C.S;
		// Her speed along the rails this tick, + her own forward (her leading end up the rails when going up).
		auto RollOf = [&]() { return Dt > 0 && C.Settle >= 1 ? (C.S - S0) / Dt * (C.Front ? 1.0 : -1.0) : 0.0; };
		WinchState* w = HookedOn(W, L, T);
		// (Her cable holds her on the rails: taut, so drawn straight and out of the physics, never left slack in
		// beads laid through the lorry's deck. On Chaos 60 of them lay inside the Carrier as the Ranger was taken
		// and threw it 290 m, 9 Dec. The lever's branch below sets the tension it works out.)
		if (w)
		{
			w->Slack = true;
			w->Tension = std::max(w->Tension, HeldTension);
		}
		const double Lean = TruckSim::Lean(*L.S) * 180 / DeckPi;
		const double LorrySpeed = Flat(L.S->Vel);
		// Held on: straps on rated lashing points once she is home, or her own handbrake on a lorry that
		// doesn't lean too far (the chocks and straps a crew would put on her: one lever). The winch's cable,
		// still on her, holds her from rolling back along the deck, home or on the way up (0.8.0: a Scout
		// winched home, her handbrake off, fell through the deck as the Carrier drove off); it holds her
		// against a lean only on the way up, as before.
		const bool HandHolds = T.S->Handbrake && (T.S->HandPull < 0 || T.S->HandPull > 0.5) && Lean < D->HoldDeg;
		// (Strapped down over enough of her wheels to a deck's lashing rings: held whatever it leans, home or not.)
		C.Lashed = (C.Home && D->Lashed) || DeckStrappedDown(M, t) || HandHolds;
		const bool HeldAlong = C.Lashed || w;
		const bool HeldAcross = C.Lashed || (w && !C.Home);
		// (Leant so for half a second, not one tick: on Chaos the lorry's pose is her body's, and a single
		// reading, a bounce or a pose read as the physics thread wrote it, said 171 deg as she came home, 9 Dec:
		// haul:home failed as she arrived, on main as well.)
		C.LeanFor = Lean >= D->HoldDeg ? C.LeanFor + Dt : 0.0;
		if (C.Settle >= 1 && !HeldAcross && Lean >= D->HoldDeg && C.LeanFor >= 0.5)
		{
			// Leant too far: she tips off over the low side, set down clear of the deck (never on it as a free
			// truck: the deck is no ground to her wheels).
			DeckPlace(L, T);
			TipOff(L, T);
			LetGo(C);
			char Why[96];
			std::snprintf(Why, sizeof Why, "the lorry leant %.1f deg (holds to %.1f)", Lean, D->HoldDeg);
			Ev.push_back({EDeckEvent::SlidOff, Li, int(t), Why});
			continue;
		}
		// Nothing holding her and the lorry away too fast: she rolls back along the rails, to the raised ramps
		// at her tail (or down them, when they are down, and off at the foot).
		const bool RollBack = C.Settle >= 1 && !HeldAlong && !C.DrivingOff && LorrySpeed > D->Slide;
		if (RollBack && !C.RollingBack) Ev.push_back({EDeckEvent::RolledBack, Li, int(t), "the lorry went too fast"});
		C.RollingBack = RollBack;
		const bool Open = L.Deck->Open >= 1;
		// Driven off: her driver takes her back down the rails, a crawl, and she is let go at the foot.
		if (!C.Lashed && Open && C.Settle >= 1 && DrivesOff(*T.S, C.Front) && LorrySpeed <= D->Slide) C.DrivingOff = true;
		if (C.DrivingOff && (!DrivesOff(*T.S, C.Front) || C.Lashed)) C.DrivingOff = false;
		if (C.DrivingOff)
			C.S -= D->DriveOff * Dt;
		else if (RollBack)
		{
			C.S -= RollBackSpeed * Dt;
			if (L.Deck->Open < 1) C.S = std::max(C.S, std::min(S0, TailS(*D, *T.S->Spec, C.Front)));
		}
		else if (w && Open && w->Lever != 0 && C.Settle >= 1 && !C.Lashed)
		{
			const double Sp = W->DrumSpeed(L.Slot);
			const VehicleSpec& V = *T.S->Spec;
			double Lead, Trail;
			AxlesOf(V, C.Front, Lead, Trail);
			const double Wb = std::max(0.5, std::fabs(Trail - Lead));
			const double Z1 = D->FootZ() - C.S;
			const double Sin = (D->Rail(Z1, 1) - D->Rail(Z1 + Wb, 1)) / Wb;
			const double Need = MassOf(*T.S) * G * (std::max(0.0, Sin) + D->Rolling);
			if (w->Lever > 0)
			{
				const double Pull = W->DrumPull(L.Slot);
				if (Need > Pull)
				{
					// Her weight down the slope is more than the winch holds: its clutch slips, she stays.
					if (!w->Slipping) Ev.push_back({EDeckEvent::Stalled, Li, int(t), "the winch can't hold her weight up the slope"});
					w->Slipping = true;
					w->Tension = Pull;
				}
				else
				{
					w->Slipping = false;
					w->Tension = Need;
					C.S = std::min(D->End(), C.S + Sp * Dt);
				}
			}
			else
			{
				w->Slipping = false;
				w->Tension = Need;
				C.S -= Sp * Dt;
			}
		}
		const bool WasHome = C.Home;
		C.Home = C.S >= D->End() - 0.05;
		if (C.Home && !WasHome) Ev.push_back({EDeckEvent::Home, Li, int(t), ""});
		const bool GoingDown = C.DrivingOff || RollBack || (w && w->Lever < 0);
		if (C.S <= -D->Off && GoingDown)
		{
			// Paid out (or driven) clear of the foot: set down on the ground, a truck again.
			DeckPlace(L, T, RollOf());
			LetGo(C);
			if (w)
			{
				w->Slack = false;
				// (The cable taut as she is let go, stretched as it will be holding her: no jerk.)
				V3 P;
				const RecoverySpec* R = W->SpecOf(L.Slot);
				if (R && W->PointOf(w->On, P))
					w->Cable = std::max(R->Winch.MinCable, (P - W->Fairlead(L.Slot)).Length() - MassOf(*T.S) * G * 0.05 / std::max(1.0, R->Winch.Stiffness));
			}
			Ev.push_back({EDeckEvent::LetGo, Li, int(t), "set down at the foot of her ramps"});
			continue;
		}
		const double Roll = RollOf();
		if (C.Settle < 1) C.Settle = std::min(1.0, C.Settle + Dt / std::max(0.05, D->Settle));
		DeckPlace(L, T, Roll);
		if (w)
		{
			V3 P;
			if (W->PointOf(w->On, P))
			{
				w->HookPos = P;
				w->HasPos = true;
			}
		}
	}

	// Taking a truck driven up onto a bed that takes them so (`driveOn`, the car transporter's): stood still on
	// it, square, every wheel on the bed ahead of her tail, her handbrake on or her engine stopped.
	for (size_t l = 0; l < M.size(); l++)
	{
		DeckMember& L = M[l];
		const DeckSpec* D = DeckOf(L);
		if (!D || !D->DriveOn || DeckCarried(L)) continue;
		bool Busy = false;
		for (const DeckMember& O : M)
			Busy = Busy || (O.C && O.C->Lorry == L.S);
		if (Busy) continue;
		const double Open = L.Deck->Open;
		for (size_t t = 0; t < M.size(); t++)
		{
			DeckMember& T = M[t];
			if (t == l || !T.C || !T.S || !T.Sim || !T.S->Spec || DeckCarried(T) || DeckOf(T)) continue;
			const TruckState& S = *T.S;
			if (!(S.Handbrake || !S.Engine.Running)) continue;
			if (Flat(S.Vel - L.S->Vel) > D->DriveOnSpeed) continue;
			if (V3(0, 1, 0).Rotated(S.Rot).y < 0.8) continue;
			const double Along = V3(0, 0, 1).Rotated(S.Rot).Dot(V3(0, 0, 1).Rotated(L.S->Rot));
			const double Cos = std::cos(D->AlignDeg * DeckPi / 180);
			if (std::fabs(Along) < Cos) continue;
			// (Her nose toward the lorry's front: driven up forwards, her front axle leading.)
			const bool Front = Along > 0;
			double Lead, Trail;
			AxlesOf(*S.Spec, Front, Lead, Trail);
			const V3 PL = WorldToDesign(L, T.Sim->DesignToWorld(S, V3(0, 0, Lead)));
			const V3 PT = WorldToDesign(L, T.Sim->DesignToWorld(S, V3(0, 0, Trail)));
			if (std::fabs(PL.x) > D->Side || std::fabs(PT.x) > D->Side) continue;
			// Wholly on the bed: both axles between its front and its tail, her wheels on its plate.
			if (PL.z < D->BedFront() - 0.05 || PT.z > D->HingeZ - 0.05) continue;
			// (Her design frame's ground under each axle: where her tyres meet the plate, as DeckPlace stands her.)
			if (std::fabs(PL.y - D->Rail(PL.z, Open)) > 0.25 || std::fabs(PT.y - D->Rail(PT.z, Open)) > 0.25) continue;
			const std::string Why = DeckWhyNot(L, T);
			if (!Why.empty())
			{
				if (L.Deck->Said != Why) Ev.push_back({EDeckEvent::Refused, int(l), int(t), Why});
				L.Deck->Said = Why;
				continue;
			}
			CarriedState& C = *T.C;
			C = CarriedState();
			C.Lorry = L.S;
			C.S = std::min(D->End(), D->FootZ() - PL.z);
			C.Front = Front;
			C.Settle = 0;
			C.FromPos = S.Pos;
			C.FromRot = S.Rot;
			L.Deck->Said.clear();
			Ev.push_back({EDeckEvent::Taken, int(l), int(t), "driven on"});
			break;
		}
	}

	// Taking a truck at the foot of a lorry's ramps: her hook on that truck's front or rear, winding in.
	if (!W) return Ev;
	for (size_t l = 0; l < M.size(); l++)
	{
		DeckMember& L = M[l];
		const DeckSpec* D = DeckOf(L);
		if (!D || L.Deck->Open < 1 || L.Slot < 0 || DeckCarried(L)) continue;
		bool Busy = false;
		for (const DeckMember& O : M)
			Busy = Busy || (O.C && O.C->Lorry == L.S);
		if (Busy) continue;
		WinchState* w = W->Winch(L.Slot);
		if (!w || w->Lever <= 0 || w->Hook != EHook::Anchored || !w->On.IsTruck())
		{
			L.Deck->Said.clear();
			continue;
		}
		const int Ti = FindSlot(M, w->On.Truck);
		if (Ti < 0 || size_t(Ti) == l) continue;
		DeckMember& T = M[size_t(Ti)];
		if (!T.C || DeckCarried(T) || !T.S->Spec) continue;
		const int End = HookEnd(*W, T.Slot, w->On.Point);
		if (End == 0) continue;
		const bool Front = End > 0;
		double Lead, Trail;
		AxlesOf(*T.S->Spec, Front, Lead, Trail);
		const V3 P = WorldToDesign(L, T.Sim->DesignToWorld(*T.S, V3(0, 0, Lead)));
		const double S = D->FootZ() - P.z;
		if (S < -D->Catch || S > D->Catch || std::fabs(P.x) > D->Side) continue;
		// Lined up with her, the end the hook is on leading, and on her wheels.
		const double Along = V3(0, 0, 1).Rotated(T.S->Rot).Dot(V3(0, 0, 1).Rotated(L.S->Rot));
		const double Cos = std::cos(D->AlignDeg * DeckPi / 180);
		if ((Front && Along < Cos) || (!Front && Along > -Cos)) continue;
		if (V3(0, 1, 0).Rotated(T.S->Rot).y < 0.8) continue;
		const std::string Why = DeckWhyNot(L, T);
		if (!Why.empty())
		{
			if (L.Deck->Said != Why) Ev.push_back({EDeckEvent::Refused, int(l), Ti, Why});
			L.Deck->Said = Why;
			// (Her winch can drag her no further up: the cable stalls against the ramps' foot.)
			w->Slipping = true;
			continue;
		}
		CarriedState& C = *T.C;
		C = CarriedState();
		C.Lorry = L.S;
		C.S = S;
		C.Front = Front;
		C.Settle = 0;
		C.FromPos = T.S->Pos;
		C.FromRot = T.S->Rot;
		w->Slack = true;
		L.Deck->Said.clear();
		Ev.push_back({EDeckEvent::Taken, int(l), Ti, ""});
	}
	return Ev;
}

std::string DeckTakeWhy(const std::vector<DeckMember>& M, size_t Lorry, const RecoveryWorld* W)
{
	char B[200];
	if (!W || Lorry >= M.size()) return "no recovery world";
	const DeckMember& L = M[Lorry];
	const DeckSpec* D = DeckOf(L);
	if (!D) return "she has no deck";
	if (L.Deck->Open < 1) return "her ramps aren't down";
	if (L.Slot < 0) return "she has no winch slot";
	if (DeckCarried(L)) return "she is carried herself";
	for (const DeckMember& O : M)
		if (O.C && O.C->Lorry == L.S) return "she has a truck on already";
	const WinchState* w = W->Winch(L.Slot);
	if (!w) return "no winch in her slot";
	if (w->Lever <= 0) return "her winch isn't winding in";
	if (w->Hook != EHook::Anchored || !w->On.IsTruck())
	{
		std::snprintf(B, sizeof B, "her hook isn't on a truck (hook state %d)", int(w->Hook));
		return B;
	}
	const int Ti = FindSlot(M, w->On.Truck);
	if (Ti < 0 || size_t(Ti) == Lorry)
	{
		std::snprintf(B, sizeof B, "her hook is on slot %d, which is no other truck here", w->On.Truck);
		return B;
	}
	const DeckMember& T = M[size_t(Ti)];
	if (!T.C || DeckCarried(T) || !T.S->Spec) return "the hooked truck is carried already";
	const int End = HookEnd(*W, T.Slot, w->On.Point);
	if (End == 0)
	{
		std::snprintf(B, sizeof B, "her hook is on point %d, neither end's tow point", w->On.Point);
		return B;
	}
	double Lead, Trail;
	AxlesOf(*T.S->Spec, End > 0, Lead, Trail);
	const V3 P = WorldToDesign(L, T.Sim->DesignToWorld(*T.S, V3(0, 0, Lead)));
	const double S = D->FootZ() - P.z;
	if (S < -D->Catch || S > D->Catch || std::fabs(P.x) > D->Side)
	{
		std::snprintf(B, sizeof B, "her leading axle is %.2f m up from the ramps' foot (%.2f m) and %.2f m across: not within %.1f and %.1f",
			S, D->FootZ(), P.x, D->Catch, D->Side);
		return B;
	}
	const double Along = V3(0, 0, 1).Rotated(T.S->Rot).Dot(V3(0, 0, 1).Rotated(L.S->Rot));
	const double Cos = std::cos(D->AlignDeg * DeckPi / 180);
	if ((End > 0 && Along < Cos) || (End < 0 && Along > -Cos)) return "not lined up with her";
	if (V3(0, 1, 0).Rotated(T.S->Rot).y < 0.8) return "not on her wheels";
	const std::string Why = DeckWhyNot(L, T);
	return Why.empty() ? std::string("nothing: she would be taken") : Why;
}

void DeckLoads(const std::vector<DeckMember>& M, size_t I, std::vector<OutsideForce>& Out)
{
	if (I >= M.size()) return;
	const DeckMember& L = M[I];
	const DeckSpec* D = DeckOf(L);
	if (!D) return;
	for (const DeckMember& T : M)
	{
		if (!T.C || T.C->Lorry != L.S || !T.S || !T.S->Spec) continue;
		// Her weight shared between her axles by where her centre of mass lies between them; an axle
		// presses on the lorry only once it is past her ramps' hinge (on the ramps their foot is on the
		// ground: Dead Iron's "what has passed their top").
		double Lead, Trail;
		AxlesOf(*T.S->Spec, T.C->Front, Lead, Trail);
		const double Wb = std::max(0.5, std::fabs(Trail - Lead));
		const double C = T.Sim->Kit().Com.z;
		const double LeadShare = std::min(1.0, std::max(0.0, std::fabs(Trail - C) / Wb));
		const double Z1 = D->FootZ() - T.C->S, Z2 = Z1 + Wb;
		const double Weight = MassOf(*T.S) * G;
		const double Open = L.Deck->Open;
		if (Z1 <= D->HingeZ) Out.push_back({V3(0, -Weight * LeadShare, 0), L.Sim->DesignToWorld(*L.S, V3(0, D->Rail(Z1, Open), Z1))});
		if (Z2 <= D->HingeZ) Out.push_back({V3(0, -Weight * (1 - LeadShare), 0), L.Sim->DesignToWorld(*L.S, V3(0, D->Rail(Z2, Open), Z2))});
	}
}
} // namespace DeadIronSim
