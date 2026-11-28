// The checks every SimTest program shares. Header only, plain C++17.
//
//   #include "simtest.h"
//   int main() {
//       SIMTEST_SECTION("Gearbox");
//       SIMTEST_CHECK(Box.Ratio(1) > Box.Ratio(2), "first is lower than second");
//       SIMTEST_NEAR(Speed, 12.5, 0.1, "speed after 10 s");
//       return SimTest::Finish("gearbox_test");
//   }
//
// Each failure prints the file and line; Finish returns the exit code ctest reads (0 = passed).
#pragma once

#include <cmath>
#include <cstdio>

namespace SimTest
{
inline int& Failures()
{
	static int N = 0;
	return N;
}
inline int& Passes()
{
	static int N = 0;
	return N;
}

inline void Section(const char* Name) { std::printf("%s\n", Name); }

inline bool Check(bool bOk, const char* What, const char* File, int Line)
{
	if (bOk) ++Passes();
	else ++Failures();
	if (bOk) std::printf("  ok   %s\n", What);
	else std::printf("  FAIL %s  (%s:%d)\n", What, File, Line);
	return bOk;
}

inline bool Near(double Have, double Want, double Tol, const char* What, const char* File, int Line)
{
	const bool bOk = std::isfinite(Have) && std::fabs(Have - Want) <= Tol;
	if (!bOk) std::printf("       have %.9g, want %.9g +- %.3g\n", Have, Want, Tol);
	return Check(bOk, What, File, Line);
}

inline int Finish(const char* TestName)
{
	if (Failures()) std::printf("%s: %d FAILED, %d passed\n", TestName, Failures(), Passes());
	else std::printf("%s: all %d passed\n", TestName, Passes());
	return Failures() ? 1 : 0;
}
} // namespace SimTest

#define SIMTEST_SECTION(Name) ::SimTest::Section(Name)
#define SIMTEST_CHECK(Cond, What) ::SimTest::Check(static_cast<bool>(Cond), What, __FILE__, __LINE__)
#define SIMTEST_NEAR(Have, Want, Tol, What) ::SimTest::Near(static_cast<double>(Have), static_cast<double>(Want), static_cast<double>(Tol), What, __FILE__, __LINE__)
