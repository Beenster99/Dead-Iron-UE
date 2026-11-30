// Loads every *.json in a folder into the charts, in name order (the tests'; the game reads the same files
// through Unreal's file helpers in Diagnosis/DIDiagnosisCharts).
#pragma once

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "Diagnosis/Chart.h"

inline bool LoadCharts(const std::string& Dir, DeadIronDiagnosis::Charts& C, std::vector<std::string>& Errors)
{
	std::vector<std::filesystem::path> Files;
	std::error_code Ec;
	for (const auto& E : std::filesystem::directory_iterator(Dir, Ec))
		if (E.path().extension() == ".json") Files.push_back(E.path());
	if (Ec || Files.empty())
	{
		Errors.push_back("no charts in " + Dir);
		return false;
	}
	std::sort(Files.begin(), Files.end());
	bool bOk = true;
	for (const auto& P : Files)
	{
		std::ifstream F(P, std::ios::binary);
		std::stringstream S;
		S << F.rdbuf();
		bOk = C.AddText(P.filename().string(), S.str(), Errors) && bOk;
	}
	return C.Finish(Errors) && bOk;
}
