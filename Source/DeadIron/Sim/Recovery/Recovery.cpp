// Dead Iron's winch (src/sim/winch.ts stepWinch, and the winch part of vehicle.ts stepTruck), towing
// (vehicle.ts towPointWorld, TruckState.pulled), the kinetic rope (rope.ts), the recovery kit
// (kit.ts) and the hook in a player's hands (simulation.ts takeHook, carryHook, attachHook,
// dropHook, reeve), at commit 64766a9. Where Dead Iron's arithmetic is written in a particular order
// it is kept here in that order, so the two agree to the last bits over a long pull.
#include "Recovery.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>

#include "Fix/MachineRules.h"
#include "Ground/DigMap.h"

namespace DeadIronSim
{
namespace RecoveryDetail
{
const double RpmPerRad = 30 / 3.14159265358979323846;
double Dist(const V3& A, const V3& B) { return Len3(A.x - B.x, A.y - B.y, A.z - B.z); }
} // namespace RecoveryDetail
using namespace RecoveryDetail;

struct RecoveryWorld::Truck
{
	TruckState* S = nullptr;
	const TruckSim* Sim = nullptr;
	const RecoverySpec* Spec = nullptr;
	WinchState W;
	// Other trucks' cables on her (Dead Iron TruckState.pulled, one a winch: by the pulling winch's slot,
	// so two winches on her both pull), and a rope's pull (snatch).
	std::map<int, OutsideForce> Pulled;
	bool HasSnatch = false;
	OutsideForce Snatch;
	// Hand winches' wires on her this tick (StepPullers).
	std::vector<OutsideForce> Hauls;
	std::unique_ptr<Winch_> Iface;
	bool WithKit = false;
	// (V5) The truck towing her now, whose engine drives a tug-driven winch (null: none).
	const TruckState* Drive = nullptr;
	// (The car transporter's hand winch) Someone at its handle this tick (RecoveryWorld::SetHand).
	bool HandOn = false;
	// (V5) Her rear winch's slot (-1: none); on that slot, her own (Main) and its numbers (Own: her
	// RecoverySpec's RearWinch as its winch, no tow points, no kit).
	int Rear = -1, Main = -1;
	std::unique_ptr<RecoverySpec> Own;
};

// ---- the planks, as the wheels need them (Dead Iron plankLines, plankTop) ----
class RecoveryWorld::Boards_ : public IBoards
{
public:
	explicit Boards_(RecoveryWorld& InW) : World(InW) {}
	struct Line
	{
		int Piece;
		double X, Z, Ux, Uz, E0, E1;
	};
	std::vector<Line> Lines;

	void Build()
	{
		Lines.clear();
		const auto& P = World.K.Plank;
		for (size_t i = 0; i < World.Kit.size(); i++)
		{
			const KitPiece& k = World.Kit[i];
			if (k.Kind != EKit::Plank || k.Place != EKitPlace::Laid || k.Health <= 0) continue;
			// (yaw 0 lies along z; positive turns it as a truck's heading turns.)
			const double Ux = -std::sin(k.Yaw);
			const double Uz = -std::cos(k.Yaw);
			const double h = P.Length / 2;
			Lines.push_back({int(i), k.X, k.Z, Ux, Uz, World.Surface(k.X - Ux * h, k.Z - Uz * h), World.Surface(k.X + Ux * h, k.Z + Uz * h)});
		}
	}
	// Is (x, z) over this plank? Its top there (straight between its ends over a hollow, on the ground where higher, pressed in by its sinkage).
	bool Top(const Line& p, double X, double Z, double& OutTop, double& OutGap) const
	{
		const auto& P = World.K.Plank;
		const double dx = X - p.X;
		const double dz = Z - p.Z;
		const double a = dx * p.Ux + dz * p.Uz;
		const double h = P.Length / 2;
		if (std::fabs(a) > h || std::fabs(dx * p.Uz - dz * p.Ux) > P.Width / 2) return false;
		const double Here = World.Surface(X, Z);
		const double LineH = p.E0 + (p.E1 - p.E0) * ((a + h) / (2 * h));
		const double Base = std::fmax(LineH, Here);
		OutGap = Base - Here;
		OutTop = Base + P.Thick - World.Kit[size_t(p.Piece)].Sink;
		return true;
	}
	bool Above(double X, double Z, double Floor, double& OutTop, double& OutGap, int& Which) const override
	{
		double Best = Floor;
		bool Found = false;
		for (const Line& p : Lines)
		{
			double T, Gp;
			if (Top(p, X, Z, T, Gp) && T > Best)
			{
				Best = T;
				OutGap = Gp;
				Which = p.Piece;
				Found = true;
			}
		}
		if (Found) OutTop = Best;
		return Found;
	}
	void Bear(int Which, double Load, double Gap) override
	{
		KitPiece& k = World.Kit[size_t(Which)];
		if (Load > k.Load)
		{
			k.Load = Load;
			k.Full = Gap > World.K.Plank.Gap;
		}
	}
	double TopSoftness() const override { return World.K.Plank.Soft; }
	double TopGrip() const override { return World.K.Plank.Mu; }

private:
	RecoveryWorld& World;
};

// ---- her winch, inside her step (Dead Iron stepTruck's winch part and stepWinch) ----
class RecoveryWorld::Winch_ : public IWinch
{
public:
	Winch_(RecoveryWorld& InW, int InSlot) : World(InW), Slot(InSlot) {}

	// (V5) Her rear winch's turn too, if she has one: both are on her crank and both pull on her.
	double EngineDrag(const TruckState& t) const override
	{
		const int R = World.Trucks[size_t(Slot)]->Rear;
		return Drag(t) + (World.Has(R) ? World.Trucks[size_t(R)]->Iface->Drag(t) : 0);
	}
	void Pull(TruckState& t, double dt, const V3& Pos, const Quat& Rot, const V3& Vel, const V3& AngVel, std::vector<OutsideForce>& Out) override
	{
		PullOwn(t, dt, Pos, Rot, Vel, AngVel, Out);
		const int R = World.Trucks[size_t(Slot)]->Rear;
		if (World.Has(R)) World.Trucks[size_t(R)]->Iface->PullOwn(t, dt, Pos, Rot, Vel, AngVel, Out);
	}

	// The torque winding takes off the crank: the cable's pull times the line speed, over the engine's speed (winchEngineDrag).
	double Drag(const TruckState& t) const
	{
		const Truck& Tk = *World.Trucks[size_t(Slot)];
		const WinchSpec& W = Tk.Spec->Winch;
		const WinchState& w = Tk.W;
		if (!W.Has || W.Electric || W.Tug || W.PonySpeed > 0 || W.Hand() || w.Lever <= 0 || !t.Engine.Running || w.Hook != EHook::Anchored) return 0;
		return (w.Tension * W.Speed * RpmPerRad) / (W.SpeedRpm * W.Efficiency);
	}

