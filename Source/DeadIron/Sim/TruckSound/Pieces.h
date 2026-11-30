// The recorded creaks and hits her joints and hard blows play (Sim/TruckSound/Ground.h), read straight from the
// shipped Data/Sounds/DeadIron (Dead Iron's public/audio/chassis, cut into pieces: sounds.json says each piece's set,
// order and strength). Data/ is staged loose with the game (Config/DefaultGame.ini), so the packaged game reads the
// same files as the tests. Plain C++17.
#pragma once

#include <string>

#include "TruckSound/Ground.h"

namespace DeadIronSim
{
// Dir: the folder holding sounds.json (…/Data/Sounds/DeadIron). False (and Why) if sounds.json can't be read or a
// chosen set has no pieces; the sets that did load are kept in Out either way.
bool LoadChassisPieces(const std::string& Dir, FChassisPieces& Out, std::string* Why = nullptr);
// A 16-bit PCM WAV's first channel as floats -1..1, and its rate. False if it isn't one.
bool ReadWav16(const std::string& Path, std::vector<float>& Out, double& Rate);
} // namespace DeadIronSim
