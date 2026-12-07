// Reads the soundscape's recordings of the water (WaterVoice.h's FRecordedWater) from Data/Sounds/Water.
// Kept apart from WaterVoice.cpp so the computed voices need nothing of the truck's wav reader.
#include "Sim/Water/WaterVoice.h"
#include "Sim/TruckSound/Pieces.h"

namespace DeadIronSim
{
bool LoadRecordedWater(const std::string& Dir, FRecordedWater& Out, std::string* Why)
{
	auto Note = [Why](const std::string& F) {
		if (Why) *Why += std::string(Why->empty() ? "" : ", ") + F + " unreadable";
	};
	const std::pair<const char*, std::vector<float>*> Loops[] = {{"burn_calm", &Out.BurnCalm}, {"burn_spate", &Out.BurnSpate}, {"wash", &Out.Wash}};
	bool bAll = true;
	for (const auto& F : Loops)
	{
		double R = 0;
		if (!ReadWav16(Dir + "/" + F.first + ".wav", *F.second, R) || F.second->size() < 2)
		{
			F.second->clear();
			bAll = false;
			Note(std::string(F.first) + ".wav");
			continue;
		}
		Out.Rate = R;
	}
	Out.Plunges.clear();
	for (int k = 0; k < 8; k++)
	{
		std::vector<float> S;
		double R = 0;
		if (!ReadWav16(Dir + "/plunge_" + std::to_string(k) + ".wav", S, R) || S.size() < 2) break;
		Out.Plunges.push_back(std::move(S));
	}
	if (Out.Plunges.empty())
	{
		bAll = false;
		Note("plunge_0.wav");
	}
	return bAll;
}
} // namespace DeadIronSim
