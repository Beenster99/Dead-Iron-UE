// The air compressor (Sim/Bench/Air) and the tyre changer (Sim/Bench/Tyres).
#include "simtest.h"
#include "Bench/Air.h"
#include "Bench/Tyres.h"

using namespace DeadIronBench;

namespace
{
void AirTests()
{
	SIMTEST_SECTION("Air compressor: plugged in and switched on, it pumps its tank up and cycles");
	AirTank T;
	T.Step(10.0, true, false, 0);
	SIMTEST_CHECK(T.Bar == 0.0 && !T.bMotor && T.DrawW() == 0.0, "switched on but not plugged in: nothing");
	T.Step(10.0, false, true, 0);
	SIMTEST_CHECK(T.Bar == 0.0 && !T.bMotor, "plugged in but switched off: nothing");
	double Took = 0.0;
	while (!T.HasAir() && Took < 120.0)
	{
		T.Step(0.1, true, true, 0);
		Took += 0.1;
	}
	SIMTEST_CHECK(T.bMotor && T.DrawW() == Air::MotorW, "on and plugged in: the motor runs and draws its watts");
	SIMTEST_CHECK(Took > 10.0 && Took < 40.0, "air for the tools in well under a minute");
	for (int I = 0; I < 600 && T.bMotor; ++I) T.Step(0.1, true, true, 0);
	SIMTEST_CHECK(!T.bMotor && T.Bar >= Air::CutOut - 0.05, "full: the pressure switch stops the motor");
	double Quiet = 0.0;
	while (!T.bMotor && Quiet < 600.0)
	{
		T.Step(0.1, true, true, 0);
		Quiet += 0.1;
	}
	SIMTEST_CHECK(T.bMotor && T.Bar <= Air::CutIn + 0.05 && Quiet > 60.0, "it leaks down slowly and starts again at the cut-in");
	SIMTEST_CHECK(T.HasAir(), "and the tools kept their air all the while");
	AirTank Used = T;
	AirTank Idle = T;
	Used.Step(5.0, false, true, 1);
	Idle.Step(5.0, false, true, 0);
	SIMTEST_CHECK(Used.Bar < Idle.Bar, "a tool working takes air");
	AirTank Off = T;
	for (int I = 0; I < 3000; ++I) Off.Step(0.1, false, true, 0);
	SIMTEST_CHECK(!Off.HasAir() && !Off.bMotor, "switched off, the tank leaks down and the tools stop");
	SIMTEST_CHECK(Air::MotorW < 2000.0, "the small 2 kW generator can run it");
}
void TyreTests()
{
	using namespace Tyres;
	SIMTEST_SECTION("Tyres wear: bald after a long way, sooner spinning, and a bald one grips less");
	double T = 0;
	for (int Km = 0; Km < 80; ++Km) T += Wear(1000.0, 0.0);
	SIMTEST_CHECK(T > 0.45 && T < 0.55, "half worn after 80 km");
	SIMTEST_CHECK(Wear(0.0, 200.0) > 0.005 && Wear(0.0, 200.0) < 0.02, "a 200 m burnout takes about 1 %");
	SIMTEST_CHECK(HardGrip(1.0) < HardGrip(0.0) && HardGrip(1.0) > 0.8, "bald: a little less grip on tarmac");
	SIMTEST_CHECK(SoftLossMul(1.0) > 1.5 && SoftLossMul(0.0) == 1.0 && HardGrip(0.2) == 1.0, "bald: much worse in mud; new, or a little worn: as her own");
	SIMTEST_CHECK(std::string(Words(0.95)) == "bald" && std::string(Words(0.0)) == "good", "said in words");

	SIMTEST_SECTION("The tyre changer: clamp, bead, old off, new on (charged), inflate, unclamp");
	EStep S = EStep::Laid;
	SIMTEST_CHECK(HoldFor(S, EButton::Bead) < 0 && HoldFor(S, EButton::Turn) < 0, "nothing before it is clamped");
	SIMTEST_CHECK(HoldFor(S, EButton::Clamp) == 0, "Clamp is a click");
	S = After(S, EButton::Clamp);
	SIMTEST_CHECK(S == EStep::Clamped && HoldFor(S, EButton::Inflate) < 0, "clamped; can't inflate yet");
	S = After(S, EButton::Bead);
	SIMTEST_CHECK(S == EStep::BeadOff && !Buys(S, EButton::Turn), "beads broken; turning the old one off is free");
	S = After(S, EButton::Turn);
	SIMTEST_CHECK(S == EStep::OldOff && Buys(S, EButton::Turn), "a bare rim: the next turn buys a new tyre");
	S = After(S, EButton::Turn);
	SIMTEST_CHECK(S == EStep::NewOn && HoldFor(S, EButton::Clamp) < 0, "a new tyre on, flat: can't unclamp it yet");
	S = After(S, EButton::Inflate);
	SIMTEST_CHECK(S == EStep::Done, "blown up");
	S = After(S, EButton::Clamp);
	SIMTEST_CHECK(S == EStep::Laid, "unclamped: a good wheel to take off");
	SIMTEST_CHECK(NewTyreClears("tread") && NewTyreClears("perished") && NewTyreClears("noTyre") && !NewTyreClears("broken"),
		"a new tyre clears wear, perishing and a missing tyre, not a cracked rim");
	for (int B = 0; B < 4; ++B)
		for (int St = 0; St <= int(EStep::Done); ++St)
			if (HoldFor(EStep(St), EButton(B)) >= 0) SIMTEST_CHECK(std::string(Next(EStep(St))).size() > 0, "every step says what next");
}
} // namespace

int main()
{
	AirTests();
	TyreTests();
	return SimTest::Finish("bench_test");
}
