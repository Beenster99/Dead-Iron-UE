// A MAP SENT TO A FRIEND (map baker M4, Docs/MapBaker.md "Hosting"): a map pack's whole folder as one run of
// bytes, so a host can hand it to a joiner over the game's own connection (which works through routers and
// friend codes), and the joiner can write it back out exactly.
//
//   "DIMX", u32 files; each file (sorted by path): u16 path length, the path ('/'-separated, relative),
//   u64 size, the bytes.
//
// Unpacking refuses anything but plain relative paths inside the folder, and the joiner checks the result
// against the host's fingerprint (MapPack::Fingerprint) before using it. Plain C++17.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace DeadIronSim
{
// The pack folder Dir as one blob; empty if it can't be read.
std::vector<uint8_t> PackMapFolder(const std::string& Dir, std::string* Error = nullptr);
// Writes a blob out into Dir (made if need be). False, with Error, if the blob is malformed or names a path
// outside the folder; nothing outside Dir is ever written.
bool UnpackMapFolder(const uint8_t* Data, size_t Size, const std::string& Dir, std::string* Error = nullptr);
// A blob's path is one a map may have: relative, '/'-separated, no "." or ".." parts, no drive or root.
bool SafeMapPath(const std::string& Rel);
} // namespace DeadIronSim
