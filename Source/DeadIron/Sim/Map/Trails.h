// THE MAP'S TRAILS (motorbikes plan stage M5, Docs/Trails.md). Plain C++17.
//
// A map pack's Trails/trails.json (Tools/map/make_trails.py, on the estate and every baked map): OpenStreetMap's
// footpaths and bridleways and the rule-made sheep trails over the open hill, the places they cross burns (a ford,
// stepping stones or a footbridge, with the water's depth, its bed and its current), and jumps (an earth lip built
// on a burn's bank, or a natural bank, peat hag, rock step or quarry lip).
//
// How a trail feels to a wheel is the ground's: the trail is stamped into the ground types (15 path, 16 rocky path,
// Types/ground_types.json), a built lip is in the ground's heights, a rocky path's stones are rocks a wheel climbs.
// This is the rest: where the lines are, for the paper map, a bike's riding (the line ahead, the jump coming up),
// a race's route and the recce.
//
// Sim metres, x east, z south; yaw radians from north (-z), clockwise.
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace DeadIronSim
{
struct Json;

class FTrails
{
public:
	enum class EKind : uint8_t { Sheep, Path, Footway, Bridleway, Cycleway, Steps };
	static EKind KindByName(const std::string& Name);
	static const char* KindName(EKind K);

	struct FTrail
	{
		int Id = 0;
		EKind Kind = EKind::Sheep;
		bool bMapped = false;     // from OpenStreetMap (else made by the rules)
		std::string Name;
		double Width = 0.5;       // m
		std::vector<double> X, Z, Y, Rocky;   // per point (about every 2 m); Rocky 0..1
		double Length = 0;        // m
	};
	enum class ECrossing : uint8_t { Ford, Stones, Footbridge };
	struct FCrossing
	{
		double X = 0, Z = 0, Yaw = 0;
		int Trail = -1;
		ECrossing Kind = ECrossing::Ford;
		double Depth = 0, Width = 0, Gap = 0, Current = 0, Water = 0;
		std::string Bed;          // stones, gravel, mud
		int Jump = -1;            // index into Jumps, or -1
	};
	struct FJump
	{
		std::string Kind;         // burn (built), bank, hag, rockstep, quarry
		bool bBuilt = false;
		double X = 0, Z = 0, Yaw = 0;
		double Lip = 0;           // m: a built lip's height over the bank, a natural drop's fall
		double Face = 0;          // degrees up from level at the lip
		double Gap = 0;           // m to clear
		double LandX = 0, LandZ = 0;
		double Speed = 0;         // m/s that clears it (0: not worked out)
		int Trail = -1;
	};

	/** Reads a pack's trails.json. False (and nothing) if it doesn't read. */
	bool Load(const std::string& Path, std::string* Error = nullptr);
	bool Read(const Json& J, std::string* Error = nullptr);
	void Reset();
	bool Empty() const { return Trails.empty(); }

	const std::vector<FTrail>& All() const { return Trails; }
	const std::vector<FCrossing>& Crossings() const { return Cross; }
	const std::vector<FJump>& Jumps() const { return Jmp; }

	struct FHit
	{
		int Trail = -1, Seg = -1;
		double T = 0;             // along the segment 0..1
		double Dist = 1e18;       // m from the line
		double X = 0, Z = 0;      // the nearest point on the line
		double Yaw = 0;           // the line's heading there (either way along it)
		double Rocky = 0;
	};
	/** The nearest trail within Reach m of (X, Z). */
	bool Nearest(double X, double Z, double Reach, FHit& Out) const;
	/** On a trail's worn line (within its half width, plus Slack m). */
	bool On(double X, double Z, double Slack = 0.0, FHit* Out = nullptr) const;
	/** The nearest jump within Reach m whose take-off faces within MaxTurn radians of Yaw (-1: none). */
	int JumpAhead(double X, double Z, double Yaw, double Reach, double MaxTurn = 0.6) const;

	double TotalLength(bool bMappedOnly = false) const;

private:
	std::vector<FTrail> Trails;
	std::vector<FCrossing> Cross;
	std::vector<FJump> Jmp;
	// Segments by 32 m cell.
	static constexpr double CellM = 32.0;
	std::unordered_map<int64_t, std::vector<std::pair<int, int>>> Grid;
	static int64_t Key(int I, int J) { return (int64_t(I) << 32) ^ int64_t(uint32_t(J)); }
	void Index();
};
} // namespace DeadIronSim
