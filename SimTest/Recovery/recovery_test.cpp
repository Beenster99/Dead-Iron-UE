// Recovery (Source/DeadIron/Sim/Recovery) against Dead Iron's own TypeScript sim.
//
// SimTest/Recovery/data/traces/*.json were recorded from Dead Iron at commit 64766a9 by
// Tools/recovery_sim/record_recovery.rec.ts, on Dead Iron's proving ground (SimTest/Vehicle/data/
// proving.*, its posts and trees in data/proving_anchors.json). Each holds the trucks as they were
// made, every control change and every hand's action (the hook taken, carried, put on; kit laid,
// rigged; a shovel stroke) at the tick it was made, and the trucks' and kit's state every few ticks.
// This test makes the same trucks on the same ground, replays the controls and actions through the
// same loop (each 60 Hz tick: the ropes, each truck's four small steps with her winch and the
// planks, then the kit) and checks they do the same, within tolerance. Then a few rules by
// themselves (the hook's reach, the cable's length, the strap's one anchor).
//
//   cmake -S SimTest -B build/simtest && cmake --build build/simtest --config Release
//   ctest --test-dir build/simtest -C Release --output-on-failure -R recovery
//   (or build/simtest/Recovery/recovery_test [trace-name] -v   for one trace, every sample's error)
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "simtest.h"
#include "dead_iron_springs.h"
#include "Ground/DigMap.h"
#include "Recovery/Recovery.h"
#include "Vehicle/GridTerrain.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"

using namespace DeadIronSim;