	void PullOwn(TruckState& t, double dt, const V3& Pos, const Quat& Rot, const V3& Vel, const V3& AngVel, std::vector<OutsideForce>& Out)
	{
		Truck& Tk = *World.Trucks[size_t(Slot)];
		const int Self = World.MainOf(Slot);
		const WinchSpec& W = Tk.Spec->Winch;
		if (!W.Has) return;
		WinchState& w = Tk.W;
		// Where the cable leaves her, and how fast that point is moving.
		const V3 Hp = (W.Fairlead - Tk.Sim->Kit().Com).Rotated(Rot) + Pos;
		const V3 FVel = -((Hp - Pos).Cross(AngVel)) + Vel;
		const bool WasSlipping = w.Slipping;
		// If the hook is on a truck: where on her, how fast that point moves. (Through a snatch block it may be back on her own tow hook: a double line.)
		V3 TowAt, TowVel;
		const bool Tow = w.Hook == EHook::Anchored && w.On.IsTruck() && World.TowPoint(w.On, TowAt, TowVel, w.Via >= 0 ? -1 : Self);
		V3 Force, HookForce;
		Step(t, w, W, dt, Hp, FVel, Force, Tow ? &TowAt : nullptr, Tow ? &TowVel : nullptr, HookForce);
		// An electric winch draws her battery while its drum turns (more the harder it pulls).
		if (W.Electric && w.Lever != 0 && w.Hook != EHook::Home && Speed(t, W, Tk.Drive, Tk.Main < 0, Tk.HandOn) > 0)
			t.Systems.Charge = std::fmax(0.0, t.Systems.Charge - W.Drain * dt * (0.25 + 0.75 * std::fmin(1.0, w.Tension / std::fmax(1.0, W.Pull))));
		if (Force.LengthSq() > 0) Out.push_back({Force, Hp});
		// What the hook's end pulls on: another truck (told for her own step), or this one.
		if (Tow)
		{
			if (w.On.Truck == Self)
			{
				if (w.Tension > 0) Out.push_back({HookForce, TowAt});
			}
			else if (World.Has(w.On.Truck))
			{
				Truck& O = *World.Trucks[size_t(w.On.Truck)];
				if (w.Tension > 0) O.Pulled[Slot] = {HookForce, TowAt};
				else O.Pulled.erase(Slot);
			}
		}
		if (w.Slipping && !WasSlipping) t.Events |= EvWinchSlip;
	}

public:
	// How fast the drum winds now (m/s): nothing with the engine stopped (winchSpeed).
	static double Speed(const TruckState& t, const WinchSpec& W, const TruckState* Drive, bool bFront = true, bool bHandOn = false)
	{
		// (A hand winch: turned by whoever stands at its handle, nothing else.)
		if (W.Hand()) return bHandOn ? W.HandSpeed : 0;
		// (D5: her front winch's own faults, Sim/Fix/MachineRules.h: a sheared pin or a worn PTO selector, a
		// burnt solenoid on an electric one. Her rear winch and a trailer's have their own gear.)
		if (bFront && !W.Tug && W.PonySpeed <= 0 && !DeadIronFix::Machine::WinchDriven(t, W.Electric)) return 0;
		// (A trailer's: her own small engine on the winch, else her tug's revs through the line to her.)
		if (W.PonySpeed > 0) return W.PonySpeed;
		if (W.Tug) return Drive && Drive->Engine.Running ? (W.Speed * Drive->Engine.Rpm) / W.SpeedRpm : 0;
		// (An electric one: its own motor, slowing as her battery goes flat.)
		if (W.Electric) return W.ElectricSpeed * Clamp((t.Systems.Charge - 0.05) / 0.25, 0.0, 1.0);
		return t.Engine.Running ? (W.Speed * t.Engine.Rpm) / W.SpeedRpm : 0;
	}

private:
	void Step(const TruckState& t, WinchState& w, const WinchSpec& W, double dt, const V3& FairleadAt, const V3& FairleadVel, V3& Out, const V3* TowAt, const V3* TowVel, V3& OutHook)
	{
		Out = V3();
		OutHook = V3();
		const double DeckTension = w.Tension;
		w.Tension = 0;
		w.Slipping = false;
		const bool bFront = World.Trucks[size_t(Slot)]->Main < 0;
		const double Sp = Speed(t, W, World.Trucks[size_t(Slot)]->Drive, bFront, World.Trucks[size_t(Slot)]->HandOn);
		// (D5) A worn safety clutch or a frayed cable gives at a share of her rating.
		const double Pull = W.Pull * (bFront ? DeadIronFix::Machine::WinchHold(t) : 1.0);
		if (w.Hook == EHook::Home || !w.HasPos)
		{
			w.Via = -1;
			w.Cable = W.MinCable;
			return;
		}
		if (w.Hook == EHook::Anchored)
		{
			V3 At;
			if (w.On.IsAnchor() && World.PointOf(w.On, At)) w.HookPos = At;
			else if (TowAt) w.HookPos = *TowAt;
			else
			{
				// What it was on has gone: it falls to the ground.
				w.Hook = EHook::Ground;
				w.On = HookRef();
			}
		}
		// (A hook lying loose is not held in a snatch block: the cable has run out of it.)
		if (w.Hook == EHook::Ground) w.Via = -1;
		V3 a = w.HookPos;
		// The cable's run: straight to the hook, or by way of a snatch block (fairlead - block - hook).
		// `u`: the way it leaves the fairlead; `u2`: the way it leaves the hook; `d`: its length.
		V3 u, u2;
		double d;
		if (w.Via >= 0)
		{
			const V3 b = w.ViaAt;
			u = b - FairleadAt;
			const double d1 = u.Length();
			if (d1 > 1e-6) u = u * (1 / d1);
			u2 = b - a;
			const double d2 = u2.Length();
			if (d2 > 1e-6) u2 = u2 * (1 / d2);
			d = d1 + d2;
		}
		else
		{
			u = a - FairleadAt;
			d = u.Length();
			if (d > 1e-6) u = u * (1 / d);
			u2 = -u;
		}
		if (w.Hook == EHook::Held)
		{
			// Carried: the drum runs free, the cable follows you.
			w.Cable = Clamp(d, W.MinCable, W.MaxCable);
			return;
		}
		if (w.Slack && w.Hook == EHook::Anchored)
		{
			// (Sim/Haul/Deck.h) Her hook's truck is on the rails: the deck moves her at the drum's speed, and
			// says the cable's tension (it holds her there: drawn taut, its beads out of the physics).
			w.Cable = Clamp(d, W.MinCable, W.MaxCable);
			w.Tension = DeckTension;
			return;
		}
		const double Run = Sp;
		if (w.Lever > 0) w.Cable = std::fmax(W.MinCable, w.Cable - Run * dt);
		else if (w.Lever < 0) w.Cable = std::fmin(W.MaxCable, w.Cable + Run * dt);

		if (w.Hook == EHook::Ground)
		{
			// Lying loose: a shortening cable (winding in, or the truck driving off) drags it along.
			if (d > w.Cable)
			{
				a = FairleadAt;
				a.AddScaled(u, w.Cable);
				a.y = World.G.Height(a.x, a.z) + 0.06;
				w.HookPos = a;
			}
			// Wound right in: it's home.
			if (w.Cable <= W.MinCable + 0.02 && w.Lever > 0)
			{
				w.Hook = EHook::Home;
				w.HasPos = false;
			}
			return;
		}
		// Hooked on: the cable pulls once it is taut.
		const double Stretch = d - w.Cable;
		if (Stretch <= 0) return;
		// How fast its run is growing: the hook's end moving away (an anchor stands still), and the fairlead's.
		const double Opening = -(TowVel ? TowVel->x * u2.x + TowVel->y * u2.y + TowVel->z * u2.z : 0) - FairleadVel.Dot(u);
		double Tension = std::fmax(0.0, W.Stiffness * Stretch + W.Damping * Opening);
		if (Tension > Pull)
		{
			// The safety clutch slips: cable is given back until the pull is at the limit.
			Tension = Pull;
			w.Cable = std::fmin(W.MaxCable, std::fmax(w.Cable, d - Pull / W.Stiffness));
			w.Slipping = true;
		}
		w.Tension = Tension;
		Out = u * Tension;
		OutHook = u2 * Tension;
		// The block carries both lines: their pulls added as vectors.
		if (w.Via >= 0) w.ViaLoad = std::fmax(w.ViaLoad, Tension * (u + u2).Length());
	}

