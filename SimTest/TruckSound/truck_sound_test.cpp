// A truck's own sounds (Sim/TruckSound, Docs/Sound.md "Every sound of Dead Iron"). Dead Iron UE's trucks had only the
// recorded engine loops, the starter and a few clunks: these keep Dead Iron's computed pipes, the smaller noises of
// her engine bay, the hand tools' computed sounds and the ground, springs and body under her sounding when the model
// says they should, quiet when it says not, finite, and cheap enough to run for every truck in earshot.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "TruckSound/Ground.h"
#include "TruckSound/Layers.h"
#include "TruckSound/Pieces.h"
#include "TruckSound/Pipes.h"
#include "TruckSound/Reach.h"
#include "simtest.h"

using namespace DeadIronSim;

namespace
{
const int Rate = 48000;

double Rms(const std::vector<float>& S, size_t From = 0)
{
	double Sum = 0;
	for (size_t i = From; i < S.size(); ++i) Sum += double(S[i]) * S[i];
	return S.size() > From ? std::sqrt(Sum / double(S.size() - From)) : 0.0;
}
double Peak(const std::vector<float>& S, size_t From = 0)
{
	double P = 0;
	for (size_t i = From; i < S.size(); ++i) P = std::max(P, std::fabs(double(S[i])));
	return P;
}
bool Finite(const std::vector<float>& S)
{
	for (float V : S)
		if (!std::isfinite(V)) return false;
	return true;
}
// Crossings a second (how bright).
double Brightness(const std::vector<float>& S)
{
	size_t X = 0;
	for (size_t i = 1; i < S.size(); ++i)
		if ((S[i] >= 0) != (S[i - 1] >= 0)) ++X;
	return S.size() > 1 ? X * double(Rate) / double(S.size()) : 0;
}

std::vector<float> Pipes(double Rpm, double Load, double Fire, double Seconds = 2.0, const std::string& Kind = "ranger", int Cyl = 6)
{
	FPipesVoice V(Rate, Cyl, 2700, PipesSize(Kind), ExhaustVoice(Kind));
	V.Set(Rpm, Load, 0, Fire);
	std::vector<float> S(size_t(Seconds * Rate));
	for (size_t f = 0; f < S.size(); f += 480) V.Render(S.data() + f, int(std::min<size_t>(480, S.size() - f)));
	return S;
}

std::vector<float> Layers(const FLayerFeed& F, double Seconds, FTruckLayers* Into = nullptr)
{
	FTruckLayers Own(Rate);
	FTruckLayers& V = Into ? *Into : Own;
	std::vector<float> S(size_t(Seconds * Rate), 0.f);
	for (size_t f = 0; f < S.size(); f += 800)
	{
		V.Set(F, 800.0 / Rate);
		V.Render(S.data() + f, int(std::min<size_t>(800, S.size() - f)));
	}
	return S;
}

// Her on the ground, a feel held steady, through the voice.
void Ground(FGroundVoice& V, const FFeel& F, double Seconds, std::vector<float>& Air, std::vector<float>& Str)
{
	Air.assign(size_t(Seconds * Rate), 0.f);
	Str.assign(Air.size(), 0.f);
	for (size_t f = 0; f < Air.size(); f += 800)
	{
		V.Set(F);
		V.Render(Air.data() + f, Str.data() + f, int(std::min<size_t>(800, Air.size() - f)));
	}
}

// How spiky (peak over rms in short windows, the median): a hiss is about 3, clicks far more (Dead Iron's ground.test).
double Spikiness(const std::vector<float>& S)
{
	std::vector<double> C;
	const size_t W = 2400;
	for (size_t i = 0; i + W <= S.size(); i += W)
	{
		double Sum = 0, P = 0;
		for (size_t j = i; j < i + W; j++)
		{
			Sum += double(S[j]) * S[j];
			P = std::max(P, std::fabs(double(S[j])));
		}
		const double R = std::sqrt(Sum / W);
		if (R > 1e-6) C.push_back(P / R);
	}
	if (C.empty()) return 0;
	std::sort(C.begin(), C.end());
	return C[C.size() / 2];
}

FChassisIn Standing(int Wheels = 4)
{
	FChassisIn T;
	T.MinLength = 0.2;
	T.MaxLength = 0.5;
	for (int i = 0; i < Wheels; i++) T.Wheels.push_back({0.35, 17000, 0, 0.1, true});
	return T;
}
// A layer's power alone: with Set's feed against Base's (the rest of her as it is), 3 s after a second's settling.
double LayerPower(const FRecordedLayers* R, void (*Base)(FLayerFeed&), void (*Set)(FLayerFeed&))
{
	auto Run = [R](void (*Fn)(FLayerFeed&)) {
		FTruckLayers L(48000.0, 77u);
		L.SetRecorded(R);
		FLayerFeed F;
		F.ShaftPerMetre = 1.9;
		Fn(F);
		std::vector<float> B(480);
		double P = 0;
		long n = 0;
		for (int k = 0; k < 400; k++)
		{
			L.Set(F, 0.01);
			std::fill(B.begin(), B.end(), 0.f);
			L.Render(B.data(), 480);
			if (k >= 100)
				for (float v : B) P += double(v) * v, n++;
		}
		return P / double(n);
	};
	return Run(Set) - Run(Base);
}

// A one-off's whole energy (computed with R null, else its recorded takes), averaged over a few plays.
double ShotEnergy(const FRecordedLayers* R, EShot Kind)
{
	double E = 0;
	for (int t = 0; t < 12; t++)
	{
		FTruckLayers L(48000.0, 31u + 7u * unsigned(t));
		L.SetRecorded(R);
		L.Set(FLayerFeed(), 0.01);
		L.Shot(Kind, 1.0);
		std::vector<float> B(48000 * 2, 0.f);
		L.Render(B.data(), int(B.size()));
		for (float v : B) E += double(v) * v;
	}
	return E / 12;
}
} // namespace

