// THE DIG MAP OVER THE WIRE. Plain C++17, no Unreal headers.
//
// The host owns the map (DigMap.h). Two kinds of message carry it to the clients, both plain bytes the
// Unreal side sends as reliable RPCs on one actor (so they arrive in order):
//
//   DELTA     each net tick: the ops in the host's Outbox, in order (presses, spadefuls, tiles
//             forgotten), each numbered in one stream that never restarts. A press along a rut is a
//             few centimetres from the last, so positions go as differences in variable-length
//             integers: about 4 bytes an op, against Dead Iron's ~20 as JSON numbers.
//   SNAPSHOT  once, to a player who joins: every tile, its empty runs squeezed out (a tile of ruts is
//             mostly zeros), split into chunks of at most a set size so no one RPC is too big. It
//             carries the stream number it is up to; the receiver drops ops before that and holds back
//             deltas that come while its chunks are still arriving.
//
// Every message starts with the map's Epoch: a delta from a newer epoch (the host started a new game)
// wipes the copy first, as Dead Iron's `digEpoch` did.
//
// Byte layout (little-endian, "var" = LEB128 unsigned, "zig" = zig-zag then LEB128):
//   delta:    u8 'D', u8 version, var epoch, var firstSeq, var count, ops...
//             op: u8 kind; Press/Dig/Fill (and the rest, Wear's position 0): zig dXc, zig dZc (from the previous positioned op in this
//             message, the first from 0), var code; Forget: zig key
//   snapshot: u8 'S', u8 version, var epoch, var wear level, var seq, var chunkIndex, var chunkCount, var tiles,
//             tiles...; tile: zig key, then runs until 8192 bytes are covered: var zeros, var literal
//             count, literal bytes
#pragma once

#include "Ground/DigMap.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace DeadIronSim
{
namespace DigWire
{
constexpr uint8_t Version = 4; // 2: worked ground (Work/Settle ops, a tile's work cells in the snapshot); 3: deep mud (16-bit steps, Plough/Slump ops); 4: worn ways (Wear op, the wear level in the snapshot)

/** Encodes the host's Outbox as one delta and empties it. Empty result: nothing to send. */
std::vector<uint8_t> TakeDelta(FDigMap& Host);

/** Encodes the whole map for a joining player, in chunks of at most `MaxChunkBytes` (a tile alone may exceed it slightly). Never empty: an empty map is one chunk. */
std::vector<std::vector<uint8_t>> EncodeSnapshot(const FDigMap& Host, size_t MaxChunkBytes = 32 * 1024);

/** Byte size of a tile's data once squeezed (for tests and the budget). */
size_t SqueezedSize(const uint16_t* Steps);
} // namespace DigWire

/** A client's side: keeps its copy of the map in step with the host's messages. */
class FDigReceiver
{
public:
	explicit FDigReceiver(FDigMap& InMap) : Map(InMap) {}

	/** Takes one snapshot chunk. Returns false if the bytes are malformed (the copy is then left as it was mid-load: ask for the map again). */
	bool OnSnapshot(const uint8_t* Data, size_t Size);

	/** Takes one delta. Held back while a snapshot is arriving. Returns false if malformed or if ops are missing (see NeedsMap). */
	bool OnDelta(const uint8_t* Data, size_t Size);

	bool OnSnapshot(const std::vector<uint8_t>& B) { return OnSnapshot(B.data(), B.size()); }
	bool OnDelta(const std::vector<uint8_t>& B) { return OnDelta(B.data(), B.size()); }

	/** Whether the whole map has arrived (deltas are then applied as they come). */
	bool Ready() const { return bReady; }

	/** Set when a delta skips ops it never had: the copy is wrong until a new snapshot arrives. Ask the host for one. */
	bool NeedsMap() const { return bNeedsMap; }

	/** The next op number it expects. */
	uint64_t NextSeq() const { return Next; }

private:
	bool ApplyDelta(const uint8_t* Data, size_t Size);

	FDigMap& Map;
	uint64_t Next = 0;
	bool bReady = false;
	bool bLoading = false;
	bool bNeedsMap = false;
	uint64_t ChunksLeft = 0;
	uint32_t LoadingEpoch = 0;
	std::vector<std::vector<uint8_t>> HeldDeltas;
};
} // namespace DeadIronSim
