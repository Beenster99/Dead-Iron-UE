// Reads the soundscape's recordings of the outdoors (Nature.h's FRecordedNature) from Data/Sounds/Nature.
// Kept apart from Nature.cpp so the computed voices need nothing of the truck's wav reader.
#include "Sim/Ambience/Nature.h"
#include "Sim/TruckSound/Pieces.h"

#include <algorithm>

namespace DeadIronSim
{
bool LoadRecordedNature(const std::string& Dir, FRecordedNature& Out, std::string* Why)
{
	auto Note = [Why](const std::string& F) {
		if (Why) *Why += std::string(Why->empty() ? "" : ", ") + F + " unreadable";
	};
	const std::pair<const char*, std::vector<float>*> Loops[] = {
		{"wind_soft", &Out.WindSoft}, {"wind_strong", &Out.WindStrong}, {"trees_leaves", &Out.Leaves}, {"trees_needles", &Out.Needles},
		{"rain_light", &Out.RainLight}, {"rain_heavy", &Out.RainHeavy}, {"rain_roof", &Out.RainRoof}};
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
	// The wind's and the trees' loops are played from one place each ear: they must be one length.
	size_t Shortest = 0;
	for (auto* L : {&Out.WindSoft, &Out.WindStrong, &Out.Leaves, &Out.Needles})
		if (!L->empty()) Shortest = Shortest ? std::min(Shortest, L->size()) : L->size();
	for (auto* L : {&Out.WindSoft, &Out.WindStrong, &Out.Leaves, &Out.Needles})
		if (!L->empty()) L->resize(Shortest);
	size_t RainN = 0;
	for (auto* L : {&Out.RainLight, &Out.RainHeavy})
		if (!L->empty()) RainN = RainN ? std::min(RainN, L->size()) : L->size();
	for (auto* L : {&Out.RainLight, &Out.RainHeavy})
		if (!L->empty()) L->resize(RainN);
	for (int b = 0; b < 7; b++)
	{
		auto& Takes = Out.Birds[b];
		Takes.clear();
		for (int k = 0; k < 8; k++)
		{
			const std::string F = std::string("bird_") + BirdName(EBird(b)) + "_" + std::to_string(k) + ".wav";
			std::vector<float> S;
			double R = 0;
			if (!ReadWav16(Dir + "/" + F, S, R) || S.size() < 2) break;
			Takes.push_back(std::move(S));
		}
		if (Takes.empty())
		{
			bAll = false;
			Note(std::string("bird_") + BirdName(EBird(b)) + "_0.wav");
		}
	}
	Out.Thunder.clear();
	for (int k = 0; k < 8; k++)
	{
		std::vector<float> S;
		double R = 0;
		if (!ReadWav16(Dir + "/thunder_" + std::to_string(k) + ".wav", S, R) || S.size() < 2) break;
		Out.Thunder.push_back(std::move(S));
	}
	if (Out.Thunder.empty())
	{
		bAll = false;
		Note("thunder_0.wav");
	}
	return bAll;
}
} // namespace DeadIronSim
