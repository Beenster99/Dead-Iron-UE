// The dig map (DigMap.h). Ported from Dead Iron's src/sim/dig.ts (commit 64766a9), rule for rule, so
// ruts come out as they do there. Where this differs from the original it says so ("Port:").
#include "Ground/DigMap.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace DeadIronSim
{
namespace
{
constexpr int N = DigTileSide;
constexpr int64_t KeyBias = 32768;

/** JavaScript's Math.round: halves go up (toward +infinity), unlike std::round. */
inline int JsRound(double V) { return static_cast<int>(std::floor(V + 0.5)); }

/** floor(a / b) for integers, b > 0. */
inline int FloorDiv(int A, int B)
{
	const int Q = A / B;
	return (A % B != 0 && A < 0) ? Q - 1 : Q;
}

} // namespace

FDigMap::FDigMap(const FDigConfig& InConfig) : Cfg(InConfig)
{
	WorkN = std::max(1, JsRound(N * Cfg.Cell / Cfg.WorkCell));
}

int64_t FDigMap::KeyOf(int TileI, int TileJ) { return (TileI + KeyBias) * 65536 + (TileJ + KeyBias); }

void FDigMap::TileOfKey(int64_t Key, int& TileI, int& TileJ)
{
	TileI = static_cast<int>(Key / 65536 - KeyBias);
	TileJ = static_cast<int>(Key % 65536 - KeyBias);
}

FDigMap::FTile* FDigMap::Find(int TileI, int TileJ) const
{
	const int64_t Key = KeyOf(TileI, TileJ);
	if (Key == LastKey) return LastTile;
	const auto It = Tiles.find(Key);
	LastKey = Key;
	LastTile = It == Tiles.end() ? nullptr : It->second.get();
	return LastTile;
}

FDigMap::FTile& FDigMap::Make(int TileI, int TileJ)
{
	const int64_t Key = KeyOf(TileI, TileJ);
	FTile* T = (Key == LastKey) ? LastTile : nullptr;
	if (!T)
	{
		auto& Slot = Tiles[Key];
		if (!Slot) Slot = std::make_unique<FTile>();
		T = Slot.get();
		LastKey = Key;
		LastTile = T;
	}
	// Port: Dead Iron skipped this when the tile came from its one-tile cache, so a tile pressed
	// continuously kept the time of its first press and could weather away while in use.
	T->LastPressed = Presses;
	return *T;
}

int FDigMap::GridOf(double X) const { return static_cast<int>(std::floor(X / Cfg.Cell)); }

int FDigMap::DepthSteps(int I, int J) const
{
	const int Ti = FloorDiv(I, N);
	const int Tj = FloorDiv(J, N);
	const FTile* T = Find(Ti, Tj);
	return T ? T->Data[(J - Tj * N) * N + (I - Ti * N)] : 0;
}

int FDigMap::BermSteps(int I, int J) const
{
	const int Ti = FloorDiv(I, N);
	const int Tj = FloorDiv(J, N);
	const FTile* T = Find(Ti, Tj);
	return T ? T->Data[DigTilePoints + (J - Tj * N) * N + (I - Ti * N)] : 0;
}

int FDigMap::Change(int I, int J) const
{
	const int Ti = FloorDiv(I, N);
	const int Tj = FloorDiv(J, N);
	const FTile* T = Find(Ti, Tj);
	if (!T) return 0;
	const int K = (J - Tj * N) * N + (I - Ti * N);
	return static_cast<int>(T->Data[DigTilePoints + K]) - static_cast<int>(T->Data[K]);
}

double FDigMap::HeightAt(double X, double Z) const
{
	if (Tiles.empty()) return 0.0;
	// (Grid point i is at (i + 0.5) x cell.)
	const double Fx = X / Cfg.Cell - 0.5;
	const double Fz = Z / Cfg.Cell - 0.5;
	const int I = static_cast<int>(std::floor(Fx));
	const int J = static_cast<int>(std::floor(Fz));
	const double U = Fx - I;
	const double V = Fz - J;
	return ((Change(I, J) * (1 - U) + Change(I + 1, J) * U) * (1 - V) + (Change(I, J + 1) * (1 - U) + Change(I + 1, J + 1) * U) * V) * Cfg.Unit;
}

double FDigMap::DepthAt(double X, double Z) const
{
	if (Tiles.empty()) return 0.0;
	const double Fx = X / Cfg.Cell - 0.5;
	const double Fz = Z / Cfg.Cell - 0.5;
	const int I = static_cast<int>(std::floor(Fx));
	const int J = static_cast<int>(std::floor(Fz));
	const double U = Fx - I;
	const double V = Fz - J;
	return ((DepthSteps(I, J) * (1 - U) + DepthSteps(I + 1, J) * U) * (1 - V) + (DepthSteps(I, J + 1) * (1 - U) + DepthSteps(I + 1, J + 1) * U) * V) * Cfg.Unit;
}

bool FDigMap::AnyIn(double X0, double Z0, double X1, double Z1) const
{
	if (Tiles.empty()) return false;
	const double Span = N * Cfg.Cell;
	const int Tj0 = static_cast<int>(std::floor(Z0 / Span - 0.5 / N));
	const int Tj1 = static_cast<int>(std::floor(Z1 / Span + 1.0 / N));
	const int Ti0 = static_cast<int>(std::floor(X0 / Span - 0.5 / N));
	const int Ti1 = static_cast<int>(std::floor(X1 / Span + 1.0 / N));
	for (int Tj = Tj0; Tj <= Tj1; ++Tj)
		for (int Ti = Ti0; Ti <= Ti1; ++Ti)
			if (Tiles.count(KeyOf(Ti, Tj))) return true;
	return false;
}

void FDigMap::SampleChange(int I0, int J0, int W, int H, float* Out) const
{
	const float Unit = static_cast<float>(Cfg.Unit);
	// Tile by tile: one lookup per tile the window crosses, then straight reads.
	for (int Tj = FloorDiv(J0, N); Tj <= FloorDiv(J0 + H - 1, N); ++Tj)
	{
		const int Ja = std::max(J0, Tj * N);
		const int Jb = std::min(J0 + H - 1, Tj * N + N - 1);
		for (int Ti = FloorDiv(I0, N); Ti <= FloorDiv(I0 + W - 1, N); ++Ti)
		{
			const int Ia = std::max(I0, Ti * N);
			const int Ib = std::min(I0 + W - 1, Ti * N + N - 1);
			const FTile* T = Find(Ti, Tj);
			for (int J = Ja; J <= Jb; ++J)
			{
				float* Row = Out + static_cast<size_t>(J - J0) * W;
				if (!T)
				{
					for (int I = Ia; I <= Ib; ++I) Row[I - I0] = 0.f;
					continue;
				}
				const uint8_t* D = T->Data.data() + (J - Tj * N) * N - Ti * N;
				const uint8_t* B = D + DigTilePoints;
				for (int I = Ia; I <= Ib; ++I) Row[I - I0] = (static_cast<int>(B[I]) - static_cast<int>(D[I])) * Unit;
			}
		}
	}
}

void FDigMap::Press(double X, double Z, double Depth)
{
	if (!(Depth > 0)) return;
	const int Units = std::min(255, JsRound(Depth / Cfg.Unit));
	if (Units <= 0) return;
	const int32_t Xc = JsRound(X * 100);
	const int32_t Zc = JsRound(Z * 100);
	++Presses;
	if (ApplyPress(Xc, Zc, Units))
	{
		FDigOp Op;
		Op.Kind = FDigOp::EKind::Press;
		Op.Xc = Xc;
		Op.Zc = Zc;
		Op.Code = static_cast<uint16_t>(Units);
		Emit(Op);
	}
	Weather();
}

void FDigMap::Emit(const FDigOp& Op)
{
	Outbox.push_back(Op);
	++OpsIssued;
}

void FDigMap::Weather()
{
	// Too many tiles: the one longest untouched weathers away.
	while (static_cast<int>(Tiles.size()) > Cfg.MaxTiles)
	{
		int64_t Oldest = 0;
		uint64_t When = std::numeric_limits<uint64_t>::max();
		for (const auto& KV : Tiles)
			if (KV.second->LastPressed < When || (KV.second->LastPressed == When && KV.first < Oldest))
			{
				When = KV.second->LastPressed;
				Oldest = KV.first;
			}
		Forget(Oldest);
		// Port: Dead Iron sent forgotten tiles in a list of their own after all the presses, so a
		// tile forgotten and pressed again in one snapshot came out missing on the clients. Here the
		// forget is an op in the same ordered stream.
		FDigOp Op;
		Op.Kind = FDigOp::EKind::Forget;
		Op.Key = Oldest;
		Emit(Op);
	}
}

void FDigMap::Spade(double X, double Z, bool bFill)
{
	const int Units = JsRound(Cfg.ShovelDepth / Cfg.Unit);
	if (Units <= 0) return;
	const int32_t Xc = JsRound(X * 100);
	const int32_t Zc = JsRound(Z * 100);
	++Presses;
	if (ApplySpade(Xc, Zc, Units, bFill))
	{
		FDigOp Op;
		Op.Kind = bFill ? FDigOp::EKind::Fill : FDigOp::EKind::Dig;
		Op.Xc = Xc;
		Op.Zc = Zc;
		Op.Code = static_cast<uint16_t>(Units);
		Emit(Op);
	}
	// Port: Dead Iron's spade never weathered; a spadeful can make a tile, so it is counted here too.
	Weather();
}

bool FDigMap::ApplyOp(const FDigOp& Op)
{
	switch (Op.Kind)
	{
	case FDigOp::EKind::Press: return ApplyPress(Op.Xc, Op.Zc, Op.Code);
	case FDigOp::EKind::Dig: return ApplySpade(Op.Xc, Op.Zc, Op.Code, false);
	case FDigOp::EKind::Fill: return ApplySpade(Op.Xc, Op.Zc, Op.Code, true);
	case FDigOp::EKind::Level: return ApplyLevel(Op.Xc, Op.Zc, Op.Code);
	case FDigOp::EKind::Work: return ApplyWork(Op.Xc, Op.Zc, Op.Code);
	case FDigOp::EKind::Settle: return ApplySettle(Op.Code);
	case FDigOp::EKind::Forget:
	{
		const bool bHad = Tiles.count(Op.Key) != 0;
		Forget(Op.Key);
		return bHad;
	}
	}
	return false;
}

bool FDigMap::ApplyPress(int32_t Xc, int32_t Zc, int Units)
{
	// Under the tread the ground goes down to the depth (and any mud pushed up there before is
	// flattened); in a band `BermWidth` wide outside it, on ground not itself pressed, mud is pushed
	// up to `Berm` of the depth at the tread's edge, falling to nothing.
	const double Cx = Xc / 100.0 / Cfg.Cell - 0.5;
	const double Cz = Zc / 100.0 / Cfg.Cell - 0.5;
	const double R = Cfg.Tread / Cfg.Cell + 1;
	const double Band = Cfg.BermWidth / Cfg.Cell;
	const double Out = R + Band;
	bool bChanged = false;
	for (int J = static_cast<int>(std::ceil(Cz - Out)); J <= static_cast<int>(std::floor(Cz + Out)); ++J)
	{
		for (int I = static_cast<int>(std::ceil(Cx - Out)); I <= static_cast<int>(std::floor(Cx + Out)); ++I)
		{
			const double Dist = std::sqrt((I - Cx) * (I - Cx) + (J - Cz) * (J - Cz));
			if (Dist > Out) continue;
			const int Down = JsRound(Units * std::min(1.0, R - Dist));
			const int Up = Dist > R ? JsRound(Units * Cfg.Berm * (1 - (Dist - R) / Band)) : 0;
			if (Down <= 0 && Up <= 0) continue;
			const int Ti = FloorDiv(I, N);
			const int Tj = FloorDiv(J, N);
			FTile& T = Make(Ti, Tj);
			const int K = (J - Tj * N) * N + (I - Ti * N);
			uint8_t& Dep = T.Data[K];
			uint8_t& Ber = T.Data[DigTilePoints + K];
			if (Down > 0)
			{
				if (Down > Dep)
				{
					Dep = static_cast<uint8_t>(Down);
					bChanged = true;
				}
				if (Ber)
				{
					Ber = 0;
					bChanged = true;
				}
			}
			else if (!Dep && Up > Ber)
			{
				Ber = static_cast<uint8_t>(Up);
				bChanged = true;
			}
		}
	}
	if (bChanged)
	{
		Touched.push_back(Xc / 100.0);
		Touched.push_back(Zc / 100.0);
	}
	return bChanged;
}

bool FDigMap::ApplySpade(int32_t Xc, int32_t Zc, int Units, bool bFill)
{
	const double Cx = Xc / 100.0 / Cfg.Cell - 0.5;
	const double Cz = Zc / 100.0 / Cfg.Cell - 0.5;
	const double R = Cfg.ShovelRadius / Cfg.Cell;
	bool bChanged = false;
	for (int J = static_cast<int>(std::ceil(Cz - R)); J <= static_cast<int>(std::floor(Cz + R)); ++J)
	{
		for (int I = static_cast<int>(std::ceil(Cx - R)); I <= static_cast<int>(std::floor(Cx + R)); ++I)
		{
			const double D = std::sqrt((I - Cx) * (I - Cx) + (J - Cz) * (J - Cz)) / R;
			// (A rounded patch: all of it at the middle, none at the edge.)
			int Amount = JsRound(Units * (1 - D * D));
			if (D >= 1 || Amount <= 0) continue;
			const int Ti = FloorDiv(I, N);
			const int Tj = FloorDiv(J, N);
			FTile& T = Make(Ti, Tj);
			const int K = (J - Tj * N) * N + (I - Ti * N);
			// What comes off first: the heap (digging) or the hollow (filling); then the other grows.
			uint8_t& First = bFill ? T.Data[K] : T.Data[DigTilePoints + K];
			uint8_t& Then = bFill ? T.Data[DigTilePoints + K] : T.Data[K];
			const int Off = std::min(static_cast<int>(First), Amount);
			First = static_cast<uint8_t>(First - Off);
			Amount -= Off;
			if (Amount > 0 && !First) Then = static_cast<uint8_t>(std::min(255, Then + Amount));
			bChanged = true;
		}
	}
	// (The drawing redraws a tread's width round each touched point: a spadeful is wider, so it is told of five.)
	if (bChanged)
	{
		const double X = Xc / 100.0;
		const double Z = Zc / 100.0;
		const double O = Cfg.ShovelRadius * 0.6;
		const double Pts[10] = {X, Z, X - O, Z, X + O, Z, X, Z - O, X, Z + O};
		Touched.insert(Touched.end(), Pts, Pts + 10);
	}
	return bChanged;
}

bool FDigMap::Level(double X, double Z, double Radius)
{
	const int32_t Xc = JsRound(X * 100);
	const int32_t Zc = JsRound(Z * 100);
	const int R = std::clamp(JsRound(Radius * 100), 1, 255);
	if (!ApplyLevel(Xc, Zc, R)) return false;
	FDigOp Op;
	Op.Kind = FDigOp::EKind::Level;
	Op.Xc = Xc;
	Op.Zc = Zc;
	Op.Code = static_cast<uint16_t>(R);
	Emit(Op);
	return true;
}

bool FDigMap::ApplyLevel(int32_t Xc, int32_t Zc, int RadiusCm)
{
	// Every point within the blade's reach back to the survey: no depth pressed, no mud pushed up. Only
	// tiles there are already (where nothing was ever pressed there is nothing to level).
	const double Cx = Xc / 100.0 / Cfg.Cell - 0.5;
	const double Cz = Zc / 100.0 / Cfg.Cell - 0.5;
	const double R = RadiusCm / 100.0 / Cfg.Cell;
	bool bChanged = false;
	for (int J = static_cast<int>(std::ceil(Cz - R)); J <= static_cast<int>(std::floor(Cz + R)); ++J)
	{
		for (int I = static_cast<int>(std::ceil(Cx - R)); I <= static_cast<int>(std::floor(Cx + R)); ++I)
		{
			if ((I - Cx) * (I - Cx) + (J - Cz) * (J - Cz) > R * R) continue;
			const int Ti = FloorDiv(I, N);
			const int Tj = FloorDiv(J, N);
			FTile* T = Find(Ti, Tj);
			if (!T) continue;
			const int K = (J - Tj * N) * N + (I - Ti * N);
			if (T->Data[K] || T->Data[DigTilePoints + K])
			{
				T->Data[K] = 0;
				T->Data[DigTilePoints + K] = 0;
				bChanged = true;
			}
		}
	}
	if (bChanged)
	{
		const double X = Xc / 100.0;
		const double Z = Zc / 100.0;
		const double O = RadiusCm / 100.0 * 0.6;
		const double Pts[10] = {X, Z, X - O, Z, X + O, Z, X, Z - O, X, Z + O};
		Touched.insert(Touched.end(), Pts, Pts + 10);
	}
	return bChanged;
}

void FDigMap::Forget(int64_t Key)
{
	if (!Tiles.erase(Key)) return;
	LastKey = INT64_MIN;
	LastTile = nullptr;
	bWiped = true;
}

void FDigMap::Clear()
{
	Tiles.clear();
	LastKey = INT64_MIN;
	LastTile = nullptr;
	Outbox.clear();
	Touched.clear();
	++Epoch;
	bWiped = true;
}

std::vector<int64_t> FDigMap::Keys() const
{
	std::vector<int64_t> Out;
	Out.reserve(Tiles.size());
	for (const auto& KV : Tiles) Out.push_back(KV.first);
	return Out;
}

const uint8_t* FDigMap::TileData(int64_t Key) const
{
	const auto It = Tiles.find(Key);
	return It == Tiles.end() ? nullptr : It->second->Data.data();
}

void FDigMap::LoadTile(int64_t Key, const uint8_t* Data8192)
{
	auto& Slot = Tiles[Key];
	if (!Slot) Slot = std::make_unique<FTile>();
	std::copy(Data8192, Data8192 + 2 * DigTilePoints, Slot->Data.begin());
	Slot->LastPressed = Presses;
	LastKey = INT64_MIN;
	LastTile = nullptr;
	bWiped = true;
}

// ---- Worked ground (not Dead Iron's) ---------------------------------------------------------------
// Work cells are WorkCell m squares, WorkN x WorkN to a dig tile, kept in the tile (so a tile that
// weathers away takes its work with it). The level (0..255) is what every machine shares; the host keeps
// a finer count behind it so small amounts add up, and sends a cell only when its level changes.

FDigMap::FTile* FDigMap::WorkTile(int Wi, int Wj, int& K, bool bMake)
{
	const int Ti = FloorDiv(Wi, WorkN), Tj = FloorDiv(Wj, WorkN);
	FTile* T = bMake ? &Make(Ti, Tj) : Find(Ti, Tj);
	if (!T) return nullptr;
	if (T->Work.empty())
	{
		T->Work.assign(size_t(WorkN) * WorkN, 0);
		T->WorkHost.assign(size_t(WorkN) * WorkN, 0.0f);
	}
	K = (Wj - Tj * WorkN) * WorkN + (Wi - Ti * WorkN);
	return T;
}

int FDigMap::WorkLevel(int Wi, int Wj) const
{
	const FTile* T = Find(FloorDiv(Wi, WorkN), FloorDiv(Wj, WorkN));
	if (!T || T->Work.empty()) return 0;
	return T->Work[size_t((Wj - FloorDiv(Wj, WorkN) * WorkN) * WorkN + (Wi - FloorDiv(Wi, WorkN) * WorkN))];
}

double FDigMap::Worked(double X, double Z) const
{
	if (!Cfg.bWork || Tiles.empty()) return 0;
	// Blended between the cells' middles.
	const double Fx = X / Cfg.WorkCell - 0.5, Fz = Z / Cfg.WorkCell - 0.5;
	const int I = static_cast<int>(std::floor(Fx)), J = static_cast<int>(std::floor(Fz));
	const double U = Fx - I, V = Fz - J;
	const double A = WorkLevel(I, J), B = WorkLevel(I + 1, J), C = WorkLevel(I, J + 1), D = WorkLevel(I + 1, J + 1);
	return ((A * (1 - U) + B * U) * (1 - V) + (C * (1 - U) + D * U) * V) / 255.0;
}

void FDigMap::Work(double X, double Z, double Amount)
{
	if (!Cfg.bWork || !(Amount > 0)) return;
	const int Wi = static_cast<int>(std::floor(X / Cfg.WorkCell)), Wj = static_cast<int>(std::floor(Z / Cfg.WorkCell));
	int K = 0;
	FTile* T = WorkTile(Wi, Wj, K, true);
	float& Host = T->WorkHost[size_t(K)];
	Host = static_cast<float>(std::min(1.0, Host + Amount));
	const int Level = std::min(255, static_cast<int>(Host * 255.0f));
	if (Level == T->Work[size_t(K)]) return;
	T->Work[size_t(K)] = static_cast<uint8_t>(Level);
	FDigOp Op;
	Op.Kind = FDigOp::EKind::Work;
	Op.Xc = JsRound((Wi + 0.5) * Cfg.WorkCell * 100);
	Op.Zc = JsRound((Wj + 0.5) * Cfg.WorkCell * 100);
	Op.Code = static_cast<uint16_t>(Level);
	Emit(Op);
	TouchWork(Op.Xc, Op.Zc);
	Weather();
}

void FDigMap::TouchWork(int32_t Xc, int32_t Zc)
{
	// (The drawing shades worked ground a little darker: its look round the cell is read again.)
	const double X = Xc / 100.0, Z = Zc / 100.0, O = Cfg.WorkCell * 0.5;
	const double Pts[10] = {X, Z, X - O, Z - O, X + O, Z - O, X - O, Z + O, X + O, Z + O};
	Touched.insert(Touched.end(), Pts, Pts + 10);
}

bool FDigMap::ApplyWork(int32_t Xc, int32_t Zc, int Level)
{
	const int Wi = static_cast<int>(std::floor(Xc / (Cfg.WorkCell * 100))), Wj = static_cast<int>(std::floor(Zc / (Cfg.WorkCell * 100)));
	int K = 0;
	FTile* T = WorkTile(Wi, Wj, K, true);
	const uint8_t L = static_cast<uint8_t>(std::clamp(Level, 0, 255));
	T->WorkHost[size_t(K)] = L / 255.0f;
	if (T->Work[size_t(K)] == L) return false;
	T->Work[size_t(K)] = L;
	TouchWork(Xc, Zc);
	return true;
}

void FDigMap::Settle(int Steps)
{
	if (!Cfg.bWork || Steps <= 0) return;
	Steps = std::min(Steps, 255);
	if (!ApplySettle(Steps)) return;
	FDigOp Op;
	Op.Kind = FDigOp::EKind::Settle;
	Op.Code = static_cast<uint16_t>(Steps);
	Emit(Op);
}

bool FDigMap::ApplySettle(int Steps)
{
	bool bAny = false;
	for (auto& KV : Tiles)
	{
		FTile& T = *KV.second;
		for (size_t K = 0; K < T.Work.size(); ++K)
		{
			if (!T.Work[K]) continue;
			bAny = true;
			T.Work[K] = static_cast<uint8_t>(std::max(0, T.Work[K] - Steps));
			// (The host's finer count drops with it: the same level on every machine.)
			T.WorkHost[K] = T.Work[K] / 255.0f;
		}
	}
	return bAny;
}

const uint8_t* FDigMap::WorkData(int64_t Key) const
{
	const auto It = Tiles.find(Key);
	return It == Tiles.end() || It->second->Work.empty() ? nullptr : It->second->Work.data();
}

void FDigMap::LoadWork(int64_t Key, const uint8_t* Data)
{
	auto& Slot = Tiles[Key];
	if (!Slot) Slot = std::make_unique<FTile>();
	Slot->Work.assign(Data, Data + size_t(WorkN) * WorkN);
	Slot->WorkHost.resize(Slot->Work.size());
	for (size_t K = 0; K < Slot->Work.size(); ++K) Slot->WorkHost[K] = Slot->Work[K] / 255.0f;
	LastKey = INT64_MIN;
	LastTile = nullptr;
}
} // namespace DeadIronSim
