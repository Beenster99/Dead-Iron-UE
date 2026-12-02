#include "Map/BakeProgress.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace DeadIronSim
{
namespace
{
bool Number(const std::string& S, float& Out)
{
	if (S.empty()) return false;
	char* End = nullptr;
	const double V = std::strtod(S.c_str(), &End);
	if (End != S.c_str() + S.size() || !std::isfinite(V)) return false;
	Out = float(V);
	return true;
}
std::string Trim(const std::string& S)
{
	const size_t A = S.find_first_not_of(" \t\r\n");
	if (A == std::string::npos) return std::string();
	return S.substr(A, S.find_last_not_of(" \t\r\n") - A + 1);
}
float Clamp(float V, float Lo, float Hi) { return std::min(Hi, std::max(Lo, V)); }
}

bool FBakeProgress::Line(const std::string& Raw)
{
	const std::string L = Trim(Raw);
	if (L.rfind("BAKE ", 0) != 0) return false;
	const std::string Rest = L.substr(5);
	if (Rest.rfind("DONE", 0) == 0)
	{
		bDone = true;
		Result = Trim(Rest.substr(4));
		Percent = 100.f;
		if (Steps > 0) Step = Steps, StepPercent = 100.f;
		return true;
	}
	if (Rest.rfind("FAILED", 0) == 0)
	{
		bFailed = true;
		Result = Trim(Rest.substr(6));
		return true;
	}
	if (Rest.rfind("STEPS ", 0) == 0)
	{
		StepNames.clear();
		const std::string Names = Rest.substr(6);
		size_t At = 0;
		while (At <= Names.size())
		{
			const size_t Bar = Names.find('|', At);
			const std::string N = Trim(Names.substr(At, Bar == std::string::npos ? std::string::npos : Bar - At));
			if (!N.empty()) StepNames.push_back(N);
			if (Bar == std::string::npos) break;
			At = Bar + 1;
		}
		if ((int)StepNames.size() > BakeScreen::MaxStages) StepNames.resize(BakeScreen::MaxStages);
		if (Steps == 0) Steps = (int)StepNames.size();
		return true;
	}
	const size_t Sp = Rest.find(' ');
	float Pct = 0.f;
	if (!Number(Rest.substr(0, Sp), Pct)) return true;	 // a BAKE line of another kind: news, nothing to show
	Percent = std::max(Percent, Clamp(Pct, 0.f, 100.f));
	What = Sp == std::string::npos ? std::string() : Trim(Rest.substr(Sp + 1));
	// "[3/9 48] Heights: LiDAR tile 5 of 12"
	int N = 0, D = 0;
	float S = 0.f;
	if (What.size() > 1 && What[0] == '[')
	{
		const size_t Close = What.find("] ");
		// "3/9 48" between the brackets
		const std::string In = Close == std::string::npos ? std::string() : What.substr(1, Close - 1);
		const size_t Slash = In.find('/'), Space = In.find(' ');
		float FN = 0.f, FD = 0.f;
		const bool bRead = Slash != std::string::npos && Space != std::string::npos && Slash < Space && Number(In.substr(0, Slash), FN)
			&& Number(In.substr(Slash + 1, Space - Slash - 1), FD) && Number(In.substr(Space + 1), S);
		N = bRead ? (int)FN : 0;
		D = bRead ? (int)FD : 0;
		if (bRead && N >= 1 && D >= N && D <= BakeScreen::MaxStages)
		{
			const std::string After = What.substr(Close + 2);
			if (N > Step) StepPercent = 0.f;	// a new stage starts from nothing
			if (N >= Step)
			{
				Step = N;
				StepPercent = std::max(StepPercent, Clamp(S, 0.f, 100.f));
			}
			Steps = D;
			const size_t Colon = After.find(": ");
			StepName = Colon == std::string::npos ? After : After.substr(0, Colon);
			Detail = Colon == std::string::npos ? std::string() : After.substr(Colon + 2);
			What = After;
		}
	}
	return true;
}

std::vector<FBakeStage> FBakeProgress::Stages() const
{
	std::vector<FBakeStage> Out;
	const int N = std::max(Steps, (int)StepNames.size());
	for (int I = 0; I < N && I < BakeScreen::MaxStages; ++I)
	{
		FBakeStage S;
		S.Name = I < (int)StepNames.size() ? StepNames[I] : (I + 1 == Step && !StepName.empty() ? StepName : "Step " + std::to_string(I + 1));
		if (bDone || I + 1 < Step)
			S.State = FBakeStage::EState::Done, S.Frac = 1.f;
		else if (I + 1 == Step)
			S.State = FBakeStage::EState::Now, S.Frac = Clamp(StepPercent / 100.f, 0.f, 1.f);
		Out.push_back(S);
	}
	return Out;
}

float FBakeProgress::Overall() const { return bDone ? 1.f : Clamp(Percent / 100.f, 0.f, 1.f); }

std::string PercentText(float Percent, bool bDone)
{
	int P = (int)std::floor(Clamp(Percent, 0.f, 100.f));
	if (!bDone) P = std::min(P, 99);
	else P = 100;
	return std::to_string(P) + "%";
}

namespace BakeScreen
{
std::vector<FBox> Layout(int Stages)
{
	Stages = std::max(0, std::min(Stages, MaxStages));
	std::vector<FBox> B;
	float Y = 0.f;
	B.push_back({"head", 0.f, Y, Width, HeadHeight});
	Y += HeadHeight + Gap;
	B.push_back({"overall", 0.f, Y + (OverallHeight - OverallBar) * 0.5f, Width - PercentWidth - BarGap, OverallBar});
	B.push_back({"overall percent", Width - PercentWidth, Y, PercentWidth, OverallHeight});
	Y += OverallHeight + Gap;
	const float BarW = Width - NameWidth - PercentWidth - 2.f * BarGap;
	for (int I = 0; I < Stages; ++I)
	{
		const std::string N = "stage " + std::to_string(I + 1);
		B.push_back({N + " name", 0.f, Y, NameWidth, StageHeight});
		B.push_back({N + " bar", NameWidth + BarGap, Y + (StageHeight - StageBar) * 0.5f, BarW, StageBar});
		B.push_back({N + " percent", Width - PercentWidth, Y, PercentWidth, StageHeight});
		Y += StageHeight;
	}
	Y += Gap;
	B.push_back({"detail", 0.f, Y, Width, DetailHeight});
	Y += DetailHeight;
	B.push_back({"warn", 0.f, Y, Width, WarnHeight});
	return B;
}

float Height(int Stages)
{
	const std::vector<FBox> B = Layout(Stages);
	return B.back().Y + B.back().H;
}

std::string Check(const std::vector<FBox>& Boxes)
{
	for (size_t I = 0; I < Boxes.size(); ++I)
	{
		const FBox& A = Boxes[I];
		if (A.W <= 0.f || A.H <= 0.f) return A.What + " has no size";
		if (A.X < -0.01f || A.X + A.W > Width + 0.01f) return A.What + " is out of the panel";
		for (size_t J = I + 1; J < Boxes.size(); ++J)
		{
			const FBox& C = Boxes[J];
			const bool Apart = A.X + A.W <= C.X + 0.5f || C.X + C.W <= A.X + 0.5f || A.Y + A.H <= C.Y + 0.5f || C.Y + C.H <= A.Y + 0.5f;
			if (!Apart) return A.What + " overlaps " + C.What;
		}
	}
	return std::string();
}
}
}