namespace
{
const char* const Traces[] = {"winch_post", "winch_slip", "winch_out", "tow", "right", "bogged", "block", "rope", "planks", "dead_hill"};

struct Tolerance
{
	double Pos = 1e-4, Vel = 1e-4, Rot = 1e-5, Rpm = 0.05, Load = 1, Sink = 1e-5;
	double Cable = 1e-5, Tension = 1, Hook = 1e-4, Health = 1e-6;
};

V3 Vec(const Json* J) { return J && J->IsArray() ? V3(J->At(0), J->At(1), J->At(2)) : V3(); }

struct Worst
{
	double V = 0;
	int Tick = 0;
	void Take(double E, int T)
	{
		if (E > V || std::isnan(E))
		{
			V = std::isnan(E) ? INFINITY : E;
			Tick = T;
		}
	}
};

void ApplyControl(TruckState& t, WinchState& w, const std::string& C, const Json& V)
{
	const double X = V.T == Json::Type::Bool ? (V.B ? 1 : 0) : V.N;
	const bool On = X != 0;
	if (C == "steer") t.Steer = X;
	else if (C == "throttle") t.Throttle = X;
	else if (C == "brake") t.Brake = X;
	else if (C == "handThrottle") t.HandThrottle = X;
	else if (C == "handbrake") t.Handbrake = On;
	else if (C == "gear") t.Gear = int(X);
	else if (C == "range") t.Range = int(X);
	else if (C == "fourWD") t.FourWD = On;
	else if (C == "diffLock") t.DiffLock = On;
	else if (C == "master") t.Master = On;
	else if (C == "starter") t.Starter = On;
	else if (C == "stop") t.Stop = On;
	else if (C == "winchLever") w.Lever = int(X);
	else std::printf("  (unknown control %s)\n", C.c_str());
}

const char* HookName(EHook H)
{
	switch (H)
	{
	case EHook::Home: return "home";
	case EHook::Held: return "held";
	case EHook::Ground: return "ground";
	case EHook::Anchored: return "anchored";
	}
	return "?";
}
const char* PlaceName(EKitPlace P)
{
	switch (P)
	{
	case EKitPlace::Stowed: return "stowed";
	case EKitPlace::Held: return "held";
	case EKitPlace::Laid: return "laid";
	case EKitPlace::Rigged: return "rigged";
	}
	return "?";
}

struct Kinds
{
	std::map<std::string, std::unique_ptr<VehicleSpec>> Specs;
	std::map<std::string, std::unique_ptr<TruckSim>> Sims;
	std::map<std::string, std::unique_ptr<RecoverySpec>> Rec;
	const SimWorld* World = nullptr;
	bool Load(const std::string& Kind)
	{
		if (Sims.count(Kind)) return true;
		std::string Err;
		auto S = std::make_unique<VehicleSpec>();
		auto R = std::make_unique<RecoverySpec>();
		const std::string Path = "Data/Sim/Vehicles/" + Kind + ".json";
		if (!VehicleSpec::LoadFile(Path, *S, &Err) || !RecoverySpec::LoadFile(Path, *R, &Err)) return false;
		// (Dead Iron changed gear in an instant: its traces are matched with the gear-change pause off, Docs/Clutch.md.)
		S->Gearbox.ShiftTime = 0;
		S->Engine.Turbo.DeadIronSpool = true;
		DeadIronSprings(*S);
		Sims[Kind] = std::make_unique<TruckSim>(*S, *World);
		Specs[Kind] = std::move(S);
		Rec[Kind] = std::move(R);
		return true;
	}
};

void AddAnchors(RecoveryWorld& W, const Json& Anchors)
{
	for (const Json& A : Anchors.A) W.AddAnchor(A.Str("id"), A.Str("kind") == "tree", A.Num("x"), A.Num("z"));
}

bool RunTrace(const std::string& Name, Kinds& Ks, const KitTuning& Kit, const GridTerrain& Ground, const Json& AnchorList, bool Verbose)
{
	std::string Err;
	Json Tr;
	if (!SIMTEST_CHECK(Json::ParseFile("SimTest/Recovery/data/traces/" + Name + ".json", Tr, &Err), ("trace " + Name + " loads " + Err).c_str())) return false;
	const std::string P = Name + ": ";
	RecoveryWorld World(Kit, Ground);
	AddAnchors(World, AnchorList);
	std::unique_ptr<FDigMap> Dig;
	if (Tr.Bool("dig")) Dig = std::make_unique<FDigMap>();

	// The trucks, as Dead Iron made them (her pose from the trace: one found on her side was laid there by hand).
	struct One
	{
		std::string Id;
		const TruckSim* Sim;
		TruckState S;
		int Slot;
	};
	std::vector<std::unique_ptr<One>> Ts;
	const Json& Init = *Tr.Get("initial");
	for (const Json& D : Tr.Get("trucks")->A)
	{
		const std::string Kind = D.Str("kind");
		if (!SIMTEST_CHECK(Ks.Load(Kind), (P + "kind " + Kind + " loads").c_str())) return false;
		auto O = std::make_unique<One>();
		O->Id = D.Str("id");
		O->Sim = Ks.Sims[Kind].get();
		O->S = O->Sim->NewTruck(O->Id, D.Num("x"), D.Num("z"), D.Num("yaw"), Ground);
		const Json& In = *Init.Get(O->Id);
		O->S.Pos = Vec(In.Get("pos"));
		const Json& Q = *In.Get("quat");
		O->S.Rot = Quat{Q.At(0), Q.At(1), Q.At(2), Q.At(3)};
		if (const Json* Setup = D.Get("setup"))
		{
			if (const Json* Sy = Setup->Get("systems"))
				for (const auto& KV : Sy->O)
				{
					const double V = KV.second.T == Json::Type::Bool ? (KV.second.B ? 1 : 0) : KV.second.N;
					if (KV.first == "primed") O->S.Systems.Primed = V;
					else if (KV.first == "stopSeized") O->S.Systems.StopSeized = V != 0;
				}
			if (const Json* En = Setup->Get("engine"))
				if (const Json* Wm = En->Get("warm")) O->S.Engine.Warm = Wm->N;
		}
		Ts.push_back(std::move(O));
	}
	// (Added after all are made: their states must not move in memory once the world points at them.)
	for (auto& O : Ts)
	{
		const bool Players = O->Id.rfind("truck-", 0) == 0 && O->Id.find_first_not_of("0123456789", 6) == std::string::npos;
		O->Slot = World.AddTruck(&O->S, O->Sim, Ks.Rec[O->S.Spec->Id].get(), Players);
	}
	auto Slot = [&](const std::string& Id) {
		for (auto& O : Ts)
			if (O->Id == Id) return O->Slot;
		return -1;
	};
	// Her kit as Dead Iron dealt it (the pieces this port has: no drive-up ramps yet).
	{
		int Want = 0, Have = 0;
		for (const auto& KV : Tr.Get("initialKit")->O)
		{
			if (KV.second.Str("kind") == "ramp") continue;
			Want++;
			Have += World.FindKit(KV.first) >= 0;
		}
		SIMTEST_CHECK(Want == Have && Have == int(World.Kit.size()), (P + "her kit is Dead Iron's").c_str());
	}

	const double Dt = Tr.Num("dt");
	const int Sub = int(Tr.Num("substeps", 4));
	const Json& Controls = *Tr.Get("controls");
	const Json& Actions = *Tr.Get("actions");
	const Json& Samples = *Tr.Get("samples");
	int LastTick = 0;
	for (const Json& S : Samples.A) LastTick = std::max(LastTick, int(S.Num("tick")));

	Tolerance Tol;
	Worst Pos, Vel, Rot, Rpm, Load, Sink, Cable, Tension, Hook, HookState, Health, KitSink, KitPlace;
	size_t NextC = 0, NextA = 0, NextS = 1;
	int ActionsMissed = 0;
	std::vector<Obstacle> Others;
	std::vector<std::pair<int, std::string>> Slips;
	for (int Tick = 0; Tick < LastTick; Tick++)
	{
		while (NextC < Controls.A.size() && int(Controls.A[NextC].Num("tick")) == Tick)
		{
			const Json& C = Controls.A[NextC++];
			const int S = Slot(C.Str("truck"));
			ApplyControl(*World.State(S), *World.Winch(S), C.Str("control"), *C.Get("value"));
		}
		while (NextA < Actions.A.size() && int(Actions.A[NextA].Num("tick")) == Tick)
		{
			const Json& A = Actions.A[NextA++];
			const std::string Act = A.Str("act");
			const int S = A.Get("truck") ? Slot(A.Str("truck")) : -1;
			const std::string Ref = A.Str("ref");
			const Json* Args = A.Get("args");
			const V3 At = Vec(Args);
			const std::string Pl = "p1";
			bool Done = true;
			if (Act == "hookTake") Done = World.TakeHook(S, Pl, Args ? &At : nullptr);
			else if (Act == "hookAt") World.CarryHook(S, Pl, At); // (refused when out of cable: it drops, as Dead Iron's)
			else if (Act == "hookAttach") World.AttachHook(S, Pl, World.Find(Ref)); // (may be refused, as in Dead Iron: the sample says)
			else if (Act == "hookDrop") Done = World.DropHook(S, Pl);
			else if (Act == "reeve") Done = World.Reeve(S, Pl, World.FindKit(Ref));
			else if (Act == "lay") Done = World.TakeKit(World.FindKit(Ref), Pl) && World.LayKit(World.FindKit(Ref), Pl, Args->At(0), Args->At(1), Args->At(2));
			else if (Act == "strap") Done = World.TakeKit(World.FindKit(Ref), Pl) && World.RigStrap(World.FindKit(Ref), Pl, World.FindAnchor(A.Str("anchor")));
			else if (Act == "take") Done = World.TakeKit(World.FindKit(Ref), Pl);
			else if (Act == "stow") Done = World.StowKit(World.FindKit(Ref), Pl, S);
			else if (Act == "ropeEnd")
			{
				const size_t Bar = Ref.find('|');
				Done = World.HookRope(World.FindKit(Ref.substr(0, Bar)), Pl, World.Find(Ref.substr(Bar + 1)));
			}
			else if (Act == "shovel") World.Shovel(World.FindKit(Ref), Pl, Args->At(0), Args->At(1), Dig.get());
			else
			{
				std::printf("  (unknown action %s)\n", Act.c_str());
				Done = false;
			}
			if (!Done) ActionsMissed++;
		}
		// Dead Iron Simulation.step's truck part.
		World.BeginTick(Dt, Dig.get());
		for (auto& O : Ts)
		{
			Others.clear();
			for (auto& B : Ts)
				if (B != O) B->Sim->AsPosts(B->S, Others);
			O->S.Events = 0;
			for (int k = 0; k < Sub; k++)
			{
				World.BeforeStep(O->Slot);
				O->Sim->Step(O->S, Dt / Sub, Ground, Dig.get(), Others.empty() ? nullptr : &Others, World.Boards(), World.WinchOf(O->Slot));
			}
			if (O->S.Events & EvWinchSlip) Slips.push_back({Tick, O->Id});
		}
		World.EndTick(Dt);

		if (NextS < Samples.A.size() && int(Samples.A[NextS].Num("tick")) == Tick + 1)
		{
			const Json& Sm = Samples.A[NextS++];
			const int At = Tick + 1;
			double WorstPos = 0;
			for (auto& O : Ts)
			{
				const Json& J = *Sm.Get("trucks")->Get(O->Id);
				const TruckState& t = O->S;
				const double E = (t.Pos - Vec(J.Get("pos"))).Length();
				WorstPos = std::max(WorstPos, E);
				Pos.Take(E, At);
				Vel.Take((t.Vel - Vec(J.Get("vel"))).Length(), At);
				const Json& Q = *J.Get("quat");
				Rot.Take(std::max(std::max(std::fabs(t.Rot.x - Q.At(0)), std::fabs(t.Rot.y - Q.At(1))), std::max(std::fabs(t.Rot.z - Q.At(2)), std::fabs(t.Rot.w - Q.At(3)))), At);
				Rpm.Take(std::fabs(t.Engine.Rpm - J.Num("rpm")), At);
				const Json& Ws = *J.Get("wheels");
				for (size_t i = 0; i < t.Wheels.size() && i < Ws.A.size(); i++)
				{
					Load.Take(std::fabs(t.Wheels[i].Load - Ws.A[i].Num("load")), At);
					Sink.Take(std::fabs(t.Wheels[i].Sink - Ws.A[i].Num("sink")), At);
				}
				const WinchState& w = *World.Winch(O->Slot);
				const Json& Wj = *J.Get("winch");
				Cable.Take(std::fabs(w.Cable - Wj.Num("cable")), At);
				Tension.Take(std::fabs(w.Tension - Wj.Num("tension")), At);
				HookState.Take(Wj.Str("hook") != HookName(w.Hook) || (Wj.Get("via")->IsNull() == (w.Via >= 0)) || bool(Wj.Bool("slipping")) != w.Slipping ? 1 : 0, At);
				if (const Json* Hp = Wj.Get("hookPos"))
					if (Hp->IsArray() && w.HasPos) Hook.Take((w.HookPos - Vec(Hp)).Length(), At);
			}
			for (const auto& KV : Sm.Get("kit")->O)
			{
				const int K = World.FindKit(KV.first);
				if (K < 0) continue;
				const KitPiece& k = World.Kit[size_t(K)];
				Health.Take(std::fabs(k.Health - KV.second.Num("health")), At);
				KitSink.Take(std::fabs(k.Sink - KV.second.Num("sink")), At);
				KitPlace.Take(KV.second.Str("place") != PlaceName(k.Place) ? 1 : 0, At);
			}
			if (Verbose) std::printf("    t %6.2f  worst pos err %.2e\n", At * Dt, WorstPos);
		}
	}
	std::printf("  %s (%zu trucks, %.0f s): pos %.2e m @%d, vel %.2e, rot %.2e, rpm %.2e, load %.2e, sink %.2e; cable %.2e m, tension %.2e N, hook %.2e m; kit health %.2e, sink %.2e\n", Name.c_str(), Ts.size(), LastTick * Dt,
				Pos.V, Pos.Tick, Vel.V, Rot.V, Rpm.V, Load.V, Sink.V, Cable.V, Tension.V, Hook.V, Health.V, KitSink.V);
	SIMTEST_CHECK(ActionsMissed == 0, (P + "every hand's action that was done in Dead Iron is done here").c_str());
	SIMTEST_CHECK(Pos.V <= Tol.Pos, (P + "positions follow Dead Iron's").c_str());
	SIMTEST_CHECK(Vel.V <= Tol.Vel, (P + "velocities follow").c_str());
	SIMTEST_CHECK(Rot.V <= Tol.Rot, (P + "attitudes follow").c_str());
	SIMTEST_CHECK(Rpm.V <= Tol.Rpm, (P + "engine revs follow (the winch's drag on them)").c_str());
	SIMTEST_CHECK(Load.V <= Tol.Load, (P + "wheel loads follow").c_str());
	SIMTEST_CHECK(Sink.V <= Tol.Sink, (P + "sinkage follows").c_str());
	SIMTEST_CHECK(Cable.V <= Tol.Cable, (P + "the cable paid out follows").c_str());
	SIMTEST_CHECK(Tension.V <= Tol.Tension, (P + "the cable's tension follows").c_str());
	SIMTEST_CHECK(Hook.V <= Tol.Hook, (P + "the hook is where Dead Iron's is").c_str());
	SIMTEST_CHECK(HookState.V == 0, (P + "the hook's state, its block and the clutch's slipping are Dead Iron's").c_str());
	SIMTEST_CHECK(Health.V <= Tol.Health && KitSink.V <= Tol.Sink && KitPlace.V == 0, (P + "the kit wears, settles and lies as Dead Iron's").c_str());
	// The winch's clutch slipping, heard at the same ticks (once a tick, however many of its small steps it began in).
	std::vector<std::pair<int, std::string>> Want;
	for (const Json& E : Tr.Get("events")->A)
		if (E.Str("kind") == "winchSlip" && (Want.empty() || Want.back() != std::make_pair(int(E.Num("tick")), E.Str("truck")))) Want.push_back({int(E.Num("tick")), E.Str("truck")});
	SIMTEST_CHECK(Want == Slips, (P + "the clutch slips at the same ticks").c_str());
	return true;
}

// The rules by themselves, without Dead Iron.
void Rules(Kinds& Ks, const KitTuning& Kit, const GridTerrain& Ground, const Json& AnchorList)
{
	Ks.Load("ranger");
	const TruckSim& Sim = *Ks.Sims["ranger"];
	const RecoverySpec& Rec = *Ks.Rec["ranger"];
	SIMTEST_CHECK(Rec.Winch.Has && Rec.Winch.Pull == 80000 && Rec.Point("rear") >= 0 && Rec.Point("roofLeft") >= 0, "the Ranger's winch and tow points load");
	RecoveryWorld W(Kit, Ground);
	AddAnchors(W, AnchorList);
	TruckState A = Sim.NewTruck("truck-1", 0, 70, 0, Ground);
	TruckState B = Sim.NewTruck("truck-2", 0, 58, 0, Ground);
	const int a = W.AddTruck(&A, &Sim, &Rec, true);
	const int b = W.AddTruck(&B, &Sim, &Rec, true);
	SIMTEST_CHECK(W.Kit.size() == 14, "each Ranger carries 4 planks, a shovel, a strap and a rope");
	{
		// In the game no truck starts with planks or a shovel (kit.json notGiven; the person, 2026-12-01 and 12-02: bought
		// and loaded for each job), but every truck has one tree strap and one kinetic rope free (kit.json everyTruck; the
		// person, 2026-12-16: "too much friction to keep buying them").
		KitTuning Game = Kit;
		Game.DropNotGiven = true;
		RecoveryWorld G(Game, Ground);
		TruckState C = Sim.NewTruck("truck-3", 0, 40, 0, Ground);
		G.AddTruck(&C, &Sim, &Rec, true);
		int Planks = 0, Shovels = 0, Ropes = 0, Straps = 0;
		for (const KitPiece& P : G.Kit)
			Planks += P.Kind == EKit::Plank, Shovels += P.Kind == EKit::Shovel, Ropes += P.Kind == EKit::Rope, Straps += P.Kind == EKit::Strap;
		SIMTEST_CHECK(Planks == 0 && Shovels == 0 && Ropes == 1 && Straps == 1 && G.Kit.size() == 2,
			"in the game a Ranger starts with no planks and no shovel, but one tree strap and one kinetic rope");
		// A kind whose Dead Iron loadout has none (the Scout has no strap) still gets one of each in the game.
		KitTuning None = Game;
		None.Loadout["ranger"]["strap"] = 0;
		None.Loadout["ranger"]["rope"] = 0;
		SIMTEST_CHECK(None.StartWith("ranger", "strap") == 1 && None.StartWith("ranger", "rope") == 1 && None.StartWith("ranger", "plank") == 0,
			"a kind whose own loadout has no strap or rope still starts with one of each");
	}
	// The hook: taken, too far from what it is put on, then on; never on her own tow hook.
	SIMTEST_CHECK(W.TakeHook(a, "p1"), "the hook is taken off her bumper");
	SIMTEST_CHECK(!W.TakeHook(a, "p2"), "and not by a second hand");
	SIMTEST_CHECK(!W.AttachHook(a, "p1", W.Find("truck-2/rear")), "it does not go on from 9 m away");
	V3 P, Vel;
	W.TowPoint(W.Find("truck-1/rear"), P, Vel);
	W.CarryHook(a, "p1", P);
	SIMTEST_CHECK(!W.AttachHook(a, "p1", W.Find("truck-1/rear")), "nor on her own tow hook");
	W.TowPoint(W.Find("truck-2/rear"), P, Vel);
	SIMTEST_CHECK(W.CarryHook(a, "p1", P) && W.AttachHook(a, "p1", W.Find("truck-2/rear")), "carried to the other truck's rear hook, it goes on");
	SIMTEST_CHECK(W.Winch(a)->Hook == EHook::Anchored && W.Name(W.Winch(a)->On) == "truck-2/rear", "and is on it");
	// Back on its rest (0.19.0, the person: "click spot for winch return is always hit or miss"): put down 1.5 m
	// from its rest it lies on the ground; looked at from there (the hands check you stand by it), it goes home.
	{
		SIMTEST_CHECK(W.TakeHook(a, "p1"), "taken off for the rest");
		const V3 Home = W.HookHome(a);
		W.CarryHook(a, "p1", V3(Home.x + 1.5, Home.y, Home.z));
		SIMTEST_CHECK(W.DropHook(a, "p1") && W.Winch(a)->Hook == EHook::Ground, "put down 1.5 m from its rest, it lies on the ground");
		SIMTEST_CHECK(W.TakeHook(a, "p1"), "picked up again");
		W.CarryHook(a, "p1", V3(Home.x + 1.5, Home.y, Home.z));
		SIMTEST_CHECK(!W.HomeHook(a, "p2"), "not put home by someone not holding it");
		SIMTEST_CHECK(W.HomeHook(a, "p1") && W.Winch(a)->Hook == EHook::Home && W.Winch(a)->Holder.empty(), "put back on its rest from 1.5 m, it is home");
	}
	// Carried beyond the cable's length, it is pulled from the hand.
	SIMTEST_CHECK(W.TakeHook(a, "p1"), "taken off again");
	SIMTEST_CHECK(!W.CarryHook(a, "p1", V3(0, 1, 0)) && W.Winch(a)->Hook == EHook::Ground, "walked 70 m off, the cable pulls it from your hand");
	// One strap to a tree; the strap can't be taken while the cable runs through its block.
	const int s1 = W.FindKit("strap-1@truck-1"), s2 = W.FindKit("strap-1@truck-2");
	const int tree = W.FindAnchor("tree-1");
	SIMTEST_CHECK(W.TakeKit(s1, "p1") && W.RigStrap(s1, "p1", tree), "the strap goes round a tree");
	SIMTEST_CHECK(W.TakeKit(s2, "p2") && !W.RigStrap(s2, "p2", tree), "and a second strap not round the same one");
	// Holding a second piece in the same hand puts the first back on her truck.
	const int p1 = W.FindKit("plank-1@truck-1"), p2 = W.FindKit("plank-2@truck-1");
	W.TakeKit(p1, "p3");
	W.TakeKit(p2, "p3");
	SIMTEST_CHECK(W.Kit[size_t(p1)].Place == EKitPlace::Stowed && W.Kit[size_t(p2)].Place == EKitPlace::Held, "taking a second plank puts the first back on her");
	// A truck that goes: the hook on her drops; a rope on her comes off.
	W.TakeHook(b, "p4");
	W.TowPoint(W.Find("truck-1/front"), P, Vel);
	W.CarryHook(b, "p4", P);
	SIMTEST_CHECK(W.AttachHook(b, "p4", W.Find("truck-1/front")), "truck-2's hook on truck-1's front");
	W.RemoveTruck(a);
	SIMTEST_CHECK(W.Winch(b)->Hook == EHook::Ground, "truck-1 gone, truck-2's hook falls to the ground");
	// The jobs' trucks.
	TruckState R = Sim.NewTruck("truck-rolled", 10, 70, 0, Ground);
	SetUpJob(R, Sim, EJob::OverTheEdge);
	SIMTEST_CHECK(std::fabs(Upright(R)) < 0.05 && R.Systems.Primed == 0, "the job truck over the edge lies on her side with air in her line");
	TruckState D = Sim.NewTruck("truck-lost", 10, 70, 0, Ground);
	SetUpJob(D, Sim, EJob::DeadOnHill);
	SIMTEST_CHECK(D.Systems.StopSeized && D.Stop, "the job truck dead on the hill has her stop lever seized");
}
} // namespace

