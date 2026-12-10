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
#include <fstream>
#include <initializer_list>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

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
// Every kind of vehicle of these classes in Data/Vehicles/kinds.json (truck, tracked, swimmer, trailer; the
// new-vehicle kit, Docs/NewVehicles.md), in the file's order. A test that means "every truck" asks this
// rather than naming them, so a new vehicle is checked from its first commit. Run from the repository root.
inline std::vector<std::string> KindsOf(std::initializer_list<const char*> Classes)
{
	std::ifstream F("Data/Vehicles/kinds.json");
	std::stringstream S;
	S << F.rdbuf();
	const std::string Text = S.str();
	std::vector<std::string> Out;
	static const std::regex Entry("\"([a-z][a-z0-9]*)\":\\s*\\{\\s*\"class\":\\s*\"([a-z]+)\"");
	for (std::sregex_iterator It(Text.begin(), Text.end(), Entry), End; It != End; ++It)
		for (const char* C : Classes)
			if ((*It)[2] == C) Out.push_back((*It)[1]);
	return Out;
}

// A field of a kind's entry in Data/Vehicles/kinds.json, as written ("stage": "in game" for today's
// vehicles, "N0 template" ... for a new find still being built; "findOnly": "true"), "" if it has none.
inline std::string KindField(const std::string& Kind, const std::string& Field)
{
	std::ifstream F("Data/Vehicles/kinds.json");
	std::stringstream S;
	S << F.rdbuf();
	const std::string Text = S.str();
	const size_t At = Text.find("\"" + Kind + "\":");
	if (At == std::string::npos) return std::string();
	const size_t End = Text.find('}', At);
	std::smatch M;
	const std::string Body = Text.substr(At, End == std::string::npos ? std::string::npos : End - At);
	const std::regex Value("\"" + Field + "\":\\s*(?:\"([^\"]*)\"|([^,\\s}]*))");
	if (!std::regex_search(Body, M, Value)) return std::string();
	return M[1].matched ? M[1].str() : M[2].str();
}
inline std::string KindStage(const std::string& Kind) { return KindField(Kind, "stage"); }
inline bool KindFindOnly(const std::string& Kind) { return KindField(Kind, "findOnly") == "true"; }
} // namespace SimTest

#define SIMTEST_SECTION(Name) ::SimTest::Section(Name)
#define SIMTEST_CHECK(Cond, What) ::SimTest::Check(static_cast<bool>(Cond), What, __FILE__, __LINE__)
#define SIMTEST_NEAR(Have, Want, Tol, What) ::SimTest::Near(static_cast<double>(Have), static_cast<double>(Want), static_cast<double>(Tol), What, __FILE__, __LINE__)
