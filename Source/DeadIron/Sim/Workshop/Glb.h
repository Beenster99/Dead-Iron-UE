// Reads a part's shape from its .glb (Data/Vehicles/<kind>/parts/<part>.glb): each primitive's
// triangles and the material (surface tag) it is drawn with. Plain C++17. Positions (float VEC3) and indices
// (u8/u16/u32, or none), and the corners' normals, UVs, rust boxes and colours where there are any, node transforms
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
	// The rest of each corner, where the file has them (empty if not): its normal, box UV (TEXCOORD_0),
	// rust box (TEXCOORD_1 and TEXCOORD_2: lo A, hi A, lo B, hi B; Sim/Condition/RustField.h) and colour.
	std::vector<DeadIronSim::V3> Nrm;
	std::vector<float> Uv;           // two a corner
	std::vector<float> Box;          // four a corner
	std::vector<float> Col;          // three a corner
};

bool ReadGlb(const std::string& Path, std::vector<GlbPrimitive>& Out, std::string* Error = nullptr);
bool ParseGlb(const std::vector<uint8_t>& Bytes, std::vector<GlbPrimitive>& Out, std::string* Error = nullptr);
} // namespace DeadIronWorkshop