// 0.7.1, "shovel doesn't dig": a shovel bought from the shop (or off a shelf, or out of a saved game) was
// never one of the trucks' kit pieces, so the host's dig found no piece and did nothing. Now it joins the
// kit in the hand that takes it (RecoveryWorld::AdoptKit), and digs and throws as a truck's own.
void LooseShovel(const KitTuning& Kit, const GridTerrain& Ground)
{
	SIMTEST_SECTION("A shovel from the shop digs (0.7.1)");
	RecoveryWorld W(Kit, Ground);
	FDigMap Dig;
	const double X = 0.0, Z = 40.0, TX = 2.0, TZ = 40.0;
	const double Before = Dig.HeightAt(X, Z), ThrowBefore = Dig.HeightAt(TX, TZ);
	SIMTEST_CHECK(W.FindKit("shovel-loose1") < 0 && W.Kit.empty(), "no truck, no kit");
	SIMTEST_CHECK(!W.Shovel(-1, "p1", X, Z, &Dig), "a shovel the kit doesn't know can't dig (the bug)");
	const int S = W.AdoptKit(EKit::Shovel, "p1");
	SIMTEST_CHECK(S >= 0 && W.Kit[size_t(S)].Place == EKitPlace::Held && W.Kit[size_t(S)].Holder == "p1" && W.Kit[size_t(S)].On < 0,
		"taken into the hand, it joins the kit, held, belonging to no truck");
	SIMTEST_CHECK(W.Shovel(S, "p1", X, Z, &Dig), "it digs");
	const double Dug = Dig.HeightAt(X, Z);
	std::printf("    the ground %.3f m before, %.3f m after a spadeful\n", Before, Dug);
	SIMTEST_CHECK(Dug < Before - 0.05, "a spadeful lowers the ground where it digs (8 cm deep in the middle)");
	SIMTEST_CHECK(W.Kit[size_t(S)].Full, "and the blade is full");
	SIMTEST_CHECK(!W.Shovel(S, "p1", TX, TZ, &Dig), "not again before its stroke is done");
	W.EndTick(Kit.Shovel.Stroke + 0.05);
	SIMTEST_CHECK(W.Shovel(S, "p1", TX, TZ, &Dig) && !W.Kit[size_t(S)].Full, "a stroke later it throws the spadeful");
	SIMTEST_CHECK(Dig.HeightAt(TX, TZ) > ThrowBefore + 0.03, "and the ground rises where it lands");
	SIMTEST_CHECK(!W.Shovel(S, "p2", X, Z, &Dig), "nobody else digs with the shovel in your hand");
	const int S2 = W.AdoptKit(EKit::Shovel, "p2");
	SIMTEST_CHECK(S2 >= 0 && S2 != S && W.Kit[size_t(S2)].Id != W.Kit[size_t(S)].Id, "a second loose shovel is a piece of its own");
}