	RecoveryWorld& World;
	int Slot;
};

// ---- the world ----

RecoveryWorld::RecoveryWorld(const KitTuning& InKit, const ITerrain& InGround) : K(InKit), G(InGround), BoardsImpl(new Boards_(*this)) {}
RecoveryWorld::~RecoveryWorld() = default;

bool RecoveryWorld::Has(int Slot) const { return Slot >= 0 && Slot < int(Trucks.size()) && Trucks[size_t(Slot)]; }
int RecoveryWorld::MainOf(int Slot) const
{
	if (!Has(Slot)) return -1;
	const int M = Trucks[size_t(Slot)]->Main;
	return M >= 0 ? M : Slot;
}

int RecoveryWorld::RearOf(int Slot) const
{
	const int M = MainOf(Slot);
	return M >= 0 && Has(Trucks[size_t(M)]->Rear) ? Trucks[size_t(M)]->Rear : -1;
}

void RecoveryWorld::SetDrive(int Slot, const TruckState* Tug)
{
	if (Has(Slot)) Trucks[size_t(Slot)]->Drive = Tug;
}

void RecoveryWorld::SetHand(int Slot, bool bOn)
{
	if (Has(Slot)) Trucks[size_t(Slot)]->HandOn = bOn;
}

double RecoveryWorld::DrumSpeed(int Slot) const
{
	if (!Has(Slot)) return 0;
	const Truck& T = *Trucks[size_t(Slot)];
	return T.Spec && T.Spec->Winch.Has && T.S ? Winch_::Speed(*T.S, T.Spec->Winch, T.Drive, T.Main < 0, T.HandOn) : 0;
}

double RecoveryWorld::DrumPull(int Slot) const
{
	if (!Has(Slot)) return 0;
	const Truck& T = *Trucks[size_t(Slot)];
	return T.Spec && T.Spec->Winch.Has ? T.Spec->Winch.Pull * (T.Main < 0 && T.S ? DeadIronFix::Machine::WinchHold(*T.S) : 1.0) : 0;
}

TruckState* RecoveryWorld::State(int Slot) const { return Has(Slot) ? Trucks[size_t(Slot)]->S : nullptr; }
const RecoverySpec* RecoveryWorld::SpecOf(int Slot) const { return Has(Slot) ? Trucks[size_t(Slot)]->Spec : nullptr; }
const TruckSim* RecoveryWorld::SimOf(int Slot) const { return Has(Slot) ? Trucks[size_t(Slot)]->Sim : nullptr; }
WinchState* RecoveryWorld::Winch(int Slot) { return Has(Slot) ? &Trucks[size_t(Slot)]->W : nullptr; }
const WinchState* RecoveryWorld::Winch(int Slot) const { return Has(Slot) ? &Trucks[size_t(Slot)]->W : nullptr; }

double RecoveryWorld::Surface(double X, double Z) const { return G.Height(X, Z) + (Dig ? Dig->HeightAt(X, Z) : 0); }

int RecoveryWorld::AddAnchor(const std::string& Id, bool Tree, double X, double Z)
{
	Anchor A;
	A.Id = Id;
	A.Tree = Tree;
	A.X = X;
	A.Z = Z;
	A.At = V3(X, G.Height(X, Z) + (Tree ? K.TreeHeight : K.PostHeight), Z);
	Anchors.push_back(A);
	return int(Anchors.size()) - 1;
}

int RecoveryWorld::FindAnchor(const std::string& Id) const
{
	for (size_t i = 0; i < Anchors.size(); i++)
		if (Anchors[i].Id == Id) return int(i);
	return -1;
}

int RecoveryWorld::AddTruck(TruckState* S, const TruckSim* Sim, const RecoverySpec* Spec, bool WithKit)
{
	auto T = std::make_unique<Truck>();
	T->S = S;
	T->Sim = Sim;
	T->Spec = Spec;
	T->W.Cable = Spec->Winch.MinCable;
	const int Slot = FreeSlot();
	T->Iface = std::make_unique<Winch_>(*this, Slot);
	T->WithKit = WithKit;
	Trucks[size_t(Slot)] = std::move(T);
	if (WithKit)
	{
		// Her kind's own recovery kit (Dead Iron newKit; the order of its kinds is Dead Iron's config's).
		static const char* const Kinds[] = {"plank", "shovel", "strap", "rope"};
		static const EKit Enums[] = {EKit::Plank, EKit::Shovel, EKit::Strap, EKit::Rope};
		const auto& Counts = K.KitOf(Spec->Kind);
		for (int j = 0; j < 4; j++)
		{
			const auto It = Counts.find(Kinds[j]);
			// (The game gives no planks, shovels or ropes at the start: the player buys them. KitTuning::NotGiven.)
			const int N = It == Counts.end() || !K.Given(Kinds[j]) ? 0 : It->second;
			for (int n = 1; n <= N; n++)
			{
				KitPiece P;
				P.Id = std::string(Kinds[j]) + "-" + std::to_string(n) + "@" + S->Id;
				P.Kind = Enums[j];
				P.On = Slot;
				Kit.push_back(P);
			}
		}
	}
	SyncExtraKit(Slot);
	SyncRear(Slot);
	return Slot;
}

int RecoveryWorld::FreeSlot()
{
	for (size_t i = 0; i < Trucks.size(); i++)
		if (!Trucks[i]) return int(i);
	Trucks.emplace_back();
	return int(Trucks.size()) - 1;
}

void RecoveryWorld::SyncRear(int Slot)
{
	if (!Has(Slot) || Trucks[size_t(Slot)]->Main >= 0) return;
	const bool Want = Trucks[size_t(Slot)]->Spec->HasRear;
	int R = Trucks[size_t(Slot)]->Rear;
	if (!Want)
	{
		// (The upgrade off: its hook goes with it, wherever it was.)
		if (R >= 0) RemoveTruck(R);
		return;
	}
	if (!Has(R))
	{
		R = FreeSlot();
		auto N = std::make_unique<Truck>();
		N->Main = Slot;
		N->Own = std::make_unique<RecoverySpec>();
		N->Iface = std::make_unique<Winch_>(*this, R);
		N->W.Cable = Trucks[size_t(Slot)]->Spec->RearWinch.MinCable;
		Trucks[size_t(R)] = std::move(N);
		Trucks[size_t(Slot)]->Rear = R;
	}
	const Truck& M = *Trucks[size_t(Slot)];
	Truck& T = *Trucks[size_t(R)];
	T.S = M.S;
	T.Sim = M.Sim;
	T.Own->Kind = M.Spec->Kind;
	T.Own->Winch = M.Spec->RearWinch;
	T.Spec = T.Own.get();
	T.W.Cable = Clamp(T.W.Cable, T.Own->Winch.MinCable, T.Own->Winch.MaxCable);
}

void RecoveryWorld::RemoveTruck(int Slot)
{
	if (!Has(Slot)) return;
	// (Her rear winch goes with her; a rear winch alone is only unhooked from her.)
	if (const int M = Trucks[size_t(Slot)]->Main; M >= 0)
	{
		if (Has(M)) Trucks[size_t(M)]->Rear = -1;
		Trucks[size_t(Slot)].reset();
		return;
	}
	if (const int R = Trucks[size_t(Slot)]->Rear; Has(R)) Trucks[size_t(R)].reset();
	// (A cable on her falls to the ground, a rope on her comes off: worked out as each is next stepped.)
	for (KitPiece& k : Kit)
		if (k.On == Slot)
		{
			k.On = -1;
			if (k.Place == EKitPlace::Stowed) k.Health = 0;
		}
	Trucks[size_t(Slot)].reset();
	for (auto& T : Trucks)
		if (T && T->W.Hook == EHook::Anchored && T->W.On.Truck == Slot)
		{
			T->W.Hook = EHook::Ground;
			T->W.HookPos.y = G.Height(T->W.HookPos.x, T->W.HookPos.z) + 0.06;
			T->W.On = HookRef();
			T->W.Via = -1;
		}
	for (KitPiece& k : Kit)
		if (k.Kind == EKit::Rope && (k.Ends[0].Truck == Slot || k.Ends[1].Truck == Slot))
		{
			k.Ends[0] = k.Ends[1] = HookRef();
			if (k.Place == EKitPlace::Rigged) k.Place = EKitPlace::Laid;
		}
	// (A hand winch hooked on her goes back in its owner's pack.)
	for (KitPiece& k : Kit)
		if (k.Kind == EKit::Puller && k.Place == EKitPlace::Rigged && k.Ends[0].Truck == Slot)
		{
			k.Place = EKitPlace::Stowed;
			k.Anchor = -1;
			k.Ends[0] = HookRef();
			k.Load = 0;
		}
}

void RecoveryWorld::Retarget(int Slot, const TruckSim* Sim, const RecoverySpec* Spec)
{
	if (!Has(Slot) || !Sim || !Spec) return;
	Truck& T = *Trucks[size_t(Slot)];
	T.Sim = Sim;
	T.Spec = Spec;
	T.W.Cable = Clamp(T.W.Cable, Spec->Winch.MinCable, Spec->Winch.MaxCable);
	SyncExtraKit(Slot);
	SyncRear(Slot);
}

void RecoveryWorld::SyncExtraKit(int Slot)
{
	if (!Has(Slot)) return;
	const Truck& T = *Trucks[size_t(Slot)];
	if (!T.WithKit) return;
	static const char* const Kinds[] = {"plank", "shovel", "strap", "rope"};
	static const EKit Enums[] = {EKit::Plank, EKit::Shovel, EKit::Strap, EKit::Rope};
	const auto& Counts = K.KitOf(T.Spec->Kind);
	for (int j = 0; j < 4; j++)
	{
		const auto B = Counts.find(Kinds[j]);
		const auto E = T.Spec->ExtraKit.find(Kinds[j]);
		// (Her kind's own, unless the game gives none of these at the start: KitTuning::NotGiven; what her
		// upgrades bring, the player added.)
		const int Base = B == Counts.end() || !K.Given(Kinds[j]) ? 0 : B->second;
		const int Want = Base + (E == T.Spec->ExtraKit.end() ? 0 : std::max(0, E->second));
		// Hers now (her own and extra, out or stowed, broken too: a broken one is not made good by this),
		// and the highest number given.
		const std::string Tail = "@" + T.S->Id;
		int Have = 0, Top = 0;
		for (const KitPiece& P : Kit)
			if (P.On == Slot && P.Kind == Enums[j])
			{
				Have++;
				const size_t Dash = P.Id.find('-'), At = P.Id.find('@');
				if (Dash != std::string::npos && At != std::string::npos && At > Dash) Top = std::max(Top, std::atoi(P.Id.substr(Dash + 1, At - Dash - 1).c_str()));
			}
		for (; Have < Want; Have++)
		{
			KitPiece P;
			P.Id = std::string(Kinds[j]) + "-" + std::to_string(++Top) + Tail;
			P.Kind = Enums[j];
			P.On = Slot;
			Kit.push_back(P);
		}
		// Too many: the highest-numbered stowed ones go with their mount (as a truck's do when she goes:
		// no longer hers, and no use). (Pieces keep their places in Kit: a strap's index is held by a block.)
		for (auto It = Kit.rbegin(); It != Kit.rend() && Have > Want; ++It)
			if (It->On == Slot && It->Kind == Enums[j] && It->Health > 0 && It->Place == EKitPlace::Stowed)
			{
				It->On = -1;
				It->Health = 0;
				Have--;
			}
	}
}

int RecoveryWorld::SlotOf(const TruckState* S) const
{
	for (size_t i = 0; i < Trucks.size(); i++)
		if (Trucks[i] && Trucks[i]->Main < 0 && Trucks[i]->S == S) return int(i);
	return -1;
}

HookRef RecoveryWorld::Find(const std::string& Ref) const
{
	HookRef R;
	const size_t Slash = Ref.find('/');
	if (Slash == std::string::npos)
	{
		R.Anchor = FindAnchor(Ref);
		return R;
	}
	const std::string Id = Ref.substr(0, Slash), Point = Ref.substr(Slash + 1);
	for (size_t i = 0; i < Trucks.size(); i++)
		if (Trucks[i] && Trucks[i]->Main < 0 && Trucks[i]->S->Id == Id)
		{
			const int P = Trucks[i]->Spec->Point(Point);
			if (P >= 0)
			{
				R.Truck = int(i);
				R.Point = P;
			}
		}
	return R;
}

std::string RecoveryWorld::Name(const HookRef& R) const
{
	if (R.IsAnchor() && R.Anchor < int(Anchors.size())) return Anchors[size_t(R.Anchor)].Id;
	if (R.IsTruck() && Has(R.Truck)) return Trucks[size_t(R.Truck)]->S->Id + "/" + Trucks[size_t(R.Truck)]->Spec->TowPoints[size_t(R.Point)].Name;
	return std::string();
}

bool RecoveryWorld::TowPoint(const HookRef& R, V3& At, V3& Vel, int Self) const
{
	if (!R.IsTruck() || !Has(R.Truck) || R.Truck == Self) return false;
	const Truck& b = *Trucks[size_t(R.Truck)];
	if (R.Point >= int(b.Spec->TowPoints.size())) return false;
	const TowPointSpec& P = b.Spec->TowPoints[size_t(R.Point)];
	// (A tow point on a part that has come off is gone with it: her roof's rails.)
	if (P.Name.compare(0, 4, "roof") == 0 && b.S->IsGone("roof")) return false;
	At = b.Sim->DesignToWorld(*b.S, P.At);
	// The point's velocity: her own, plus her turning about her centre of mass.
	const V3 r(At.x - b.S->Pos.x, At.y - b.S->Pos.y, At.z - b.S->Pos.z);
	const V3& w = b.S->AngVel;
	const V3& v = b.S->Vel;
	Vel = V3(v.x + w.y * r.z - w.z * r.y, v.y + w.z * r.x - w.x * r.z, v.z + w.x * r.y - w.y * r.x);
	return true;
}

bool RecoveryWorld::PointOf(const HookRef& R, V3& At) const
{
	if (R.IsAnchor())
	{
		if (R.Anchor >= int(Anchors.size())) return false;
		At = Anchors[size_t(R.Anchor)].At;
		return true;
	}
	V3 Vel;
	return TowPoint(R, At, Vel);
}

V3 RecoveryWorld::Fairlead(int Slot) const
{
	const Truck& T = *Trucks[size_t(Slot)];
	return T.Sim->DesignToWorld(*T.S, T.Spec->Winch.Fairlead);
}

V3 RecoveryWorld::HookHome(int Slot) const
{
	const Truck& T = *Trucks[size_t(Slot)];
	return T.Sim->DesignToWorld(*T.S, T.Spec->Winch.HookRest);
}

double RecoveryWorld::Run(int Slot, const V3& P) const
{
	const V3 f = Fairlead(Slot);
	const WinchState& w = Trucks[size_t(Slot)]->W;
	if (w.Via >= 0)
	{
		const V3& v = w.ViaAt;
		return Len3(v.x - f.x, v.y - f.y, v.z - f.z) + Len3(P.x - v.x, P.y - v.y, P.z - v.z);
	}
	return Len3(P.x - f.x, P.y - f.y, P.z - f.z);
}

// ---- the tick ----

void RecoveryWorld::BeginTick(double Dt, IDig* InDig)
{
	Dig = InDig;
	// The planks lying on the ground, as the wheels need them.
	BoardsImpl->Build();
	// The kinetic ropes' pulls for this tick, and the hand winches'.
	StepRopes(Dt);
	StepPullers();
	// (What each snatch block carries is reckoned afresh each tick: the most in any of the truck's small steps.)
	for (auto& T : Trucks)
		if (T && T->W.Via >= 0) T->W.ViaLoad = 0;
	// A truck is pulled only while another's hook is on her (the pull itself is set by the puller's step).
	for (size_t i = 0; i < Trucks.size(); i++)
	{
		if (!Trucks[i]) continue;
		for (auto It = Trucks[i]->Pulled.begin(); It != Trucks[i]->Pulled.end();)
		{
			const bool On = Has(It->first) && Trucks[size_t(It->first)]->W.Hook == EHook::Anchored && Trucks[size_t(It->first)]->W.On.Truck == int(i);
			It = On ? std::next(It) : Trucks[i]->Pulled.erase(It);
		}
	}
}

void RecoveryWorld::StepRopes(double Dt)
{
	const auto& R = K.Rope;
	for (auto& T : Trucks)
		if (T) T->HasSnatch = false;
	for (KitPiece& k : Kit)
	{
		if (k.Kind != EKit::Rope || k.Place != EKitPlace::Rigged) continue;
		V3 a, av, b, bv;
		if (!TowPoint(k.Ends[0], a, av) || !TowPoint(k.Ends[1], b, bv))
		{
			// (A truck has gone.)
			k.Place = EKitPlace::Stowed;
			k.Ends[0] = k.Ends[1] = HookRef();
			continue;
		}
		const double dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
		const double d = Len3(dx, dy, dz);
		const double Stretch = d - R.Length;
		if (Stretch <= 0 || d < 1e-6) continue;
		const double ux = dx / d, uy = dy / d, uz = dz / d;
		// How fast it is stretching.
		const double Opening = (bv.x - av.x) * ux + (bv.y - av.y) * uy + (bv.z - av.z) * uz;
		const double f = std::fmax(0.0, R.Stiffness * Stretch + R.Damping * Opening);
		const double Strength = R.Strength * (R.Worn + (1 - R.Worn) * k.Health);
		if (f > R.FrayFrom * Strength) k.Health = std::fmax(0.0, k.Health - R.Fray * (f / Strength) * Dt);
		if (f > Strength)
		{
			// It parts, and lies where its middle was.
			k.Health = 0;
			k.Place = EKitPlace::Laid;
			k.Ends[0] = k.Ends[1] = HookRef();
			k.X = (a.x + b.x) / 2;
			k.Z = (a.z + b.z) / 2;
			k.Yaw = std::atan2(-ux, -uz);
			Events.push_back({ERecoveryEvent::Crack, V3(k.X, (a.y + b.y) / 2, k.Z), 1});
			continue;
		}
		Truck& A = *Trucks[size_t(k.Ends[0].Truck)];
		Truck& B = *Trucks[size_t(k.Ends[1].Truck)];
		A.HasSnatch = true;
		A.Snatch = {V3(ux * f, uy * f, uz * f), a};
		B.HasSnatch = true;
		B.Snatch = {V3(-ux * f, -uy * f, -uz * f), b};
	}
}

void RecoveryWorld::BeforeStep(int Slot)
{
	if (!Has(Slot)) return;
	Truck& T = *Trucks[size_t(Slot)];
	T.S->Pulls.clear();
	for (const auto& P : T.Pulled) T.S->Pulls.push_back(P.second);
	if (T.HasSnatch) T.S->Pulls.push_back(T.Snatch);
	for (const OutsideForce& F : T.Hauls) T.S->Pulls.push_back(F);
}

IBoards* RecoveryWorld::Boards() { return BoardsImpl->Lines.empty() ? nullptr : BoardsImpl.get(); }

IWinch* RecoveryWorld::WinchOf(int Slot)
{
	if (!Has(Slot) || Trucks[size_t(Slot)]->Main >= 0) return nullptr;
	const Truck& T = *Trucks[size_t(Slot)];
	return T.Spec->Winch.Has || Has(T.Rear) ? T.Iface.get() : nullptr;
}

void RecoveryWorld::EndTick(double Dt)
{
	// The strap on a snatch block: what the two lines put on it this tick, against what it will take.
	const auto& S = K.Strap;
	for (auto& T : Trucks)
	{
		if (!T || T->W.Via < 0) continue;
		WinchState& w = T->W;
		KitPiece& k = Kit[size_t(w.Via)];
		const double Load = w.ViaLoad;
		if (k.Place != EKitPlace::Rigged)
		{
			w.Via = -1;
			continue;
		}
		const double Strength = S.Rating * (S.Worn + (1 - S.Worn) * k.Health);
		if (Load > S.FatigueFrom * Strength) k.Health = std::fmax(0.0, k.Health - S.Fray * Dt);
		if (Load > Strength)
		{
			// It parts: the block falls away, the cable runs straight (and slack) to the hook.
			k.Health = 0;
			k.Place = EKitPlace::Laid;
			k.Anchor = -1;
			k.Yaw = 0;
			w.Via = -1;
			Events.push_back({ERecoveryEvent::Crack, w.ViaAt, 1});
		}
	}
	// The planks: settling into soft ground under the wheels' loads, cracking over their strength.
	const auto& P = K.Plank;
	for (KitPiece& k : Kit)
	{
		if (k.Kind != EKit::Plank || k.Place != EKitPlace::Laid || k.Load <= 0) continue;
		const double Load = k.Load;
		const bool Spanning = k.Full;
		k.Load = 0;
		k.Full = false;
		if (k.Health <= 0) continue;
		const double Soft = G.Softness(k.X, k.Z);
		const double Settle = K.StaticSink * Soft * std::fmin(1.5, Load / 17000) * P.Spread;
		if (k.Sink < Settle) k.Sink += (Settle - k.Sink) * std::fmin(1.0, Dt / 0.5);
		k.Sink = std::fmin(P.MaxSink, k.Sink + P.Creep * Soft * Dt);
		const double Limit = Spanning ? P.BridgeLoad : P.GroundLoad;
		const double Over = Load / Limit;
		if (Over > 1) k.Health -= (Over - 1) * P.CrackRate * Dt;
		else if (Over > P.FatigueFrom) k.Health -= P.Fatigue * Dt;
		if (k.Health <= 0)
		{
			k.Health = 0;
			Events.push_back({ERecoveryEvent::Crack, V3(k.X, Surface(k.X, k.Z), k.Z), 0.6});
		}
	}
	Time += Dt;
}

// ---- hands ----

bool RecoveryWorld::TakeHook(int Slot, const std::string& Player, const V3* At)
{
	WinchState* w = Winch(Slot);
	if (!w || w->Hook == EHook::Held || !Trucks[size_t(Slot)]->Spec->Winch.Has) return false;
	if (w->Hook == EHook::Anchored) Events.push_back({ERecoveryEvent::HookOff, w->HookPos, 1});
	w->Hook = EHook::Held;
	w->Holder = Player;
	w->On = HookRef();
	w->Tension = 0;
	if (At)
	{
		w->HookPos = *At;
		w->HasPos = true;
	}
	else if (!w->HasPos)
	{
		w->HookPos = HookHome(Slot);
		w->HasPos = true;
	}
	return true;
}

bool RecoveryWorld::CarryHook(int Slot, const std::string& Player, const V3& At)
{
	WinchState* w = Winch(Slot);
	if (!w || w->Hook != EHook::Held || w->Holder != Player) return false;
	const WinchSpec& W = Trucks[size_t(Slot)]->Spec->Winch;
	const V3 f = Fairlead(Slot);
	const double d = Run(Slot, At);
	if (d > W.MaxCable + 0.5)
	{
		// Out of cable: it is pulled from your hand and drops at the cable's end (out of any block it ran through).
		w->Via = -1;
		const double k = W.MaxCable / Len3(At.x - f.x, At.y - f.y, At.z - f.z);
		const double x = f.x + (At.x - f.x) * k;
		const double z = f.z + (At.z - f.z) * k;
		w->Hook = EHook::Ground;
		w->Holder.clear();
		w->HookPos = V3(x, G.Height(x, z) + 0.06, z);
		w->Cable = W.MaxCable;
		Events.push_back({ERecoveryEvent::HookOff, w->HookPos, 0.5});
		return false;
	}
	w->HookPos = At;
	return true;
}

bool RecoveryWorld::AttachHook(int Slot, const std::string& Player, const HookRef& To)
{
	WinchState* w = Winch(Slot);
	if (!w || w->Hook != EHook::Held || w->Holder != Player || !w->HasPos) return false;
	const WinchSpec& W = Trucks[size_t(Slot)]->Spec->Winch;
	// A post or a tree, or a tow point on another truck. (Through a snatch block the hook may come
	// back to her own tow hook; and never onto the tree the block is on.)
	const bool IsAnchor = To.IsAnchor() && To.Anchor < int(Anchors.size());
	V3 p, Vel;
	if (IsAnchor) p = Anchors[size_t(To.Anchor)].At;
	else if (!TowPoint(To, p, Vel, w->Via >= 0 ? -1 : MainOf(Slot))) return false;
	if (w->Via >= 0 && IsAnchor && Kit[size_t(w->Via)].Anchor == To.Anchor) return false;
	if (Dist(p, w->HookPos) > W.HookReach + 0.6) return false;
	const double d = Run(Slot, p);
	if (d > W.MaxCable) return false;
	w->Hook = EHook::Anchored;
	w->On = To;
	w->Holder.clear();
	w->HookPos = p;
	// The cable lies as it was carried: just long enough, with a little slack.
	w->Cable = std::fmin(W.MaxCable, d + 0.15);
	Events.push_back({ERecoveryEvent::HookOn, p, 1});
	return true;
}

bool RecoveryWorld::DropHook(int Slot, const std::string& Player)
{
	WinchState* w = Winch(Slot);
	if (!w || w->Hook != EHook::Held || w->Holder != Player || !w->HasPos) return false;
	const WinchSpec& W = Trucks[size_t(Slot)]->Spec->Winch;
	w->Holder.clear();
	w->Via = -1;
	const V3 Home = HookHome(Slot);
	if (Dist(Home, w->HookPos) < W.HookReach)
	{
		// Back on its rest on the bumper.
		w->Hook = EHook::Home;
		w->HasPos = false;
		w->Cable = W.MinCable;
		Events.push_back({ERecoveryEvent::HookOn, Home, 0.5});
		return true;
	}
	w->Hook = EHook::Ground;
	w->HookPos = V3(w->HookPos.x, G.Height(w->HookPos.x, w->HookPos.z) + 0.06, w->HookPos.z);
	return true;
}

bool RecoveryWorld::HomeHook(int Slot, const std::string& Player)
{
	WinchState* w = Winch(Slot);
	if (!w || w->Hook != EHook::Held || w->Holder != Player) return false;
	const WinchSpec& W = Trucks[size_t(Slot)]->Spec->Winch;
	w->Holder.clear();
	w->Via = -1;
	w->Hook = EHook::Home;
	w->HasPos = false;
	w->Cable = W.MinCable;
	Events.push_back({ERecoveryEvent::HookOn, HookHome(Slot), 0.5});
	return true;
}

bool RecoveryWorld::Reeve(int Slot, const std::string& Player, int Strap)
{
	WinchState* w = Winch(Slot);
	V3 At;
	if (!w || w->Hook != EHook::Held || w->Holder != Player || !w->HasPos || !BlockAt(Strap, At)) return false;
	if (w->Via == Strap) w->Via = -1;
	else if (Dist(At, w->HookPos) < K.Strap.ReeveReach)
	{
		w->Via = Strap;
		w->ViaAt = At;
		w->ViaLoad = 0;
	}
	else return false;
	Events.push_back({ERecoveryEvent::HookOn, At, 0.6});
	return true;
}

bool RecoveryWorld::BlockAt(int Strap, V3& At) const
{
	if (Strap < 0 || Strap >= int(Kit.size())) return false;
	const KitPiece& k = Kit[size_t(Strap)];
	if (k.Kind != EKit::Strap || k.Place != EKitPlace::Rigged || k.Anchor < 0 || k.Anchor >= int(Anchors.size())) return false;
	At = Anchors[size_t(k.Anchor)].At;
	return true;
}

int RecoveryWorld::FindKit(const std::string& Id) const
{
	for (size_t i = 0; i < Kit.size(); i++)
		if (Kit[i].Id == Id) return int(i);
	return -1;
}

int RecoveryWorld::AdoptKit(EKit Kind, const std::string& Player, int Hand)
{
	static const char* const Names[] = {"plank", "shovel", "strap", "rope"};
	const int Ki = int(Kind);
	// (The hand winch is a player's own: SlingPuller.)
	if (Kind == EKit::Puller) return -1;
	int N = 0;
	for (const KitPiece& P : Kit)
		if (P.On < 0 && P.Kind == Kind) N++;
	KitPiece P;
	P.Id = std::string(Ki >= 0 && Ki < 4 ? Names[Ki] : "kit") + "-loose" + std::to_string(N + 1);
	while (FindKit(P.Id) >= 0) P.Id += "x";
	P.Kind = Kind;
	P.Place = EKitPlace::Laid;
	P.On = -1;
	Kit.push_back(P);
	const int i = int(Kit.size()) - 1;
	if (TakeKit(i, Player, Hand)) return i;
	Kit.pop_back();
	return -1;
}

bool RecoveryWorld::TakeKit(int Piece, const std::string& Player, int Hand, int End)
{
	if (Piece < 0 || Piece >= int(Kit.size())) return false;
	KitPiece& k = Kit[size_t(Piece)];
	if (k.Place == EKitPlace::Held || k.Kind == EKit::Puller) return false;
	// (Not the strap while a cable runs through its block.)
	if (k.Kind == EKit::Strap)
		for (auto& T : Trucks)
			if (T && T->W.Via == Piece) return false;
	// A rigged rope is taken by one end: that end comes off, the other stays on.
	if (k.Kind == EKit::Rope)
	{
		const HookRef Keep = k.Place == EKitPlace::Rigged ? k.Ends[End ? 0 : 1] : HookRef();
		k.Ends[0] = Keep;
		k.Ends[1] = HookRef();
	}
	k.Anchor = -1;
	// What that hand of hers held of the kit is put back on its truck first (or at her feet).
	for (size_t i = 0; i < Kit.size(); i++)
	{
		KitPiece& o = Kit[i];
		if (o.Place != EKitPlace::Held || o.Holder != Player || o.Hand != (Hand ? 1 : 0) || o.Kind == EKit::Puller) continue;
		if (Has(o.On)) StowKit(int(i), Player, o.On);
		else
		{
			o.Place = EKitPlace::Laid;
			o.Holder.clear();
			o.Yaw = 0;
			o.Sink = 0;
			o.Full = false;
			o.Ends[0] = o.Ends[1] = HookRef();
			o.Anchor = -1;
		}
	}
	k.Place = EKitPlace::Held;
	k.Holder = Player;
	k.Hand = Hand ? 1 : 0;
	k.Load = 0;
	return true;
}

bool RecoveryWorld::LayKit(int Piece, const std::string& Player, double X, double Z, double Yaw)
{
	if (Piece < 0 || Piece >= int(Kit.size())) return false;
	KitPiece& k = Kit[size_t(Piece)];
	if (k.Place != EKitPlace::Held || k.Holder != Player || k.Kind == EKit::Puller || !std::isfinite(X + Z + Yaw)) return false;
	k.Place = EKitPlace::Laid;
	k.Holder.clear();
	k.X = X;
	k.Z = Z;
	k.Yaw = Yaw;
	k.Sink = 0;
	k.Full = false;
	k.Ends[0] = k.Ends[1] = HookRef();
	k.Anchor = -1;
	return true;
}

bool RecoveryWorld::StowKit(int Piece, const std::string& Player, int Slot)
{
	if (Piece < 0 || Piece >= int(Kit.size()) || !Has(Slot)) return false;
	KitPiece& k = Kit[size_t(Piece)];
	if (k.Place != EKitPlace::Held || k.Holder != Player || k.Kind == EKit::Puller) return false;
	k.Place = EKitPlace::Stowed;
	k.Holder.clear();
	k.On = Slot;
	k.Sink = 0;
	k.Full = false;
	k.Ends[0] = k.Ends[1] = HookRef();
	k.Anchor = -1;
	return true;
}

bool RecoveryWorld::RigStrap(int Piece, const std::string& Player, int AnchorIndex)
{
	if (Piece < 0 || Piece >= int(Kit.size()) || AnchorIndex < 0 || AnchorIndex >= int(Anchors.size())) return false;
	KitPiece& k = Kit[size_t(Piece)];
	if (k.Kind != EKit::Strap || k.Place != EKitPlace::Held || k.Holder != Player || k.Health <= 0) return false;
	// (One strap to an anchor, and not round a tree a hand winch is slung round.)
	for (const KitPiece& o : Kit)
		if (o.Anchor == AnchorIndex && ((o.Place == EKitPlace::Rigged && o.Kind == EKit::Strap) || (o.Kind == EKit::Puller && (o.Place == EKitPlace::Rigged || o.Place == EKitPlace::Held))))
			return false;
	k.Place = EKitPlace::Rigged;
	k.Holder.clear();
	k.Anchor = AnchorIndex;
	k.X = Anchors[size_t(AnchorIndex)].X;
	k.Z = Anchors[size_t(AnchorIndex)].Z;
	return true;
}

bool RecoveryWorld::HookRope(int Piece, const std::string& Player, const HookRef& Point)
{
	if (Piece < 0 || Piece >= int(Kit.size())) return false;
	KitPiece& k = Kit[size_t(Piece)];
	if (k.Kind != EKit::Rope || k.Place != EKitPlace::Held || k.Holder != Player || k.Health <= 0) return false;
	V3 At, Vel;
	if (!TowPoint(Point, At, Vel)) return false;
	if (!k.Ends[0].IsSet())
	{
		k.Ends[0] = Point;
		return true;
	}
	V3 First;
	if (!TowPoint(k.Ends[0], First, Vel) || k.Ends[0].Truck == Point.Truck) return false;
	if (Len3(At.x - First.x, At.y - First.y, At.z - First.z) > K.Rope.Length + 0.3) return false;
	k.Ends[1] = Point;
	k.Place = EKitPlace::Rigged;
	k.Holder.clear();
	return true;
}

bool RecoveryWorld::Shovel(int Piece, const std::string& Player, double X, double Z, FDigMap* InDig)
{
	if (Piece < 0 || Piece >= int(Kit.size()) || !InDig) return false;
	KitPiece& k = Kit[size_t(Piece)];
	if (k.Kind != EKit::Shovel || k.Place != EKitPlace::Held || k.Holder != Player || !std::isfinite(X + Z)) return false;
	if (Time - k.Last < K.Shovel.Stroke) return false;
	// Empty, it takes a spadeful out of the ground; full, it throws it to land there.
	InDig->Spade(X, Z, k.Full);
	k.Full = !k.Full;
	k.Last = Time;
	Events.push_back({ERecoveryEvent::Dig, V3(X, G.Height(X, Z), Z), 1});
	return true;
}

void RecoveryWorld::LetGo(const std::string& Player)
{
	if (const int p = PullerOf(Player); p >= 0)
	{
		KitPiece& k = Kit[size_t(p)];
		k.Place = EKitPlace::Stowed;
		k.Holder.clear();
		k.Anchor = -1;
		k.Ends[0] = HookRef();
		k.Load = 0;
	}
	for (size_t i = 0; i < Trucks.size(); i++)
		if (Trucks[i] && Trucks[i]->W.Hook == EHook::Held && Trucks[i]->W.Holder == Player) DropHook(int(i), Player);
	for (size_t i = 0; i < Kit.size(); i++)
		if (Kit[i].Place == EKitPlace::Held && Kit[i].Holder == Player && Kit[i].Kind != EKit::Puller)
		{
			if (Has(Kit[i].On)) StowKit(int(i), Player, Kit[i].On);
			else
			{
				Kit[i].Place = EKitPlace::Laid;
				Kit[i].Holder.clear();
			}
		}
}

// ---- the hand winch (Dead Iron sim/handWinch.ts) ----

int RecoveryWorld::PullerOf(const std::string& Player) const { return Player.empty() ? -1 : FindKit("puller@" + Player); }

int RecoveryWorld::SlingPuller(const std::string& Player, int AnchorIndex)
{
	if (Player.empty() || AnchorIndex < 0 || AnchorIndex >= int(Anchors.size())) return -1;
	int p = PullerOf(Player);
	// (Only from the pack, or where it lies broken: not one already slung or hooked.)
	if (p >= 0 && Kit[size_t(p)].Place != EKitPlace::Stowed && Kit[size_t(p)].Place != EKitPlace::Laid) return -1;
	// One thing to an anchor: no strap round it, no other winch slung round it.
	for (size_t i = 0; i < Kit.size(); i++)
	{
		const KitPiece& o = Kit[i];
		if (int(i) == p || o.Anchor != AnchorIndex) continue;
		if ((o.Kind == EKit::Strap && o.Place == EKitPlace::Rigged) || (o.Kind == EKit::Puller && (o.Place == EKitPlace::Rigged || o.Place == EKitPlace::Held))) return -1;
	}
	if (p < 0)
	{
		KitPiece P;
		P.Id = "puller@" + Player;
		P.Kind = EKit::Puller;
		P.Place = EKitPlace::Stowed;
		Kit.push_back(P);
		p = int(Kit.size()) - 1;
	}
	KitPiece& k = Kit[size_t(p)];
	k.Place = EKitPlace::Held;
	k.Holder = Player;
	k.Anchor = AnchorIndex;
	k.Ends[0] = k.Ends[1] = HookRef();
	k.Health = 1; // (a broken pin: a spare from its handle)
	k.Load = 0;
	k.Cable = 0;
	k.X = Anchors[size_t(AnchorIndex)].X;
	k.Z = Anchors[size_t(AnchorIndex)].Z;
	return p;
}

bool RecoveryWorld::HookPuller(int Piece, const std::string& Player, const HookRef& To)
{
	if (Piece < 0 || Piece >= int(Kit.size()) || !To.IsTruck()) return false;
	KitPiece& k = Kit[size_t(Piece)];
	if (k.Kind != EKit::Puller || k.Place != EKitPlace::Held || k.Holder != Player || k.Anchor < 0 || k.Anchor >= int(Anchors.size()) || k.Health <= 0) return false;
	V3 At, Vel;
	if (!TowPoint(To, At, Vel)) return false;
	const V3& a = Anchors[size_t(k.Anchor)].At;
	const double d = Dist(At, a);
	if (d > K.Puller.Cable + 0.3) return false;
	k.Place = EKitPlace::Rigged;
	k.Holder.clear();
	k.Ends[0] = To;
	k.Cable = std::fmax(K.Puller.MinCable, d);
	k.Load = 0;
	return true;
}

bool RecoveryWorld::UnhookPuller(int Piece, const std::string& Player)
{
	if (Piece < 0 || Piece >= int(Kit.size()) || Player.empty()) return false;
	KitPiece& k = Kit[size_t(Piece)];
	if (k.Kind != EKit::Puller || k.Place != EKitPlace::Rigged) return false;
	k.Place = EKitPlace::Held;
	k.Holder = Player;
	k.Ends[0] = HookRef();
	k.Load = 0;
	return true;
}

bool RecoveryWorld::PackPuller(int Piece, const std::string& Player)
{
	if (Piece < 0 || Piece >= int(Kit.size())) return false;
	KitPiece& k = Kit[size_t(Piece)];
	if (k.Kind != EKit::Puller || k.Id != "puller@" + Player) return false;
	if (!(k.Place == EKitPlace::Laid || (k.Place == EKitPlace::Held && k.Holder == Player))) return false;
	k.Place = EKitPlace::Stowed;
	k.Holder.clear();
	k.Anchor = -1;
	k.Ends[0] = HookRef();
	k.Load = 0;
	k.Health = 1;
	return true;
}

bool RecoveryWorld::PullerEnds(int Piece, V3& A, V3& B, bool& bHooked) const
{
	bHooked = false;
	if (Piece < 0 || Piece >= int(Kit.size())) return false;
	const KitPiece& k = Kit[size_t(Piece)];
	if (k.Kind != EKit::Puller || k.Anchor < 0 || k.Anchor >= int(Anchors.size())) return false;
	A = Anchors[size_t(k.Anchor)].At;
	V3 Vel;
	bHooked = k.Place == EKitPlace::Rigged && TowPoint(k.Ends[0], B, Vel);
	return true;
}

EPullerStroke RecoveryWorld::HaulPuller(int Piece, int Dir)
{
	if (Piece < 0 || Piece >= int(Kit.size())) return EPullerStroke::None;
	KitPiece& k = Kit[size_t(Piece)];
	const auto& W = K.Puller;
	if (k.Kind != EKit::Puller || k.Place != EKitPlace::Rigged) return EPullerStroke::None;
	if (Time - k.Last < W.StrokeTime) return EPullerStroke::None;
	k.Last = Time;
	if (Dir < 0)
	{
		k.Cable = std::fmin(W.Cable, k.Cable + W.Stroke);
		k.Strokes--;
		Events.push_back({ERecoveryEvent::PullerOut, Anchors[size_t(k.Anchor)].At, 1});
		return EPullerStroke::Out;
	}
	V3 a, b;
	bool bHooked = false;
	if (!PullerEnds(Piece, a, b, bHooked) || !bHooked) return EPullerStroke::None;
	const double d = Dist(a, b);
	// A full stroke, unless it would make the wire pull past the shear pin: then the pin goes.
	const double Want = std::fmax(W.MinCable, k.Cable - W.Stroke);
	if (W.Stiffness * (d - Want) > W.Shear)
	{
		k.Place = EKitPlace::Laid;
		k.Ends[0] = HookRef();
		k.Holder.clear();
		k.Load = 0;
		k.Health = 0;
		k.X = a.x;
		k.Z = a.z;
		k.Yaw = std::atan2(b.x - a.x, b.z - a.z);
		k.Anchor = -1;
		Events.push_back({ERecoveryEvent::ShearPin, a, 1});
		return EPullerStroke::Snap;
	}
	k.Cable = Want;
	k.Strokes++;
	Events.push_back({ERecoveryEvent::PullerIn, a, std::fmin(1.0, 0.3 + k.Load / W.Rated)});
	return EPullerStroke::In;
}

void RecoveryWorld::StepPullers()
{
	const auto& W = K.Puller;
	for (auto& T : Trucks)
		if (T) T->Hauls.clear();
	for (KitPiece& k : Kit)
	{
		if (k.Kind != EKit::Puller || k.Place != EKitPlace::Rigged) continue;
		V3 b, bv;
		if (k.Anchor < 0 || k.Anchor >= int(Anchors.size()) || !TowPoint(k.Ends[0], b, bv))
		{
			// (Its tree or its truck has gone, or the part it was on: back in the pack.)
			k.Place = EKitPlace::Stowed;
			k.Anchor = -1;
			k.Ends[0] = HookRef();
			k.Holder.clear();
			k.Load = 0;
			continue;
		}
		const V3& a = Anchors[size_t(k.Anchor)].At;
		const double dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
		const double d = Len3(dx, dy, dz);
		const double Stretch = d - k.Cable;
		if (Stretch <= 0 || d < 1e-6)
		{
			k.Load = 0;
			continue;
		}
		const double ux = dx / d, uy = dy / d, uz = dz / d;
		// How fast the hook is going away from the tree.
		const double Opening = -(bv.x * ux + bv.y * uy + bv.z * uz);
		const double f = std::fmax(0.0, W.Stiffness * Stretch + W.Damping * Opening);
		if (f > W.Strength)
		{
			// The wire parts: the winch falls off its tree with the broken wire.
			k.Place = EKitPlace::Laid;
			k.Ends[0] = HookRef();
			k.Holder.clear();
			k.Load = 0;
			k.Health = 0;
			k.X = a.x;
			k.Z = a.z;
			k.Yaw = std::atan2(ux, uz);
			k.Anchor = -1;
			Events.push_back({ERecoveryEvent::Crack, a, 1});
			continue;
		}
		k.Load = f;
		Trucks[size_t(k.Ends[0].Truck)]->Hauls.push_back({V3(ux * f, uy * f, uz * f), b});
	}
}

// ---- the jobs ----

void SetUpJob(TruckState& S, const TruckSim& Sim, EJob Job, double Roll)
{
	(void)Sim;
	// The recovery jobs' trucks were working until they got where they are: cold, stopped by the
	// knob (Dead Iron newTruck and newSystems for `stuck`, `rolled`; `abandoned` has stood for years).
	S.Engine.Warm = 0;
	S.Stop = true;
	S.Systems.StopLever = 1;
	S.Handbrake = true;
	S.Gear = 0;
	switch (Job)
	{
	case EJob::Bogged:
		break;
	case EJob::OverTheEdge:
		// On her side: lying over has let air into her fuel line and some oil out of her breather.
		S.Rot = Quat::Mul(S.Rot, Quat::FromAxisAngle(V3(0, 0, 1), -Roll));
		S.Pos.y += std::fabs(std::sin(Roll)) * 0.25;
		S.Systems.OilLevel = 0.7;
		S.Systems.Primed = 0;
		break;
	case EJob::DeadOnHill:
		// Stood for years: the injection pump's stop lever rusted solid at stop, and air in the line.
		S.Systems.StopSeized = true;
		S.Systems.Primed = 0;
		break;
	}
}

double Upright(const TruckState& S) { return 1 - 2 * (S.Rot.x * S.Rot.x + S.Rot.z * S.Rot.z); }

bool Recovered(const TruckState& S, double X, double Z, double R)
{
	if (Upright(S) < 0.9 || S.Vel.Length() > 0.3) return false;
	for (const WheelState& w : S.Wheels)
		if (!w.Contact) return false;
	return Len2(S.Pos.x - X, S.Pos.z - Z) <= R;
}
} // namespace DeadIronSim