int main()
{
	SIMTEST_SECTION("Her pipes (pipesProcessor.js)");
	{
		const auto Off = Pipes(0, 0, 0, 0.5);
		SIMTEST_CHECK(Peak(Off) == 0, "stopped, the pipes are silent");
		const auto Idle = Pipes(600, 0.1, 1);
		const auto Hard = Pipes(1900, 1, 1);
		const auto Crank = Pipes(200, 0, 0);
		std::printf("       idle rms %.4f, working hard %.4f, cranked %.4f\n", Rms(Idle, 4800), Rms(Hard, 4800), Rms(Crank, 4800));
		SIMTEST_CHECK(Finite(Idle) && Finite(Hard) && Finite(Crank), "every sample finite");
		SIMTEST_CHECK(Rms(Idle, 4800) > 0.01, "she is heard ticking over");
		SIMTEST_CHECK(Rms(Hard, 4800) > 1.4 * Rms(Idle, 4800), "working hard she is louder than at idle");
		SIMTEST_CHECK(Brightness(Hard) > Brightness(Idle), "and brighter (the silencer opens with load)");
		SIMTEST_CHECK(Rms(Crank, 4800) > 0.001 && Rms(Crank, 4800) < Rms(Idle, 4800), "cranked, only compression chuffs through, quieter");
		SIMTEST_CHECK(Peak(Hard) <= 0.73, "never past her soft clip");
		bool bAll = true;
		// (Every kind with an engine, Data/Vehicles/kinds.json, and the box trailer as the trailers' stand-in.)
		std::vector<std::string> Voiced = SimTest::KindsOf({"truck", "tracked", "swimmer"});
		Voiced.push_back("boxtrailer");
		for (const std::string& KS : Voiced)
		{
			const char* K = KS.c_str();
			const FExhaustVoice X = ExhaustVoice(K);
			bAll = bAll && X.Pipe > 0.3 && X.Pipe < 4 && X.Manifold > 0.1 && X.Reflect > 0 && X.Damp < 0.8 && X.Muffle > 0;
			bAll = bAll && Rms(Pipes(800, 0.3, 1, 0.5, K, std::string(K) == "scout" ? 4 : 6), 2400) > 0.005;
		}
		SIMTEST_CHECK(bAll, "every kind's own exhaust is a voice that sounds");
		SIMTEST_NEAR(ExhaustVoice("ranger").Pipe, 1.87, 1e-9, "the Ranger's stack rings at Dead Iron's 1.87 m");
	}

	SIMTEST_SECTION("Her engine bay's noises (truckAudio.ts update)");
	{
		FLayerFeed Still;
		const auto Quiet = Layers(Still, 0.5);
		SIMTEST_CHECK(Peak(Quiet) < 1e-6, "a cold truck standing dead makes none of them");

		FLayerFeed Drive;
		Drive.bRunning = true;
		Drive.Rpm = 1600;
		Drive.Speed = 12;
		Drive.Torque = 500;
		Drive.ShaftPerMetre = 8.87 / (2 * 3.14159 * 0.61);
		const auto Whine = Layers(Drive, 1.0);
		Drive.Speed = 1;
		const auto Slow = Layers(Drive, 1.0);
		SIMTEST_CHECK(Rms(Whine, 24000) > 1e-3 && Rms(Whine, 24000) > 1.5 * Rms(Slow, 24000), "her gears whine with road speed");

		// (Docs/RunningGear.md) Her running gear's faults: extra layers that add nothing on a sound truck.
		{
			const auto Sound = Layers(Drive, 1.0);
			FLayerFeed Zeros = Drive;
			Zeros.FaultRumble = Zeros.FaultGearWhine = Zeros.FaultAxleWhine = Zeros.FaultRelease = Zeros.FaultGrind = 0;
			const auto Same = Layers(Zeros, 1.0);
			bool bSame = Same.size() == Sound.size();
			for (size_t k = 0; bSame && k < Same.size(); k++) bSame = Same[k] == Sound[k];
			SIMTEST_CHECK(bSame, "running gear faults: a sound truck sounds exactly as she did");
			const char* Names[] = {"a worn wheel bearing rumbles", "a dry gearbox whines", "a dry axle whines", "a worn release bearing squeals", "worn shoes grind"};
			for (int f = 0; f < 5; f++)
			{
				FLayerFeed Bad = Drive;
				double* V[] = {&Bad.FaultRumble, &Bad.FaultGearWhine, &Bad.FaultAxleWhine, &Bad.FaultRelease, &Bad.FaultGrind};
				*V[f] = 1;
				const auto Heard = Layers(Bad, 1.0);
				double Diff = 0;
				for (size_t k = 24000; k < Heard.size() && k < Sound.size(); k++) Diff += (Heard[k] - Sound[k]) * (Heard[k] - Sound[k]);
				SIMTEST_CHECK(std::sqrt(Diff / 24000.0) > 3e-3, (std::string("running gear faults: ") + Names[f] + " over her own noises").c_str());
			}
		}

		FLayerFeed Hot = Drive;
		Hot.Speed = 0;
		Hot.Temp = 104;
		SIMTEST_CHECK(Rms(Layers(Hot, 1.0), 24000) > 0.01, "running hot, her fan roars");

		FLayerFeed Idle;
		Idle.bRunning = true;
		Idle.Rpm = 560;
		Idle.Rough = 0.6;
		Idle.Fuel = 0.1;
		SIMTEST_CHECK(Rms(Layers(Idle, 1.0), 24000) > 1e-3, "a lumpy idle rattles her tin and glass");

		// The brakes: worst at walking pace, gone by 7 m/s, nothing from a locked wheel.
		const double R = 0.61;
		auto Sq = [R](double V) { return BrakeSqueal({{0.5, V / R}, {0.5, V / R}, {0, V / R}, {0, V / R}}, R).Level; };
		SIMTEST_CHECK(Sq(1.4) > 0.6 && Sq(0) == 0 && Sq(8) == 0 && Sq(0.6) > 0 && Sq(0.6) < Sq(1.4), "the drums squeal as she draws up, worst at a walk");
		FLayerFeed Stop;
		Stop.Squeal = BrakeSqueal({{0.5, 1.4 / R}}, R);
		SIMTEST_CHECK(Rms(Layers(Stop, 1.0), 24000) > 5e-3, "and the squeal is heard");

		// The horn: only with the master on, weaker and flatter on flat batteries.
		SIMTEST_CHECK(HornShare(true, false, 24, 25) == 0 && HornShare(false, true, 24, 25) == 0, "no horn without the master switch or the button");
		SIMTEST_CHECK(HornShare(true, true, 25, 25) == 1 && HornShare(true, true, 13, 25) == 0 && HornShare(true, true, 20, 25) > 0, "the horn as loud as her batteries let it");
		FLayerFeed Horn;
		Horn.Horn = 1;
		const auto H = Layers(Horn, 1.0);
		Horn.Horn = 0.3;
		const auto Hw = Layers(Horn, 1.0);
		SIMTEST_CHECK(Rms(H, 24000) > 0.03 && Rms(H, 24000) > Rms(Hw, 24000), "the horn blares, less on weak batteries");

		FLayerFeed Fuel;
		Fuel.bBowl = true;
		SIMTEST_CHECK(Rms(Layers(Fuel, 1.0), 24000) > 1e-3, "the bowl's drain trickles");
		Fuel = FLayerFeed();
		Fuel.bCracked = true;
		Fuel.Rpm = 200;
		SIMTEST_CHECK(Rms(Layers(Fuel, 1.0), 24000) > 1e-3, "cracked injectors spurt as she turns");
		Fuel = FLayerFeed();
		Fuel.bOilRun = true;
		Fuel.OilLevel = 0.8;
		SIMTEST_CHECK(Rms(Layers(Fuel, 1.0), 24000) > 1e-3, "her old oil gurgles out");

		FTruckLayers Ticks(Rate);
		FLayerFeed Cooling;
		Cooling.Temp = 95;
		int Heard = 0;
		std::vector<float> Buf(800);
		for (int f = 0; f < 60 * 6; f++)
		{
			Ticks.Set(Cooling, 1.0 / 60);
			std::fill(Buf.begin(), Buf.end(), 0.f);
			Ticks.Render(Buf.data(), 800);
			Heard += Peak(Buf) > 1e-3 ? 1 : 0;
		}
		SIMTEST_CHECK(Heard > 3, "stopped and hot, her iron ticks as it cools");
	}

	SIMTEST_SECTION("One-off shots (truckAudio.ts play, toolSound)");
	{
		const EShot All[] = {EShot::Click, EShot::Clunk, EShot::Lever, EShot::Stall, EShot::WinchSlip, EShot::Crunch, EShot::Hook, EShot::Crack, EShot::Dig, EShot::Tick,
			EShot::Ratchet, EShot::Clink, EShot::Squeal, EShot::Tink, EShot::Squirt, EShot::Wheeze, EShot::Probe, EShot::Scrub, EShot::Spray, EShot::Prime,
			EShot::Take, EShot::SpitAir, EShot::SpitFroth, EShot::SpitFuel, EShot::PumpWhoosh, EShot::TyreHiss};
		bool bEach = true, bDies = true, bFinite = true;
		for (EShot K : All)
		{
			FTruckLayers V(Rate);
			V.Shot(K, 1.0);
			std::vector<float> S(Rate, 0.f);
			V.Render(S.data(), int(S.size()));
			const double P = Peak(S, 0);
			if (P < 0.002)
			{
				bEach = false;
				std::printf("       shot %d peak %.5f\n", int(K), P);
			}
			bFinite = bFinite && Finite(S);
			bDies = bDies && V.ShotsSounding() == 0 && Peak(S, size_t(0.6 * Rate)) < 0.002;
		}
		SIMTEST_CHECK(bEach, "every shot is heard");
		SIMTEST_CHECK(bFinite, "every shot finite");
		SIMTEST_CHECK(bDies, "and each is over within the second");
	}

	SIMTEST_SECTION("What happens to her (chassisModel.ts)");
	{
		FChassisTracker Tr;
		FChassisIn T = Standing();
		Tr.Update(T, 1.0 / 60);
		Tr.Update(T, 1.0 / 60);
		// A wheel driven up against its bump stop fast.
		T.Wheels[0].Length = 0.21;
		FFeel F = Tr.Update(T, 1.0 / 60);
		bool bBump = false;
		for (const FBlow& B : F.Blows) bBump = bBump || (B.Kind == EBlow::Bump && B.Wheel == 0 && B.Mag > 0.5);
		SIMTEST_CHECK(bBump, "a spring up against its stop is a bump");
		// A wheel landing after a fall.
		FChassisTracker Tl;
		FChassisIn A = Standing();
		Tl.Update(A, 1.0 / 60);
		A.Wheels[2].bContact = false;
		for (int i = 0; i < 20; i++) Tl.Update(A, 1.0 / 60);
		A.Wheels[2].bContact = true;
		F = Tl.Update(A, 1.0 / 60);
		bool bLand = false;
		for (const FBlow& B : F.Blows) bLand = bLand || B.Kind == EBlow::Landing;
		SIMTEST_CHECK(bLand, "a wheel coming back down is a landing");
		// Up on her own legs: a hanging tyre that keeps touching the ground again (its hub not coming down) is
		// no bang; the same wheel dropped onto the ground is (0.18.0: the Drover banged on its legs).
		auto Lands = [](double Drop, bool bHub = true) {
			FChassisTracker Th;
			FChassisIn H = Standing();
			H.bHubSpeed = bHub;
			H.Wheels[1].Length = H.MaxLength - 0.002;   // (hanging, its tyre just on the ground)
			H.Wheels[1].Load = 200;
			Th.Update(H, 1.0 / 60);
			int N = 0;
			for (int k = 0; k < 6; k++)
			{
				H.Wheels[1].bContact = false;
				H.Wheels[1].Length = H.MaxLength;
				H.Wheels[1].Drop = Drop;
				for (int i = 0; i < 12; i++)
					for (const FBlow& B : Th.Update(H, 1.0 / 60).Blows) N += B.Kind == EBlow::Landing || B.Kind == EBlow::Topout;
				H.Wheels[1].bContact = true;
				H.Wheels[1].Length = H.MaxLength - 0.002;
				for (const FBlow& B : Th.Update(H, 1.0 / 60).Blows) N += B.Kind == EBlow::Landing;
				H.Wheels[1].Drop = 0;
				for (int i = 0; i < 3; i++)
					for (const FBlow& B : Th.Update(H, 1.0 / 60).Blows) N += B.Kind == EBlow::Landing;
			}
			return N;
		};
		SIMTEST_CHECK(Lands(0.003, false) >= 5, "without its hub's speed, a wheel off the ground that long is taken to have fallen");
		SIMTEST_CHECK(Lands(0.003) == 0, "a hanging tyre touching the ground again is no landing");
		SIMTEST_CHECK(Lands(2.5) >= 5, "a wheel dropped onto the ground still lands");
		// The clutch taking up hard.
		FChassisTracker Tc;
		FChassisIn C = Standing();
		C.bLocked = true;
		Tc.Update(C, 1.0 / 60);
		C.Torque = 900;
		F = Tc.Update(C, 1.0 / 60);
		bool bLash = false;
		for (const FBlow& B : F.Blows) bLash = bLash || B.Kind == EBlow::Lash;
		SIMTEST_CHECK(bLash, "the driveline's slack taken up is a clunk");
		// Rolling on gravel, sliding, in bog.
		FChassisTracker Tg;
		FChassisIn G = Standing();
		G.Surface = 1;
		G.Speed = 9;
		for (int i = 0; i < 60; i++) F = Tg.Update(G, 1.0 / 60);
		SIMTEST_CHECK(F.Gravel > 0.9 && F.Speed == 9 && F.Slide == 0 && F.Wind > 0, "rolling on gravel: gravel, her speed, no slide, a little air");
		for (auto& W : G.Wheels)
		{
			W.Slip = 4;
			W.Soft = 0.9;
		}
		F = Tg.Update(G, 1.0 / 60);
		SIMTEST_CHECK(F.Slide > 0.5 && F.Squelch > 0.8, "spinning in bog: sliding and squelching");
		FChassisIn Tank = Standing();
		Tank.bTracked = true;
		FChassisTracker Tt;
		Tt.Update(Tank, 1.0 / 60);
		Tank.Wheels[0].Length = 0.3;
		F = Tt.Update(Tank, 1.0 / 60);
		SIMTEST_CHECK(F.LeafF == 0, "a tank has no leaves to creak");
	}

	SIMTEST_SECTION("The ground under her (groundProcessor.js)");
	{
		std::vector<float> Air, Str;
		FGroundVoice Still(Rate, 1.1, 1, nullptr, 1u);
		Ground(Still, FFeel(), 0.5, Air, Str);
		SIMTEST_CHECK(Peak(Air) == 0 && Peak(Str) == 0, "standing still on nothing, silent");

		FFeel Gravel;
		Gravel.Speed = 8;
		Gravel.On = 1;
		Gravel.Gravel = 1;
		FGroundVoice Gv(Rate, 1.1, 1, nullptr, 2u);
		Ground(Gv, Gravel, 2.0, Air, Str);
		const double Spike = Spikiness(Air);
		std::printf("       gravel rms %.4f, spikiness %.1f, structure rms %.4f\n", Rms(Air, 4800), Spike, Rms(Str, 4800));
		SIMTEST_CHECK(Finite(Air) && Finite(Str), "every sample finite");
		SIMTEST_CHECK(Rms(Air, 4800) > 0.003, "her tyres on gravel are heard");
		SIMTEST_CHECK(Spike > 4.5, "gravel is crunches of dry clicks, not a hiss (spikier than a hiss's 3)");
		SIMTEST_CHECK(Rms(Str, 4800) > 0.001, "and the road's rumble comes up through her frame");

		FFeel Tar = Gravel;
		Tar.Gravel = 0;
		Tar.Tarmac = 1;
		Tar.Speed = 18;
		FGroundVoice Tv(Rate, 1.1, 1, nullptr, 3u);
		Ground(Tv, Tar, 1.0, Air, Str);
		SIMTEST_CHECK(Rms(Air, 4800) > 0.001, "on a hard road her lugs hum and the tyres sizzle");

		FFeel Mud;
		Mud.Speed = 2;
		Mud.On = 1;
		Mud.Earth = 1;
		Mud.Squelch = 1;
		Mud.Slide = 0.8;
		FGroundVoice Mv(Rate, 1.1, 1, nullptr, 4u);
		Ground(Mv, Mud, 2.0, Air, Str);
		SIMTEST_CHECK(Rms(Air, 4800) > 0.002, "spinning in mud: the suck and the churn");

		FGroundVoice Bv(Rate, 1.1, 1, nullptr, 5u);
		FFeel Bump;
		Bump.Blows.push_back({EBlow::Bump, 1.0, 0});
		Ground(Bv, Bump, 0.1, Air, Str);
		const double Struck = Peak(Str);
		Ground(Bv, FFeel(), 2.0, Air, Str);
		SIMTEST_CHECK(Struck > 0.005 && Peak(Str, size_t(1.5 * Rate)) < 1e-4, "a bump rings her body and dies away");
	}

	SIMTEST_SECTION("Her joints and the recorded creaks and hits (Data/Sounds/DeadIron/Chassis)");
	{
		FChassisPieces Pieces;
		std::string Why;
		const bool bLoaded = LoadChassisPieces("Data/Sounds/DeadIron", Pieces, &Why);
		if (!bLoaded) std::printf("       %s\n", Why.c_str());
		SIMTEST_CHECK(bLoaded, "every chosen set of pieces reads from the shipped data");
		SIMTEST_CHECK(Pieces.Sets[int(EPieces::Leaf)].N.size() == 32 && Pieces.Sets[int(EPieces::Frame)].N.size() == 16 && Pieces.Sets[int(EPieces::Bang)].N.size() == 16 &&
						  Pieces.Sets[int(EPieces::Rattle)].N.size() == 16 && Pieces.Sets[int(EPieces::Load)].N.size() == 16,
			"as many pieces as Dead Iron cut (32 squeaks, 16 groans, bangs, rattles, loads)");
		SIMTEST_CHECK(Pieces.Sets[int(EPieces::Shackle)].Empty(), "and none for the shackles (Dead Iron's choice)");

		// An old truck's springs working slowly, loaded: the joints catch and let go, and play their pieces.
		FGroundVoice Jv(Rate, 1.1, 1, &Pieces, 6u);
		FFeel Work;
		Work.Wear = 0.9;
		std::vector<float> Air, Str, AllAir;
		int Played = 0;
		for (int k = 0; k < 40; k++)
		{
			Work.LeafF = 0.12 * std::sin(k * 0.4);
			Work.LeafR = -0.1 * std::sin(k * 0.35);
			Work.Twist = 0.06 * std::sin(k * 0.3);
			Ground(Jv, Work, 0.1, Air, Str);
			Played = std::max(Played, Jv.Voices());
			AllAir.insert(AllAir.end(), Air.begin(), Air.end());
		}
		std::printf("       joints let go %d times, %d voices at most, rms %.4f\n", Jv.Slips(), Played, Rms(AllAir));
		SIMTEST_CHECK(Jv.Slips() > 20, "her joints stick and slip as her springs work");
		SIMTEST_CHECK(Played > 0 && Rms(AllAir) > 1e-3 && Finite(AllAir), "and the recorded squeaks and groans are heard");

		FGroundVoice Hv(Rate, 1.1, 1, &Pieces, 7u);
		FFeel Hard;
		Hard.Cargo = 1;
		Hard.Blows.push_back({EBlow::Landing, 1.4, 1});
		Ground(Hv, Hard, 0.05, Air, Str);
		const int HitVoices = Hv.Voices();
		Ground(Hv, FFeel(), 1.0, Air, Str);
		SIMTEST_CHECK(HitVoices >= 2 && Peak(Air) > 0.01, "a hard landing plays the recorded bang, her rattle and her load");
	}

	SIMTEST_SECTION("Cheap enough for every truck in earshot");
	{
		FChassisPieces Pieces;
		LoadChassisPieces("Data/Sounds/DeadIron", Pieces);
		FPipesVoice P(Rate, 6, 2700, 1.1, ExhaustVoice("ranger"));
		FTruckLayers L(Rate);
		FGroundVoice G(Rate, 1.1, 1, &Pieces, 9u);
		FLayerFeed F;
		F.bRunning = true;
		F.Rpm = 1500;
		F.Speed = 8;
		F.Torque = 400;
		F.ShaftPerMetre = 2.3;
		F.Temp = 100;
		P.Set(1500, 0.6, 0.2, 1);
		FFeel Fe;
		Fe.Speed = 8;
		Fe.On = 1;
		Fe.Gravel = 0.6;
		Fe.Earth = 0.4;
		Fe.Rattle = 0.4;
		Fe.Wind = 0.1;
		Fe.LeafF = 0.1;
		Fe.Twist = 0.05;
		std::vector<float> A(480), B(480), C(480);
		const auto T0 = std::chrono::steady_clock::now();
		const int Blocks = Rate * 5 / 480;
		for (int b = 0; b < Blocks; b++)
		{
			L.Set(F, 0.01);
			G.Set(Fe);
			P.Render(A.data(), 480);
			L.Render(A.data(), 480);
			G.Render(B.data(), C.data(), 480);
		}
		const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
		std::printf("       5 s of one truck's computed sound in %.1f ms\n", Ms);
		SIMTEST_CHECK(Ms < 5000 * 0.08, "under 8 % of one core a truck (in a plain build)");
	}

	SIMTEST_SECTION("How far each sound carries (Reach.h; 0.5.2: a gear change heard from 200 yards)");
	{
		const double Yards200 = 183.0;
		for (int I = 0; I < int(EReach::Count); ++I)
		{
			const EReach R = EReach(I);
			const FReach& F = ReachOf(R);
			std::printf("       %-8s full within %4.1f m, silent from %5.1f m\n", ReachName(R), F.Inner, F.Silent());
			SIMTEST_CHECK(HeardAt(R, 0.5) == 1.0, (std::string(ReachName(R)) + ": full beside it").c_str());
			SIMTEST_CHECK(HeardAt(R, Yards200) == 0.0, (std::string(ReachName(R)) + ": silent 200 yards off").c_str());
			SIMTEST_CHECK(HeardAt(R, F.Silent() + 0.1) == 0.0, (std::string(ReachName(R)) + ": silent beyond its edge").c_str());
			bool bFalls = true;
			for (double M = F.Inner; M + 0.5 < F.Silent(); M += 0.5)
				if (HeardAt(R, M + 0.5) > HeardAt(R, M)) bFalls = false;
			SIMTEST_CHECK(bFalls, (std::string(ReachName(R)) + ": never louder further off").c_str());
		}
		// Her cab's controls are heard round her, not across the yard; a hand's work across a shed, not a field.
		SIMTEST_CHECK(ReachOf(EReach::Cab).Silent() <= 20.0, "a cab's gear lever and switches are silent by 20 m");
		SIMTEST_CHECK(ReachOf(EReach::Hand).Silent() <= 25.0, "a hand's clink or a part put down is silent by 25 m");
		SIMTEST_CHECK(ReachOf(EReach::Tool).Silent() <= 40.0, "a tool is silent by 40 m");
		SIMTEST_CHECK(HeardAt(EReach::Cab, 10.0) < 0.05, "a gear change 10 m off is faint (under -26 dB)");
		// And the order is the world's: an engine carries further than her tools, her tools than her levers.
		SIMTEST_CHECK(ReachOf(EReach::Cab).Silent() < ReachOf(EReach::Hand).Silent() && ReachOf(EReach::Hand).Silent() < ReachOf(EReach::Tool).Silent() &&
						  ReachOf(EReach::Tool).Silent() < ReachOf(EReach::Engine).Silent(),
			"levers, then hands, then tools, then her engine, each carries further");
		SIMTEST_CHECK(ReachOf(EReach::Engine).Silent() <= 80.0, "her engine is silent by 80 m");
	}

	SIMTEST_SECTION("Recorded layers (Data/Sounds/Truck): the soundscape's recordings in place of the computed ones");
	{
		FRecordedLayers Rec;
		std::string Why;
		SIMTEST_CHECK(LoadRecordedLayers("Data/Sounds/Truck", Rec, &Why), (std::string("every recorded layer is read") + (Why.empty() ? std::string() : ": " + Why)).c_str());
		struct FCase
		{
			const char* Name;
			void (*Base)(FLayerFeed&);
			void (*On)(FLayerFeed&);
		};
		const FCase Cases[] = {
			{"gear whine", [](FLayerFeed&) {}, [](FLayerFeed& F) { F.Speed = 8, F.Torque = 300; }},
			{"brake squeal", [](FLayerFeed&) {}, [](FLayerFeed& F) { F.Squeal.Level = 1, F.Squeal.Effort = 0.5; }},
			{"horn", [](FLayerFeed&) {}, [](FLayerFeed& F) { F.Horn = 1; }},
			{"fuel bowl trickle", [](FLayerFeed&) {}, [](FLayerFeed& F) { F.bBowl = true; }},
			{"oil running out", [](FLayerFeed&) {}, [](FLayerFeed& F) { F.bOilRun = true, F.OilLevel = 1; }},
			{"pouring", [](FLayerFeed&) {}, [](FLayerFeed& F) { F.bPouring = true; }},
			{"worn wheel bearing", [](FLayerFeed& F) { F.Speed = 8, F.Torque = 300; }, [](FLayerFeed& F) { F.Speed = 8, F.Torque = 300, F.FaultRumble = 1; }},
			{"dry gearbox", [](FLayerFeed& F) { F.Speed = 8, F.Torque = 300; }, [](FLayerFeed& F) { F.Speed = 8, F.Torque = 300, F.FaultGearWhine = 1; }},
			{"dry axle", [](FLayerFeed& F) { F.Speed = 8, F.Torque = 300; }, [](FLayerFeed& F) { F.Speed = 8, F.Torque = 300, F.FaultAxleWhine = 1; }},
			{"release bearing", [](FLayerFeed&) {}, [](FLayerFeed& F) { F.FaultRelease = 1; }},
			{"worn brake shoes", [](FLayerFeed& F) { F.Speed = 8, F.Torque = 300; }, [](FLayerFeed& F) { F.Speed = 8, F.Torque = 300, F.FaultGrind = 1; }},
			{"bent prop shaft (V3 M8)", [](FLayerFeed& F) { F.Speed = 8, F.Torque = 300; }, [](FLayerFeed& F) { F.Speed = 8, F.Torque = 300, F.FaultShaft = 1; }},
			// (10 Dec 2026) her engine bay's own layers
			{"hot engine's fan", [](FLayerFeed& F) { F.bRunning = true, F.Rpm = 1200; }, [](FLayerFeed& F) { F.bRunning = true, F.Rpm = 1200, F.Temp = 105; }},
			{"idle rattle", [](FLayerFeed&) {}, [](FLayerFeed& F) { F.bRunning = true, F.Rpm = 600, F.Rough = 0.5; }},
			{"cracked injectors", [](FLayerFeed&) {}, [](FLayerFeed& F) { F.bCracked = true, F.Rpm = 1000; }},
			{"cooling ticks", [](FLayerFeed&) {}, [](FLayerFeed& F) { F.Temp = 110; }},
		};
		for (const FCase& C : Cases)
		{
			const double Was = LayerPower(nullptr, C.Base, C.On), Now = LayerPower(&Rec, C.Base, C.On);
			const double Db = 10 * std::log10(std::max(Now, 1e-20) / std::max(Was, 1e-20));
			std::printf("       %s: %+.1f dB against the computed\n", C.Name, Db);
			SIMTEST_CHECK(std::fabs(Db) < 3.0, (std::string(C.Name) + ": the recording as loud as the computed layer was, within 3 dB (" + std::to_string(Db) + " dB)").c_str());
		}
		// Her one-offs: each recorded take carries as much as the computed shot did.
		const std::pair<const char*, EShot> Shots[] = {{"solenoid click", EShot::Click}, {"solenoid clunk", EShot::Clunk}, {"stall", EShot::Stall}};
		for (const auto& S : Shots)
		{
			const double Db = 10 * std::log10(std::max(ShotEnergy(&Rec, S.second), 1e-20) / std::max(ShotEnergy(nullptr, S.second), 1e-20));
			std::printf("       %s: %+.1f dB against the computed\n", S.first, Db);
			SIMTEST_CHECK(std::fabs(Db) < 3.0, (std::string(S.first) + ": the recorded take as loud as the computed one, within 3 dB").c_str());
		}
		// Nothing at all on a truck at rest with nothing happening, recordings or not.
		const double Rest = LayerPower(&Rec, [](FLayerFeed&) {}, [](FLayerFeed&) {});
		SIMTEST_CHECK(Rest == 0.0, "at rest with nothing on, the recorded layers are silent");
	}

	SIMTEST_SECTION("(V3 M8) The Surveyor III's air brakes (Data/Sounds/V3): leak, compressor, buzzer, blow-off, release");
	{
		FRecordedLayers Rec;
		std::string Why;
		LoadRecordedLayers("Data/Sounds/Truck", Rec, &Why);
		SIMTEST_CHECK(!Rec.AirLeak.empty() && !Rec.AirPump.empty() && !Rec.AirBuzzer.empty() && Rec.AirBlow.size() >= 3 && Rec.AirRelease.size() >= 3,
					  "the air brakes' recordings are read: three loops, three blow-offs, three or more release puffs");
		auto Db = [](double P) { return 10 * std::log10(std::max(P, 1e-20)); };
		const double Fan = LayerPower(&Rec, [](FLayerFeed& F) { F.bRunning = true, F.Rpm = 1200; }, [](FLayerFeed& F) { F.bRunning = true, F.Rpm = 1200, F.Temp = 108; });
		const double Leak = LayerPower(&Rec, [](FLayerFeed&) {}, [](FLayerFeed& F) { F.AirLeak = 1; });
		const double Pump = LayerPower(&Rec, [](FLayerFeed& F) { F.bRunning = true, F.Rpm = 800; }, [](FLayerFeed& F) { F.bRunning = true, F.Rpm = 800, F.AirPump = 1; });
		const double Idle = LayerPower(&Rec, [](FLayerFeed& F) { F.bRunning = true, F.Rpm = 800; }, [](FLayerFeed& F) { F.bRunning = true, F.Rpm = 800, F.AirPump = 0.3; });
		const double Buzz = LayerPower(&Rec, [](FLayerFeed&) {}, [](FLayerFeed& F) { F.bAirBuzzer = true; });
		std::printf("       against a hot fan's roar: leak %+.1f dB, compressor %+.1f dB (unloaded %+.1f), buzzer %+.1f dB\n", Db(Leak) - Db(Fan), Db(Pump) - Db(Fan),
					Db(Idle) - Db(Fan), Db(Buzz) - Db(Fan));
		SIMTEST_CHECK(Leak > 0 && Db(Leak) < Db(Fan) - 3, "a leaking line hisses, a hint under the hot fan's roar");
		SIMTEST_CHECK(Pump > 0 && Db(Pump) < Db(Fan) - 3 && Db(Idle) < Db(Pump) - 6, "the compressor chugs under her, quieter still once the governor unloads it");
		SIMTEST_CHECK(Db(Buzz) > Db(Leak) + 3, "the low-air buzzer is meant to be heard");
		const double Stopped = LayerPower(&Rec, [](FLayerFeed&) {}, [](FLayerFeed& F) { F.AirPump = 1; });
		SIMTEST_CHECK(Stopped == 0.0, "the compressor is silent with her engine stopped");
		const double Blow = ShotEnergy(&Rec, EShot::AirBlow), Puff = ShotEnergy(&Rec, EShot::AirRelease), Click = ShotEnergy(&Rec, EShot::Click);
		std::printf("       blow-off %+.1f dB, release puff %+.1f dB against the solenoid's click\n", Db(Blow) - Db(Click), Db(Puff) - Db(Click));
		SIMTEST_CHECK(Blow > Puff && Puff > Click, "the governor's blow-off is the loudest, then the brake valve's puff");
		SIMTEST_CHECK(ShotEnergy(nullptr, EShot::AirBlow) > 0 && ShotEnergy(nullptr, EShot::AirRelease) > 0, "computed stand-ins without the recordings");
	}

	SIMTEST_SECTION("Recorded ground (Data/Sounds/Ground): tyres on each surface from the soundscape's recordings");
	{
		FRecordedGround Rec;
		std::string Why;
		SIMTEST_CHECK(LoadRecordedGround("Data/Sounds/Ground", Rec, &Why), (std::string("every surface is read") + (Why.empty() ? std::string() : ": " + Why)).c_str());
		auto Power = [](const FRecordedGround* R, const FFeel& F) {
			FGroundVoice V(Rate, 1.1, 1, nullptr, 9u);
			V.SetRecorded(R);
			std::vector<float> Air, Str;
			Ground(V, F, 3.0, Air, Str);
			const double X = Rms(Air, 9600);
			return X * X;
		};
		struct FCase { const char* Name; std::vector<float> FRecordedGround::*Loop; double Speed, Gravel, Earth, Grass, Squelch, Slide; };
		const FCase Cases[] = {
			{"gravel", &FRecordedGround::Gravel, 8, 1, 0, 0, 0, 0},
			{"a dry earth track", &FRecordedGround::Earth, 8, 0, 1, 0, 0, 0},
			{"rough grass", &FRecordedGround::Grass, 8, 0, 0, 1, 0, 0},
			{"spinning in mud", &FRecordedGround::Mud, 2, 0, 1, 0, 1, 0.8},
		};
		for (const FCase& C : Cases)
		{
			FFeel F;
			F.On = 1;
			F.Speed = C.Speed;
			F.Gravel = C.Gravel;
			F.Earth = C.Earth;
			F.Grass = C.Grass;
			F.Squelch = C.Squelch;
			F.Slide = C.Slide;
			// What the recording replaces: the computed voice less what both share (the knocks, lugs and rumble),
			// against the recorded voice less the same.
			FRecordedGround None;
			None.Gravel.assign(2, 0.f);   // (read, but silent: only what both share plays)
			const double Base = Power(&None, F), Was = Power(nullptr, F) - Base, Now = Power(&Rec, F) - Base;
			const double Db = 10 * std::log10(std::max(Now, 1e-20) / std::max(Was, 1e-20));
			std::printf("       %s: %+.1f dB against the computed\n", C.Name, Db);
			SIMTEST_CHECK(std::fabs(Db) < 3.0, (std::string(C.Name) + ": the recording as loud as the computed sound it replaces, within 3 dB").c_str());
		}
		FGroundVoice Still(Rate, 1.1, 1, nullptr, 1u);
		Still.SetRecorded(&Rec);
		std::vector<float> Air, Str;
		Ground(Still, FFeel(), 0.5, Air, Str);
		SIMTEST_CHECK(Peak(Air) == 0, "standing still, silent");
	}

	SIMTEST_SECTION("Recorded ground, the rest (10 Dec 2026): lugs, rumble, slide, air, scrape, stones, blows, rattles");
	{
		FRecordedGround Rec;
		std::string Why;
		SIMTEST_CHECK(LoadRecordedGround("Data/Sounds/Ground", Rec, &Why), (std::string("every recording is read") + (Why.empty() ? std::string() : ": " + Why)).c_str());
		// Every recording read but silent: what a case's own recording adds (or its computed sound, when it is the one
		// left out) is that case's power less this.
		FRecordedGround Silent;
		for (std::vector<float>* L : {&Silent.Gravel, &Silent.Earth, &Silent.Grass, &Silent.Mud, &Silent.Lugs, &Silent.Rumble, &Silent.Howl, &Silent.Air, &Silent.Scrape})
			L->assign(2, 0.f);
		for (std::vector<std::vector<float>>* T : {&Silent.Stones, &Silent.Thud, &Silent.Clank}) T->assign(1, std::vector<float>(2, 0.f));
		auto Power = [](const FRecordedGround* R, const FFeel& F) {
			double P = 0;
			for (unsigned Seed = 3; Seed < 9; Seed++)
			{
				FGroundVoice V(Rate, 1.1, 1, nullptr, Seed);
				V.SetRecorded(R);
				std::vector<float> Air, Str;
				Ground(V, F, 3.0, Air, Str);
				const double X = Rms(Air, 9600);
				P += X * X;
			}
			return P / 6;
		};
		struct FCase { const char* Name; void (*Feel)(FFeel&); void (*Use)(FRecordedGround& To, const FRecordedGround& From, bool bReal); };
		const FCase Cases[] = {
			{"the tread's lugs on a hard road", [](FFeel& F) { F.Speed = 12, F.Tarmac = 1; }, [](FRecordedGround& T, const FRecordedGround& R, bool b) { if (b) T.Lugs = R.Lugs; else T.Lugs.clear(); }},
			{"the rumble up her frame", [](FFeel& F) { F.Speed = 8, F.Earth = 1; }, [](FRecordedGround& T, const FRecordedGround& R, bool b) { if (b) T.Rumble = R.Rumble; else T.Rumble.clear(); }},
			{"tyres sliding", [](FFeel& F) { F.Speed = 2, F.Tarmac = 1, F.Slide = 0.6; }, [](FRecordedGround& T, const FRecordedGround& R, bool b) { if (b) T.Howl = R.Howl; else T.Howl.clear(); }},
			{"the air past her", [](FFeel& F) { F.Wind = 0.5; }, [](FRecordedGround& T, const FRecordedGround& R, bool b) { if (b) T.Air = R.Air; else T.Air.clear(); }},
			{"her belly scraping", [](FFeel& F) { F.Speed = 1, F.Scrape = 0.5; }, [](FRecordedGround& T, const FRecordedGround& R, bool b) { if (b) T.Scrape = R.Scrape; else T.Scrape.clear(); }},
			{"stones knocking under her", [](FFeel& F) { F.Speed = 8, F.Gravel = 1; }, [](FRecordedGround& T, const FRecordedGround& R, bool b) { if (b) T.Stones = R.Stones; else T.Stones.clear(); }},
			{"blows into her body", [](FFeel& F) { F.Blows.push_back({EBlow::Landing, 1.0, 0}); }, [](FRecordedGround& T, const FRecordedGround& R, bool b) { if (b) T.Thud = R.Thud, T.Clank = R.Clank; else T.Thud.clear(), T.Clank.clear(); }},
			{"her tin rattling", [](FFeel& F) { F.Speed = 0.5, F.Rattle = 0.6; }, [](FRecordedGround& T, const FRecordedGround& R, bool b) { if (b) T.Clank = R.Clank; else T.Clank.clear(); }},
		};
		for (const FCase& C : Cases)
		{
			FFeel F;
			F.On = 1;
			C.Feel(F);
			FRecordedGround WasR = Silent, NowR = Silent;
			C.Use(WasR, Rec, false);
			C.Use(NowR, Rec, true);
			const double Base = Power(&Silent, F), Was = Power(&WasR, F) - Base, Now = Power(&NowR, F) - Base;
			const double Db = 10 * std::log10(std::max(Now, 1e-20) / std::max(Was, 1e-20));
			std::printf("       %s: %+.1f dB against the computed\n", C.Name, Db);
			SIMTEST_CHECK(std::fabs(Db) < 3.0, (std::string(C.Name) + ": the recording as loud as the computed sound it replaces, within 3 dB").c_str());
		}
	}

	return SimTest::Finish("truck_sound_test");
}