// The hand winch (Dead Iron tests/handWinch.test.ts): slung round the yard's post (post-7, x 6, z 46), its hook on
// a truck's tow point, its lever swung. Every player carries one (Data/Kit/items.json handWinch).
struct WinchRig
{
	Kinds& Ks;
	const KitTuning& Kit;
	const GridTerrain& Ground;
	RecoveryWorld W;
	TruckState T;
	const TruckSim* Sim = nullptr;
	int Slot = -1;
	int Piece = -1;
	WinchRig(Kinds& InKs, const KitTuning& InKit, const GridTerrain& InGround, const Json& AnchorList, const std::string& Kind) : Ks(InKs), Kit(InKit), Ground(InGround), W(InKit, InGround)
	{
		AddAnchors(W, AnchorList);
		Ks.Load(Kind);
		Sim = Ks.Sims[Kind].get();
		T = Sim->NewTruck("truck-1", 15, 46, 0, Ground);
		Slot = W.AddTruck(&T, Sim, Ks.Rec[Kind].get(), false);
	}
	// At (x, z), heading yaw (rad about +y, 0 north), rolled about her own length (+90 degrees on her right side), lifted.
	void Place(double X, double Z, double Yaw, double Roll = 0, double Lift = 0)
	{
		const double cy = std::cos(Yaw / 2), sy = std::sin(Yaw / 2), cr = std::cos(-Roll / 2), sr = std::sin(-Roll / 2);
		T.Rot = Quat{-sy * sr, sy * cr, cy * sr, cy * cr};
		T.Pos = V3(X, Ground.Height(X, Z) + T.Pos.y - Ground.Height(T.Pos.x, T.Pos.z) + Lift, Z);
		T.Vel = V3();
		T.AngVel = V3();
	}
	void Run(double Secs)
	{
		const double Dt = 1.0 / 60;
		for (int i = 0, n = int(std::lround(Secs / Dt)); i < n; i++)
		{
			W.BeginTick(Dt, nullptr);
			for (int k = 0; k < 4; k++)
			{
				W.BeforeStep(Slot);
				Sim->Step(T, Dt / 4, Ground, nullptr, nullptr, W.Boards(), W.WinchOf(Slot));
			}
			W.EndTick(Dt);
		}
	}
	bool Rig(const std::string& Point)
	{
		Piece = W.SlingPuller("p1", W.FindAnchor("post-7"));
		return Piece >= 0 && W.HookPuller(Piece, "p1", W.Find("truck-1/" + Point));
	}
	const KitPiece& K() const { return W.Kit[size_t(Piece)]; }
	// n swings of the lever (Dir 1 in, -1 out), one every Gap s; the most the wire pulled meanwhile.
	double Swing(int N, int Dir = 1, double Gap = 0.4)
	{
		double Most = 0;
		for (int i = 0; i < N; i++)
		{
			W.HaulPuller(Piece, Dir);
			Run(Gap);
			if (Piece >= 0) Most = std::max(Most, K().Load);
		}
		return Most;
	}
	int WheelsDown() const
	{
		int n = 0;
		for (const auto& Wh : T.Wheels) n += Wh.Contact ? 1 : 0;
		return n;
	}
};

