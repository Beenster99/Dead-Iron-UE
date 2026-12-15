// The dig map over the wire (DigWire.h).
#include "Ground/DigWire.h"

#include <algorithm>
#include <array>

namespace DeadIronSim
{
namespace
{
// A tile on the wire: its 8192 steps' low bytes, then their high bytes (all but deep mud's are zero), squeezed.
constexpr int TileBytes = 4 * DigTilePoints;

struct FWriter
{
	std::vector<uint8_t> B;
	void U8(uint8_t V) { B.push_back(V); }
	void Var(uint64_t V)
	{
		while (V >= 0x80)
		{
			B.push_back(static_cast<uint8_t>(V | 0x80));
			V >>= 7;
		}
		B.push_back(static_cast<uint8_t>(V));
	}
	void Zig(int64_t V) { Var((static_cast<uint64_t>(V) << 1) ^ static_cast<uint64_t>(V >> 63)); }
	void Bytes(const uint8_t* P, size_t N) { B.insert(B.end(), P, P + N); }
};

struct FReader
{
	const uint8_t* P;
	const uint8_t* End;
	bool bOk = true;
	uint8_t U8()
	{
		if (P >= End) return Fail(), 0;
		return *P++;
	}
	uint64_t Var()
	{
		uint64_t V = 0;
		for (int Shift = 0; Shift < 64; Shift += 7)
		{
			if (P >= End) return Fail(), 0;
			const uint8_t C = *P++;
			V |= static_cast<uint64_t>(C & 0x7f) << Shift;
			if (!(C & 0x80)) return V;
		}
		return Fail(), 0;
	}
	int64_t Zig()
	{
		const uint64_t V = Var();
		return static_cast<int64_t>(V >> 1) ^ -static_cast<int64_t>(V & 1);
	}
	void Fail() { bOk = false; P = End; }
};

void WriteTile(FWriter& W, const uint16_t* Steps)
{
	std::array<uint8_t, TileBytes> Buf;
	for (int K = 0; K < 2 * DigTilePoints; ++K)
	{
		Buf[size_t(K)] = static_cast<uint8_t>(Steps[K] & 255);
		Buf[size_t(K + 2 * DigTilePoints)] = static_cast<uint8_t>(Steps[K] >> 8);
	}
	const uint8_t* D = Buf.data();
	int K = 0;
	while (K < TileBytes)
	{
		int Zeros = 0;
		while (K + Zeros < TileBytes && D[K + Zeros] == 0) ++Zeros;
		K += Zeros;
		// A literal run ends at two zeros in a row (one zero is cheaper kept in the literal).
		int Lit = 0;
		while (K + Lit < TileBytes && !(D[K + Lit] == 0 && (K + Lit + 1 >= TileBytes || D[K + Lit + 1] == 0))) ++Lit;
		W.Var(static_cast<uint64_t>(Zeros));
		W.Var(static_cast<uint64_t>(Lit));
		W.Bytes(D + K, static_cast<size_t>(Lit));
		K += Lit;
	}
}

bool ReadBytes(FReader& R, uint8_t* D);

bool ReadTile(FReader& R, uint16_t* Steps)
{
	std::array<uint8_t, TileBytes> Buf;
	if (!ReadBytes(R, Buf.data())) return false;
	for (int K = 0; K < 2 * DigTilePoints; ++K) Steps[K] = static_cast<uint16_t>(Buf[size_t(K)] | (Buf[size_t(K + 2 * DigTilePoints)] << 8));
	return true;
}

bool ReadBytes(FReader& R, uint8_t* D)
{
	int K = 0;
	while (K < TileBytes && R.bOk)
	{
		const uint64_t Zeros = R.Var();
		const uint64_t Lit = R.Var();
		if (!R.bOk || Zeros > static_cast<uint64_t>(TileBytes - K)) return false;
		std::fill(D + K, D + K + Zeros, 0);
		K += static_cast<int>(Zeros);
		if (Lit > static_cast<uint64_t>(TileBytes - K) || Lit > static_cast<uint64_t>(R.End - R.P)) return false;
		std::copy(R.P, R.P + Lit, D + K);
		R.P += Lit;
		K += static_cast<int>(Lit);
	}
	return R.bOk && K == TileBytes;
}
} // namespace

namespace DigWire
{
std::vector<uint8_t> TakeDelta(FDigMap& Host)
{
	if (Host.Outbox.empty()) return {};
	FWriter W;
	W.U8('D');
	W.U8(Version);
	W.Var(Host.Epoch);
	W.Var(Host.OpsIssued - Host.Outbox.size());
	W.Var(Host.Outbox.size());
	int64_t Px = 0, Pz = 0;
	for (const FDigOp& Op : Host.Outbox)
	{
		W.U8(static_cast<uint8_t>(Op.Kind));
		if (Op.Kind == FDigOp::EKind::Forget)
		{
			W.Zig(Op.Key);
			continue;
		}
		if (Op.Kind == FDigOp::EKind::Slump)
		{
			W.Zig(Op.Key);
			W.Var(Op.Code);
			continue;
		}
		W.Zig(Op.Xc - Px);
		W.Zig(Op.Zc - Pz);
		W.Var(Op.Code);
		if (Op.Kind == FDigOp::EKind::Plough) W.Var(static_cast<uint64_t>(Op.Key));
		Px = Op.Xc;
		Pz = Op.Zc;
	}
	Host.Outbox.clear();
	return std::move(W.B);
}

std::vector<std::vector<uint8_t>> EncodeSnapshot(const FDigMap& Host, size_t MaxChunkBytes)
{
	// Squeeze every tile first, then deal them into chunks.
	std::vector<int64_t> Keys = Host.Keys();
	std::sort(Keys.begin(), Keys.end());
	std::vector<std::vector<uint8_t>> Bodies;
	std::vector<size_t> Counts;
	FWriter Body;
	size_t Count = 0;
	for (const int64_t Key : Keys)
	{
		FWriter T;
		T.Zig(Key);
		WriteTile(T, Host.TileData(Key));
		// Its work cells (worked ground): 0 if none, else their count and the levels.
		const uint8_t* Work = Host.WorkData(Key);
		const int WorkCount = Host.WorkSide() * Host.WorkSide();
		const bool bWorked = Work && std::any_of(Work, Work + WorkCount, [](uint8_t V) { return V != 0; });
		T.Var(bWorked ? uint64_t(WorkCount) : 0);
		if (bWorked) T.Bytes(Work, size_t(WorkCount));
		if (Count && Body.B.size() + T.B.size() > MaxChunkBytes)
		{
			Bodies.push_back(std::move(Body.B));
			Counts.push_back(Count);
			Body.B.clear();
			Count = 0;
		}
		Body.Bytes(T.B.data(), T.B.size());
		++Count;
	}
	Bodies.push_back(std::move(Body.B));
	Counts.push_back(Count);

	std::vector<std::vector<uint8_t>> Out;
	for (size_t C = 0; C < Bodies.size(); ++C)
	{
		FWriter W;
		W.U8('S');
		W.U8(Version);
		W.Var(Host.Epoch);
		W.Var(static_cast<uint64_t>(Host.WornWet()));
		// Every op issued so far is already in the tiles, those still in the outbox too: the receiver
		// skips them when their delta comes.
		W.Var(Host.OpsIssued);
		W.Var(C);
		W.Var(Bodies.size());
		W.Var(Counts[C]);
		W.Bytes(Bodies[C].data(), Bodies[C].size());
		Out.push_back(std::move(W.B));
	}
	return Out;
}

size_t SqueezedSize(const uint16_t* Steps)
{
	FWriter W;
	WriteTile(W, Steps);
	return W.B.size();
}
} // namespace DigWire

bool FDigReceiver::OnSnapshot(const uint8_t* Data, size_t Size)
{
	FReader R{Data, Data + Size};
	if (R.U8() != 'S' || R.U8() != DigWire::Version) return false;
	const uint32_t Epoch = static_cast<uint32_t>(R.Var());
	const uint64_t Wear = R.Var();
	const uint64_t Seq = R.Var();
	const uint64_t Index = R.Var();
	const uint64_t Chunks = R.Var();
	const uint64_t Tiles = R.Var();
	if (!R.bOk || Chunks == 0 || Index >= Chunks || Wear >= uint64_t(IWornGround::Levels)) return false;
	if (Index == 0)
	{
		// A new load: the copy starts again from nothing.
		Map.Clear();
		Map.Epoch = Epoch;
		Map.LoadWornWet(static_cast<int>(Wear));
		LoadingEpoch = Epoch;
		Next = Seq;
		bLoading = true;
		bReady = false;
		ChunksLeft = Chunks;
		// (Deltas held from before this load are kept: those older than `Seq` are skipped when replayed.)
		bNeedsMap = false;
	}
	else if (!bLoading || Epoch != LoadingEpoch)
		return false;
	std::vector<uint16_t> Tile(2 * DigTilePoints);
	for (uint64_t T = 0; T < Tiles; ++T)
	{
		const int64_t Key = R.Zig();
		if (!R.bOk || !ReadTile(R, Tile.data())) return false;
		Map.LoadTile(Key, Tile.data());
		const uint64_t WorkCount = R.Var();
		if (!R.bOk) return false;
		if (WorkCount)
		{
			if (WorkCount != uint64_t(Map.WorkSide()) * Map.WorkSide() || size_t(R.End - R.P) < WorkCount) return false;
			Map.LoadWork(Key, R.P);
			R.P += WorkCount;
		}
	}
	if (!R.bOk || R.P != R.End) return false;
	if (--ChunksLeft == 0)
	{
		bLoading = false;
		bReady = true;
		std::vector<std::vector<uint8_t>> Held;
		Held.swap(HeldDeltas);
		for (const auto& D : Held)
			if (!ApplyDelta(D.data(), D.size())) return false;
	}
	return true;
}

bool FDigReceiver::OnDelta(const uint8_t* Data, size_t Size)
{
	if (!bReady)
	{
		// Before the map (or while it arrives) a delta waits for it.
		HeldDeltas.emplace_back(Data, Data + Size);
		return true;
	}
	return ApplyDelta(Data, Size);
}

bool FDigReceiver::ApplyDelta(const uint8_t* Data, size_t Size)
{
	FReader R{Data, Data + Size};
	if (R.U8() != 'D' || R.U8() != DigWire::Version) return false;
	const uint32_t Epoch = static_cast<uint32_t>(R.Var());
	uint64_t Seq = R.Var();
	const uint64_t Count = R.Var();
	if (!R.bOk) return false;
	if (Epoch < Map.Epoch) return true; // from a game already over (held from before a load): nothing to do
	if (Epoch != Map.Epoch)
	{
		// The host has started a new game: the ground as surveyed again (its ops before the wipe
		// were dropped with it, so the numbers jump).
		Map.Clear();
		Map.Epoch = Epoch;
		Next = Seq;
	}
	else if (Seq > Next)
	{
		// Ops went missing (a message lost or sent before this copy was listening): the copy can't
		// be trusted. Ask the host for the whole map again.
		bNeedsMap = true;
		return false;
	}
	int64_t Px = 0, Pz = 0;
	for (uint64_t K = 0; K < Count; ++K, ++Seq)
	{
		FDigOp Op;
		const uint8_t Kind = R.U8();
		if (Kind > static_cast<uint8_t>(FDigOp::EKind::Wear)) return false;
		Op.Kind = static_cast<FDigOp::EKind>(Kind);
		if (Op.Kind == FDigOp::EKind::Forget)
			Op.Key = R.Zig();
		else if (Op.Kind == FDigOp::EKind::Slump)
		{
			Op.Key = R.Zig();
			const uint64_t Code = R.Var();
			if (Code > 65535) return false;
			Op.Code = static_cast<uint16_t>(Code);
		}
		else
		{
			Px += R.Zig();
			Pz += R.Zig();
			const uint64_t Code = R.Var();
			if (Code > 65535 || (Code > 255 && Op.Kind != FDigOp::EKind::Press && Op.Kind != FDigOp::EKind::Plough)) return false;
			Op.Xc = static_cast<int32_t>(Px);
			Op.Zc = static_cast<int32_t>(Pz);
			Op.Code = static_cast<uint16_t>(Code);
			if (Op.Kind == FDigOp::EKind::Plough)
			{
				const uint64_t Packed = R.Var();
				if (Packed > 0xFFFFFFFFull) return false;
				Op.Key = static_cast<int64_t>(Packed);
			}
		}
		if (!R.bOk) return false;
		// (Already in the snapshot it loaded: skipped.)
		if (Seq < Next) continue;
		Map.ApplyOp(Op);
		Next = Seq + 1;
	}
	return R.bOk && R.P == R.End;
}
} // namespace DeadIronSim
