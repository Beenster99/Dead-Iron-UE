// The game loop's text lines (Sim/Loop): "key word word ...", each word with spaces, '%' and line ends
// written as %20, %25, %0A (an empty word a lone "%"), numbers in full (17 figures) so what comes back is
// what went in. The same scheme as a saved truck's (Sim/Front/TruckSave).
#pragma once

#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace DeadIronLoop
{
inline std::string Esc(const std::string& S)
{
	if (S.empty()) return "%";
	std::string O;
	for (const char C : S)
	{
		if (C == ' ') O += "%20";
		else if (C == '%') O += "%25";
		else if (C == '\n') O += "%0A";
		else if (C == '\r') O += "%0D";
		else if (C == '\t') O += "%09";
		else O += C;
	}
	return O;
}

inline std::string Unesc(const std::string& S)
{
	if (S == "%") return std::string();
	std::string O;
	for (size_t I = 0; I < S.size(); ++I)
	{
		if (S[I] == '%' && I + 2 < S.size())
		{
			O += char(std::strtol(S.substr(I + 1, 2).c_str(), nullptr, 16));
			I += 2;
		}
		else O += S[I];
	}
	return O;
}

struct LineOut
{
	std::ostringstream O;
	bool bStarted = false;
	LineOut& Key(const char* K)
	{
		O << K;
		bStarted = true;
		return *this;
	}
	LineOut& Sep()
	{
		if (bStarted) O << ' ';
		bStarted = true;
		return *this;
	}
	LineOut& D(double V)
	{
		char Buf[40];
		std::snprintf(Buf, sizeof Buf, "%.17g", V);
		Sep().O << Buf;
		return *this;
	}
	LineOut& B(bool V)
	{
		Sep().O << (V ? 1 : 0);
		return *this;
	}
	LineOut& S(const std::string& V)
	{
		Sep().O << Esc(V);
		return *this;
	}
	LineOut& End()
	{
		O << '\n';
		bStarted = false;
		return *this;
	}
	std::string Str() const { return O.str(); }
};

struct LineIn
{
	std::vector<std::string> W;
	size_t N = 0;
	explicit LineIn(const std::string& Row)
	{
		std::istringstream In(Row);
		std::string X;
		while (In >> X) W.push_back(X);
	}
	bool More() const { return N < W.size(); }
	std::string Word() { return N < W.size() ? W[N++] : std::string(); }
	double D() { return N < W.size() ? std::strtod(W[N++].c_str(), nullptr) : 0.0; }
	bool B() { return N < W.size() ? std::strtol(W[N++].c_str(), nullptr, 10) != 0 : false; }
	std::string S() { return N < W.size() ? Unesc(W[N++]) : std::string(); }
};
} // namespace DeadIronLoop