void HandWinch(Kinds& Ks, const KitTuning& Kit, const GridTerrain& Ground, const Json& AnchorList)
{
	SIMTEST_SECTION("The hand winch (Dead Iron sim/handWinch.ts)");
	const auto& P = Kit.Puller;
	SIMTEST_CHECK(P.Rated == 32000 && P.Shear == 40000 && P.Cable == 20, "its numbers load: rated 3.2 t, its pin at 40 kN, 20 m of wire");
	{
		// On her right side, nose north, her belly toward the post 9 m west; slung round it and hooked on her uppermost rail.
		WinchRig R(Ks, Kit, Ground, AnchorList, "scout");
		R.Place(15, 46, 0, 3.14159265358979 / 2, 0.4);
		R.Run(4);
		SIMTEST_CHECK(R.Rig("left"), "a Scout on her side: slung round the post, its hook on her rail");
		SIMTEST_CHECK(R.K().Place == EKitPlace::Rigged && R.W.Name(R.K().Ends[0]) == "truck-1/left" && R.K().Cable > 7 && R.K().Cable < P.Cable, "rigged, the wire out to her");
		R.Run(0.1);
		SIMTEST_CHECK(R.K().Load < 2000, "hand-tight: no pull yet to speak of");
		SIMTEST_CHECK(std::fabs(Upright(R.T)) < 0.3, "she lies on her side");
		const double Most = R.Swing(140);
		R.Run(4);
		SIMTEST_CHECK(Upright(R.T) > 0.95 && R.WheelsDown() == 4, "swing by swing it rights her, back on her four wheels");
		SIMTEST_CHECK(Most < P.Rated * 1.4, "a person on the lever never made it pull much past its rating");
	}
	{
		// 3.2 t (the person's choice, 2026-12-16; Dead Iron's 1.6 t snapped its pin on a Ranger): a Ranger too.
		WinchRig R(Ks, Kit, Ground, AnchorList, "ranger");
		R.Place(15, 46, 0, 3.14159265358979 / 2, 0.4);
		R.Run(4);
		SIMTEST_CHECK(R.Rig("left"), "it hooks on a Ranger too");
		// Swing until she is nearly up, as a player would stop once she rolls (pulling on against her handbrake after
		// would break the pin).
		double Most = 0;
		for (int i = 0; i < 200 && Upright(R.T) < 0.9 && R.K().Health > 0; i++) Most = std::max(Most, R.Swing(1));
		R.Run(4);
		SIMTEST_CHECK(Upright(R.T) > 0.95 && R.WheelsDown() == 4 && R.K().Health > 0, "and rights her, its pin whole");
		SIMTEST_CHECK(Most < P.Shear, "within its pin");
	}
	{
		WinchRig R(Ks, Kit, Ground, AnchorList, "drover");
		R.Place(15, 46, 0, 3.14159265358979 / 2, 0.4);
		R.Run(4);
		SIMTEST_CHECK(R.Rig("left"), "it hooks on a Drover on her side");
		const double X0 = R.T.Pos.x;
		const double Most = R.Swing(160);
		SIMTEST_CHECK(X0 - R.T.Pos.x < 2, "but doesn't drag her along the ground");
		R.Run(2);
		SIMTEST_CHECK(std::fabs(Upright(R.T)) < 0.35, "nor right her: she stays on her side");
		SIMTEST_CHECK(R.K().Health == 0 && R.K().Place == EKitPlace::Laid, "its shear pin broke: the winch lies by its post, out of action");
		SIMTEST_CHECK(Most > P.Rated * 0.8 && Most < P.Shear * 1.4, "it went at its rating");
		bool bSnapped = false;
		for (const RecoveryEvent& E : R.W.Events) bSnapped = bSnapped || E.Kind == ERecoveryEvent::ShearPin;
		SIMTEST_CHECK(bSnapped, "with the pin's snap to hear");
		SIMTEST_CHECK(R.T.Pulls.empty(), "and no pull left on her");
		SIMTEST_CHECK(!R.W.PackPuller(R.Piece, "p2"), "nobody else picks up your winch");
		SIMTEST_CHECK(R.W.PackPuller(R.Piece, "p1") && R.K().Place == EKitPlace::Stowed && R.K().Health == 1, "picked up, a spare pin from its handle: back in the pack, mended");
	}
	{
		// A big truck on her wheels, handbrake off: a light pull moves her, within its pin.
		WinchRig R(Ks, Kit, Ground, AnchorList, "drover");
		R.Place(15, 46, -3.14159265358979 / 2);
		R.T.Handbrake = false;
		R.Run(2);
		const double X0 = R.T.Pos.x;
		SIMTEST_CHECK(R.Rig("front"), "on a Drover's front tow point");
		R.Swing(60);
		SIMTEST_CHECK(R.K().Health > 0, "its pin holds");
		SIMTEST_CHECK(X0 - R.T.Pos.x > 1, "and she rolls toward the post");
	}
	{
		WinchRig R(Ks, Kit, Ground, AnchorList, "ranger");
		R.Place(15, 46, 0, 3.14159265358979 / 2, 0.4);
		R.Run(4);
		R.Rig("left");
		for (int i = 0; i < 120 && R.K().Load < 6000; i++) R.Swing(1);
		SIMTEST_CHECK(R.T.Pulls.size() == 1, "the wire pulls on her");
		R.Swing(40, -1);
		SIMTEST_CHECK(R.K().Load < 200, "the other lever lets it out");
		SIMTEST_CHECK(R.W.UnhookPuller(R.Piece, "p1") && R.K().Place == EKitPlace::Held && R.K().Anchor == R.W.FindAnchor("post-7"), "its hook taken off, still slung round the post");
		R.Run(0.1);
		SIMTEST_CHECK(R.T.Pulls.empty(), "and no pull on her");
		SIMTEST_CHECK(R.W.PackPuller(R.Piece, "p1") && R.K().Anchor < 0 && R.K().Place == EKitPlace::Stowed, "unslung, back in the pack");
	}
	{
		WinchRig R(Ks, Kit, Ground, AnchorList, "scout");
		R.Place(6 + P.Cable + 6, 46, 0);
		R.Run(1);
		const int Post = R.W.FindAnchor("post-7");
		R.Piece = R.W.SlingPuller("p1", Post);
		SIMTEST_CHECK(R.Piece >= 0 && !R.W.HookPuller(R.Piece, "p1", R.W.Find("truck-1/front")), "it won't hook on beyond its wire");
		SIMTEST_CHECK(R.W.SlingPuller("p2", Post) < 0, "nor a second winch round a post already taken");
		SIMTEST_CHECK(R.W.SlingPuller("p1", R.W.FindAnchor("post-5")) < 0, "nor one already slung round another");
		R.W.LetGo("p1");
		SIMTEST_CHECK(R.K().Place == EKitPlace::Stowed && R.W.SlingPuller("p2", Post) >= 0, "its owner gone, it goes home with them, and the post is free");
		SIMTEST_CHECK(R.W.AdoptKit(EKit::Puller, "p3") < 0 && !R.W.TakeKit(R.W.PullerOf("p2"), "p3"), "nobody takes another's winch as kit");
	}
}

