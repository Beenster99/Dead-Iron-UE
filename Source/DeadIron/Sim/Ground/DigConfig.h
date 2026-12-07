// The dig map's tunable numbers. Plain C++17, no Unreal headers.
//
// Every default is Dead Iron's (src/config.ts `CONFIG.dig` and `CONFIG.kit.shovel` at commit 64766a9),
// in metres. The grid (`Cell`) and the step of depth (`Unit`) are part of the wire format: host and
// clients must use the same values, so change them only for everyone at once.
#pragma once

namespace DeadIronSim
{
struct FDigConfig
{
	/** The grid's spacing (m): 12.5 cm, fine enough to show a tyre's tread as a rut with walls. */
	double Cell = 0.125;
	/** One step of depth (m): depths are kept as whole steps, 0..255, so at most 51 cm. */
	double Unit = 0.002;
	/** Half the width of a tyre's tread (m): the ground under it is pressed down to the tyre's depth. */
	double Tread = 0.18;
	/**
	 * MUD PUSHED UP beside a rut: in a band `BermWidth` m wide outside the tread, ground not itself
	 * pressed is raised by up to `Berm` of the rut's depth (falling to nothing at the band's outer edge).
	 */
	double Berm = 0.3;
	double BermWidth = 0.25;
	/** At most this many 8 m tiles (8 KB each: 1000 is 8 MB, about 8 km of ruts); past it the longest untouched weathers away. */
	int MaxTiles = 1000;

	/** The shovel's stroke: a rounded patch `ShovelRadius` m across its middle, `ShovelDepth` m deep there. */
	double ShovelDepth = 0.08;
	double ShovelRadius = 0.38;

	/**
	 * WORKED GROUND (not Dead Iron's; Docs/Ground.md "Worked ground"): how churned the ground is, 0..1 on
	 * a coarser grid of `WorkCell` m, from wheels passing and spinning over it. The truck sim softens the
	 * ground by it, so a patch worked over and over (worse in rain) bogs trucks down. Off by default, so
	 * the map is Dead Iron's exactly (its golden tests); the game turns it on.
	 */
	bool bWork = false;
	double WorkCell = 1.0;
};
} // namespace DeadIronSim
