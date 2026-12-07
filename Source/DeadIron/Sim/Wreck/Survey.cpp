#include "Wreck/Survey.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronSurvey
{
namespace
{
const char* const kNames[] = {"Do nothing", "Clean up", "Repair", "Rebuild", "Full restoration"};
const char* const kWork[] = {"sound as it is", "clean, blast and paint", "filler, welding or straightening, then paint", "strip it down and rebuild it",
	"past saving as it is: a full restoration"};

int Share(int New, double F) { return int(std::lround(std::max(0.0, double(New) * F))); }
} // namespace

const char* GradeName(Grade G) { return int(G) < int(Grade::Count) ? kNames[int(G)] : ""; }
const char* GradeWork(Grade G) { return int(G) < int(Grade::Count) ? kWork[int(G)] : ""; }

bool GradeByName(const std::string& Name, Grade& Out)
{
	for (int I = 0; I < int(Grade::Count); ++I)
		if (Name == kNames[I])
		{
			Out = Grade(I);
			return true;
		}
	return false;
}

void Tuning::Read(const DeadIronSim::Json& J)
{
	if (const DeadIronSim::Json* C = J.Get("cuts"))
		for (size_t I = 0; I < 4 && I < C->Size(); ++I) Cuts[I] = C->At(I);
	if (const DeadIronSim::Json* B = J.Get("bands"))
		for (size_t I = 0; I < size_t(Grade::Count) && I < B->Size(); ++I)
			if (B->A[I].Size() >= 2)
			{
				Band[I][0] = B->A[I].At(0);
				Band[I][1] = B->A[I].At(1);
			}
	if (const DeadIronSim::Json* U = J.Get("unknown"); U && U->Size() >= 2)
	{
		Unknown[0] = U->At(0);
		Unknown[1] = U->At(1);
	}
	if (const DeadIronSim::Json* W = J.Get("weights"))
	{
		Rust = W->Num("rust", Rust);
		Holes = W->Num("holes", Holes);
		Bend = W->Num("bend", Bend);
		Dent = W->Num("dent", Dent);
		DentsFull = W->Num("dentsFull", DentsFull);
		Grime = W->Num("grime", Grime);
		Wear = W->Num("wear", Wear);
		Fault = W->Num("fault", Fault);
	}
	HandMost = J.Num("handMost", HandMost);
	Best = int(J.Num("best", Best));
	StripShare = J.Num("stripShare", StripShare);
	EnoughShare = J.Num("enoughShare", EnoughShare);
	MinKg = J.Num("minKg", MinKg);
}

double Score(const PartLook& P, const Tuning& T)
{
	// The worst of what is wrong with it, a little more for each other thing.
	const double Dents = T.Dent * std::min(1.0, P.DentDepth / std::max(1e-6, T.DentsFull));
	const double Each[] = {T.Rust * P.Rust, T.Holes * P.Holes, T.Bend * P.Bend, Dents, T.Grime * P.Grime, T.Wear * P.Wear, T.Fault * std::min(3, P.Faults)};
	double Worst = 0, Sum = 0;
	for (const double E : Each)
	{
		Worst = std::max(Worst, E);
		Sum += E;
	}
	return std::min(1.0, Worst + 0.25 * (Sum - Worst));
}

Grade GradeOf(const PartLook& P, const Tuning& T)
{
	const double S = Score(P, T);
	int G = 0;
	while (G < 4 && S >= T.Cuts[G]) ++G;
	return Grade(G);
}

Range Worth(const PartLook& P, Grade G, const Tuning& T)
{
	const int I = std::min(int(G), int(Grade::Count) - 1);
	return {Share(P.New, T.Band[I][0]), Share(P.New, T.Band[I][1])};
}

Range Unknown(const PartLook& P, const Tuning& T) { return {Share(P.New, T.Unknown[0]), Share(P.New, T.Unknown[1])}; }

Summary Sum(const std::vector<PartLook>& Parts, const std::map<std::string, Grade>& Done, int Off, const Tuning& T)
{
	Summary S;
	S.Parts = int(Parts.size());
	S.Off = Off;
	struct Good
	{
		const PartLook* P;
		int High;
	};
	std::vector<Good> Carry;
	for (const PartLook& P : Parts)
	{
		const auto It = Done.find(P.Id);
		if (It == Done.end())
		{
			const Range U = Unknown(P, T);
			S.Total.Low += U.Low;
			S.Total.High += U.High;
			continue;
		}
		const Range W = Worth(P, It->second, T);
		++S.Surveyed;
		S.Known.Low += W.Low;
		S.Known.High += W.High;
		S.Total.Low += W.Low;
		S.Total.High += W.High;
		if (P.Mass <= T.HandMost) Carry.push_back({&P, W.High});
	}
	std::stable_sort(Carry.begin(), Carry.end(), [](const Good& A, const Good& B) { return A.High > B.High; });
	int BestHigh = 0;
	for (size_t I = 0; I < Carry.size() && int(I) < T.Best; ++I)
	{
		if (Carry[I].High <= 0) break;
		S.Best.push_back(Carry[I].P->Label.empty() ? Carry[I].P->Id : Carry[I].P->Label);
		BestHigh += Carry[I].High;
	}
	S.bAdvice = S.Parts > 0 && S.Surveyed >= int(std::ceil(S.Parts * T.EnoughShare));
	S.bStrip = S.bAdvice && S.Known.High > 0 && !S.Best.empty() && BestHigh >= T.StripShare * S.Known.High;
	return S;
}

std::string Pounds(int N)
{
	std::string D = std::to_string(std::abs(N));
	for (int I = int(D.size()) - 3; I > 0; I -= 3) D.insert(size_t(I), ",");
	return (N < 0 ? "-" : "") + D;
}

std::string PartLine(const PartLook& P, Grade G, const Tuning& T)
{
	const Range W = Worth(P, G, T);
	return (P.Label.empty() ? P.Id : P.Label) + ": " + GradeName(G) + " (" + GradeWork(G) + "). Worth " + Pounds(W.Low) + " to " + Pounds(W.High) + " pounds.";
}

namespace
{
std::string Listed(const std::vector<std::string>& L)
{
	std::string S;
	for (size_t I = 0; I < L.size(); ++I) S += (I == 0 ? "" : I + 1 == L.size() ? " and " : ", ") + L[I];
	return S;
}
} // namespace

std::string SummaryLine(const Summary& S)
{
	std::string Out = "Surveyed " + std::to_string(S.Surveyed) + " of " + std::to_string(S.Parts) + " parts";
	if (S.Off > 0) Out += " (" + std::to_string(S.Off) + " missing or lying apart)";
	Out += ". The wreck: " + Pounds(S.Total.Low) + " to " + Pounds(S.Total.High) + " pounds.";
	if (!S.bAdvice) Out += " Survey more of it to say whether to take it whole.";
	else if (S.bStrip) Out += " Strip it: the " + Listed(S.Best) + " are most of its worth.";
	else Out += " Take it home whole: its worth is all through it.";
	return Out;
}

std::string ShortLine(const Summary& S)
{
	if (S.Surveyed == 0) return std::string();
	std::string Out = std::to_string(S.Surveyed) + "/" + std::to_string(S.Parts) + " surveyed, " + Pounds(S.Total.Low) + " to " + Pounds(S.Total.High) + " pounds";
	if (S.bAdvice) Out += S.bStrip ? ": strip it" : ": take it whole";
	return Out;
}
} // namespace DeadIronSurvey
