// WHERE A TRUCK'S MUD COAT LIES: the box-projected layout of her tile of the mud coat atlas. Plain C++17, no
// Unreal headers (Docs/Mud.md).
//
// Her frame here is her design frame in the sim's axes, metres: x across her, y up from her ground line,
// z along her (Sim/Vehicle's frame; ADITruck::DesignFrame()).
//
// The coat is the mud stuck on her: six faces of her bounds (left, right, front, back, top, under), each a
// grid in her own square tile of /Game/Mud/RT_MudCoat (R how thick, 0 clean .. 1 caked; G how wet; B how
// lumpy, globs rather than spray; A her band mud the pressure washer has washed off there). The Niagara
// system NS_DIMudFling (Tools/mud/niagara_mud.hlsl) writes it, where its flung mud strikes her; her
// materials read it by each pixel's place on her and the way it faces (Tools/mud/coat.hlsl); the CPU uses
// these sums only to say where a washer's jet or a test's daub lands, and to read the coat back for checks.
#pragma once

#include "Vehicle/VecMath.h"


namespace DeadIronSim
{
// ---- Where her coat lies in a tile ----------------------------------------------------------------
// Faces: 0 her -x side, 1 her +x side, 2 her -z end, 3 her +z end, 4 her top (+y), 5 her underside.
// A face is split into layers by depth along its own axis, so mud on a surface deep inside her bounds
// (the inside of a wheel arch, the front of a rear mudguard) isn't drawn on her outer skin that faces the
// same way (her side, her front bumper): the sides two (her skin on that side: the outer eighth of her width; and deeper), the ends
// three (thirds of her length), top and underside two (below and above 0.55 of her height).
// Each (face, layer) has its own region of a 512-unit tile (Region); a, b (0..1) are the face's two axes
// across her bounds: sides (z, y), ends (x, y), top and underside (x, z), y from her ground line.
// Tools/mud/coat.hlsl and Tools/mud/niagara_mud.hlsl do exactly the same sums (SimTest/Mud runs coat.hlsl as C++ against these).
namespace MudCoatLayout
{
/** Which face a normal (her frame) falls on: its largest axis, and that axis's sign. */
int FaceOf(const V3& N);
/** Which layer of that face a point (her frame, m) is in. */
int LayerOf(int Face, const V3& P, const V3& Lo, const V3& Hi);
/** A point in her frame (m) on a face, as that face's (a, b) across her bounds (Lo..Hi, y from 0). */
void FaceAB(int Face, const V3& P, const V3& Lo, const V3& Hi, double& A, double& B);
/** A (face, layer)'s region of the tile, in 512ths of it. */
void Region(int Face, int Layer, int& X0, int& Y0, int& W, int& H);
/** (a, b) on a face's layer to the tile's own 0..1 (u right, v down the tile). */
void TileUV(int Face, int Layer, double A, double B, double& U, double& V);
/** A point of a (face, layer) to its texel in the whole atlas (16 tiles of 512, four a row; Tile 1..16). */
void Texel(int Tile, int Face, int Layer, double A, double B, int& X, int& Y);
constexpr int AtlasSize = 2048, TileSize = 512;
} // namespace MudCoatLayout
} // namespace DeadIronSim
