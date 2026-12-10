#include "TruckSound/Pieces.h"

#include <cstdio>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <map>

#include "Vehicle/SimJson.h"

namespace DeadIronSim
{
bool ReadWav16(const std::string& Path, std::vector<float>& Out, double& Rate)
{
	Out.clear();
	std::ifstream F(Path, std::ios::binary);
	if (!F) return false;
	std::vector<char> B((std::istreambuf_iterator<char>(F)), std::istreambuf_iterator<char>());
	if (B.size() < 12 || std::memcmp(B.data(), "RIFF", 4) != 0 || std::memcmp(B.data() + 8, "WAVE", 4) != 0) return false;
	auto U16 = [&B](size_t At) { return uint32_t(uint8_t(B[At])) | (uint32_t(uint8_t(B[At + 1])) << 8); };
	auto U32 = [&](size_t At) { return U16(At) | (U16(At + 2) << 16); };
	int Channels = 0, Bits = 0;
	size_t At = 12;
	while (At + 8 <= B.size())
	{
		const uint32_t Size = U32(At + 4);
		const size_t Body = At + 8;
		if (std::memcmp(B.data() + At, "fmt ", 4) == 0 && Body + 16 <= B.size())
		{
			if (U16(Body) != 1) return false;   // (plain PCM only)
			Channels = int(U16(Body + 2));
			Rate = double(U32(Body + 4));
			Bits = int(U16(Body + 14));
		}
		else if (std::memcmp(B.data() + At, "data", 4) == 0)
		{
			if (Bits != 16 || Channels < 1) return false;
			const size_t End = std::min(B.size(), Body + size_t(Size));
			const size_t Frame = size_t(2 * Channels);
			Out.reserve((End - Body) / Frame);
			for (size_t P = Body; P + Frame <= End; P += Frame) Out.push_back(float(int16_t(U16(P))) / 32768.f);
			return !Out.empty();
		}
		At = Body + Size + (Size & 1);
	}
	return false;
}

bool LoadChassisPieces(const std::string& Dir, FChassisPieces& Out, std::string* Why)
{
	Json Table;
	std::string Err;
	if (!Json::ParseFile(Dir + "/sounds.json", Table, &Err))
	{
		if (Why) *Why = "sounds.json: " + Err;
		return false;
	}
	const Json* List = Table.Get("sounds");
	if (!List || !List->IsArray())
	{
		if (Why) *Why = "sounds.json has no sounds";
		return false;
	}
	bool bAll = true;
	for (int P = 0; P < int(EPieces::Count); P++)
	{
		const std::string Want = FChassisPieces::SetFor(EPieces(P));
		FPieceSet& Set = Out.Sets[P];
		Set = FPieceSet();
		if (Want.empty()) continue;
		std::map<int, std::pair<std::string, double>> ByPiece;
		for (const Json& S : List->A)
			if (S.Str("set") == Want) ByPiece[int(S.Num("piece"))] = {S.Str("file"), S.Num("strength", 0.5)};
		for (const auto& It : ByPiece)
		{
			std::vector<float> W;
			double R = 44100;
			if (!ReadWav16(Dir + "/" + It.second.first, W, R)) continue;
			Set.Rate = R;
			Set.At.push_back(int(Set.Data.size()));
			Set.N.push_back(int(W.size()));
			Set.E.push_back(float(It.second.second));
			Set.Data.insert(Set.Data.end(), W.begin(), W.end());
		}
		// (Two samples over the end, as Dead Iron's: a piece's last sample reads one past it.)
		Set.Data.push_back(0.f);
		Set.Data.push_back(0.f);
		if (Set.Empty())
		{
			bAll = false;
			if (Why) *Why += (Why->empty() ? "" : "; ") + Want + ": no pieces";
		}
	}
	return bAll;
}
bool LoadRecordedGround(const std::string& Dir, FRecordedGround& Out, std::string* Why)
{
	const std::pair<const char*, std::vector<float>*> Files[] = {{"gravel_roll", &Out.Gravel}, {"earth_roll", &Out.Earth}, {"grass_roll", &Out.Grass}, {"mud_churn", &Out.Mud}};
	bool bAll = true;
	for (const auto& F : Files)
	{
		double R = 0;
		if (!ReadWav16(Dir + "/" + F.first + ".wav", *F.second, R) || F.second->size() < 2)
		{
			F.second->clear();
			bAll = false;
			if (Why) *Why += std::string(Why->empty() ? "" : ", ") + F.first + ".wav unreadable";
			continue;
		}
		Out.Rate = R;
	}
	const std::pair<const char*, std::vector<float>*> More[] = {
		{"lugs", &Out.Lugs}, {"road_rumble", &Out.Rumble}, {"howl", &Out.Howl}, {"air_past", &Out.Air}, {"scrape", &Out.Scrape}};
	for (const auto& F : More)
	{
		double R = 0;
		if (!ReadWav16(Dir + "/" + F.first + ".wav", *F.second, R) || F.second->size() < 2)
		{
			F.second->clear();
			bAll = false;
			if (Why) *Why += std::string(Why->empty() ? "" : ", ") + F.first + ".wav unreadable";
		}
	}
	const std::pair<const char*, std::vector<std::vector<float>>*> Sets[] = {{"stones", &Out.Stones}, {"thud", &Out.Thud}, {"clank", &Out.Clank}};
	for (const auto& T : Sets)
	{
		T.second->clear();
		for (int k = 0; k < 32; k++)
		{
			char Name[64];
			std::snprintf(Name, sizeof(Name), "%s_%02d.wav", T.first, k);
			std::vector<float> One;
			double R = 0;
			if (!ReadWav16(Dir + "/" + Name, One, R) || One.size() < 2) break;
			T.second->push_back(std::move(One));
		}
		if (T.second->empty())
		{
			bAll = false;
			if (Why) *Why += std::string(Why->empty() ? "" : ", ") + T.first + "_00.wav unreadable";
		}
	}
	return bAll;
}
} // namespace DeadIronSim
