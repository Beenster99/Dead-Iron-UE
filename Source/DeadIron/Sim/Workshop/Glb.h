// Reads a part's shape from its .glb (Data/Vehicles/<kind>/parts/<part>.glb): each primitive's
// triangles and the material (surface tag) it is drawn with. Plain C++17. Only what the spray and
// blast coverage needs: positions (float VEC3) and indices (u8/u16/u32, or none), node transforms
// ignored (the Vehicles thread's parts are one mesh at the root, in metres, origin at the pivot).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Vehicle/VecMath.h"

namespace DeadIronWorkshop
{
struct GlbPrimitive
{
	std::string Material;            // its material's name: the surface tag (paint, raw_steel...)
	std::vector<DeadIronSim::V3> Pos;   // glTF frame, metres
	std::vector<uint32_t> Idx;       // every three a triangle
};

bool ReadGlb(const std::string& Path, std::vector<GlbPrimitive>& Out, std::string* Error = nullptr);
bool ParseGlb(const std::vector<uint8_t>& Bytes, std::vector<GlbPrimitive>& Out, std::string* Error = nullptr);
} // namespace DeadIronWorkshop
