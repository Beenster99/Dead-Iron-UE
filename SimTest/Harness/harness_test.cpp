// Checks the checks: SimTest builds, runs from the repository root, and reports.
#include "simtest.h"

#include <fstream>

int main()
{
	SIMTEST_SECTION("Harness");
	SIMTEST_CHECK(1 + 1 == 2, "a passing check passes");
	SIMTEST_NEAR(0.1 + 0.2, 0.3, 1e-12, "near within tolerance");
	SIMTEST_CHECK(std::ifstream("DeadIron.uproject").good(), "runs from the repository root");
	return SimTest::Finish("harness_test");
}
