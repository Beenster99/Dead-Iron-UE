// The air compressor (Sim/Bench/Air) and the tyre changer (Sim/Bench/TyreChanger).
#include "simtest.h"
#include "Bench/Air.h"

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
} // namespace

int main()
{
	AirTests();
	return SimTest::Finish("bench_test");
}
