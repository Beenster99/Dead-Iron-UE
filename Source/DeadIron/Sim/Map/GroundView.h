// LOOKING AT THE GROUND AS DRAWN, against the ground itself (Docs/Map.md "The ground view check"): the judge
// behind the packaged game's ground view check (Map/DIGroundViewTest), plain C++ so SimTest checks it too.
//
// A picture of the map taken from a camera gives, per pixel, how far away the drawn scene is (its depth)
// and the colour of whatever is drawn there before light (its base colour). The sim's own ground says, for
// each pixel's ray, how far away the ground should be. Then:
//   - a HOLE is a pixel whose ray should meet the ground but where the drawn scene is much further off (the
//     sky, or ground far behind, seen through the ground): 0.9.0's estate drew sky where a tile hadn't
//     streamed in (its field copy hidden within 600 m), and baked maps between chunks of different detail;
//   - the GROUND's pixels (drawn where the ground should be) must be a real ground's colours: on average 6%
//     to 30% bright, not orange, and few near-black pixels (0.9.0's moor at 5%, bog 3%: a dark hillside;
//     the forest floor bright orange). Wet ground is darkened by the weather, so its brightness is first
//     divided by WetScale (the weather's darkening of grass and moor) before it is judged.
// Something nearer than the ground (a tree, the shed, a truck) is neither: it is in front.
//
// Frames: the sim's metres, x east, y up, z south. Plain C++17.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace DeadIronSim
{
class FEstateGround;

struct FGroundViewCamera
{
	double O[3] = {0, 0, 0};   // where it stands
	double F[3] = {1, 0, 0};   // forward, right and up (unit, square to each other)
	double R[3] = {0, 0, 1};
	double U[3] = {0, 1, 0};
	double TanHalfFov = 1.0;	 // tan of half the horizontal field of view
	int W = 320, H = 180;		 // pixels
	// The ray through pixel (Px, Py)'s middle, not unit: forward 1, so a point Depth metres ahead (along
	// forward, as a scene depth is measured) is O + Ray * Depth.
	void Ray(int Px, int Py, double Out[3]) const;
};

// Where along the unit direction D from O (metres) the ray first meets the ground (FEstateGround::Height,
// the bridges' decks included), within MaxM: -1 if it doesn't, or leaves the field first.
double GroundRayHit(const FEstateGround& G, const double O[3], const double D[3], double MaxM = 9000.0);

struct FGroundViewResult
{
	int Rays = 0;		 // pixels judged (each Stride-th both ways)
	int Valid = 0;		 // whose ray meets the ground within the field
	int Holes = 0;		 // of those, drawn much further off than the ground
	int Ground = 0;		 // drawn where the ground is (their colours judged)
	int Dark = 0;		 // of those, near black (under 2.5% bright, after WetScale)
	double Mean[3] = {0, 0, 0};   // the ground pixels' mean base colour (linear, after WetScale)
	// Where the holes are: the mean (sim x, z) of the ground their rays should have met, and the nearest of
	// those (m from the camera), so a FAILED line says where to look (0 with no holes).
	double HoleAt[2] = {0, 0};
	double HoleNear = 0;
	double Lum() const { return 0.2126 * Mean[0] + 0.7152 * Mean[1] + 0.0722 * Mean[2]; }
	// Empty when the view is right, else why not (for the test's FAILED line).
	std::string Verdict(bool bColour) const;
};

// Judges a picture. DepthM: W x H scene depths in metres (row 0 the top; anything over 1e5, the sky).
// Rgb: W x H x 3 linear base colours, or null to judge holes only. WetScale: how much the weather darkens
// the ground now (1 dry, about 0.71 soaked: ue_build_estate.py ground_look). HoleMask: when given, W x H,
// 1 where a judged pixel is a hole (for the picture the test saves).
FGroundViewResult JudgeGroundView(const FEstateGround& G, const FGroundViewCamera& Cam, const float* DepthM, const float* Rgb,
	int Stride = 2, double WetScale = 1.0, std::vector<uint8_t>* HoleMask = nullptr);

// The thresholds (Docs/Map.md "The ground view check").
namespace GroundView
{
constexpr double MaxHoleShare = 0.003;   // of the pixels whose ray meets the ground (silhouettes of crests miss a few)
constexpr double MinLum = 0.06, MaxLum = 0.30;
constexpr double DarkLum = 0.025, MaxDarkShare = 0.10;
constexpr double MaxRedOverGreen = 1.35;
constexpr int MinValid = 500;
} // namespace GroundView
} // namespace DeadIronSim