int main(int argc, char** argv)
{
	std::string Only;
	bool Verbose = false;
	for (int i = 1; i < argc; i++)
	{
		if (!std::strcmp(argv[i], "-v")) Verbose = true;
		else Only = argv[i];
	}
	std::string Err;
	SimWorld World;
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), ("the world's numbers load " + Err).c_str());
	// (Dead Iron's traces: its ground always gave, firm or soft; the game's give, MudContact::Give, is SimTest/Coast's.)
	World.Mud.GiveFrom = World.Mud.GiveFull = 0;
	KitTuning Kit;
	SIMTEST_CHECK(KitTuning::LoadFile("Data/Sim/Recovery/kit.json", Kit, &Err), ("the kit's numbers load " + Err).c_str());
	GridTerrain Ground;
	SIMTEST_CHECK(Ground.Load("SimTest/Vehicle/data/proving", &Err), ("the proving ground loads " + Err).c_str());
	Json Anchors;
	SIMTEST_CHECK(Json::ParseFile("SimTest/Recovery/data/proving_anchors.json", Anchors, &Err), ("its posts and trees load " + Err).c_str());
	Kinds Ks;
	Ks.World = &World;
	for (const char* T : Traces)
		if (Only.empty() || Only == T) RunTrace(T, Ks, Kit, Ground, Anchors, Verbose);
	if (Only.empty()) Rules(Ks, Kit, Ground, Anchors);
	if (Only.empty()) LooseShovel(Kit, Ground);
	if (Only.empty()) HandWinch(Ks, Kit, Ground, Anchors);
	return SimTest::Finish("recovery_test");
}
