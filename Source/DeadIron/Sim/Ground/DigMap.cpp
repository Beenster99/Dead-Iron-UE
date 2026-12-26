// The dig map (DigMap.h). Ported from Dead Iron's src/sim/dig.ts (commit 64766a9), rule for rule, so
// ruts come out as they do there. Where this differs from the original it says so ("Port:").
#include "Ground/DigMap.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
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

constexpr double TwoPi = 6.283185307179586;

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
		if (!Slot)
		{
			Slot = std::make_unique<FTile>();
			// (Not Dead Iron's: a new tile starts as the worn ground, its ways' old ruts in it.)
			Seed(*Slot, TileI, TileJ);
		}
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
	return T ? T->Data[(J - Tj * N) * N + (I - Ti * N)] : (WornPtr ? std::max(0, -WornSteps(I, J, WornLevel)) : 0);
}

int FDigMap::BermSteps(int I, int J) const
{
	const int Ti = FloorDiv(I, N);
	const int Tj = FloorDiv(J, N);
	const FTile* T = Find(Ti, Tj);
	return T ? T->Data[DigTilePoints + (J - Tj * N) * N + (I - Ti * N)] : (WornPtr ? std::max(0, WornSteps(I, J, WornLevel)) : 0);
}

int FDigMap::Change(int I, int J) const
{
	const int Ti = FloorDiv(I, N);
	const int Tj = FloorDiv(J, N);
	const FTile* T = Find(Ti, Tj);
	if (!T) return WornPtr ? WornSteps(I, J, WornLevel) : 0;
	const int K = (J - Tj * N) * N + (I - Ti * N);
	return static_cast<int>(T->Data[DigTilePoints + K]) - static_cast<int>(T->Data[K]);
}

double FDigMap::HeightAt(double X, double Z) const
{
	if (Tiles.empty() && !WornPtr) return 0.0;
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
	if (Tiles.empty() && !WornPtr) return 0.0;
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
	if (WornPtr && WornPtr->AnyIn(X0, Z0, X1, Z1)) return true;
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

void FDigMap::SampleChange(int I0, int J0, int W, int H, float* Out, int* OutDepthSteps) const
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
				const size_t Offset = static_cast<size_t>(J - J0) * W;
				float* Row = Out + Offset;
				int* Depth = OutDepthSteps ? OutDepthSteps + Offset : nullptr;
				if (!T)
				{
					// (Untouched: the worn ground, where a way crosses this tile.)
					const bool bWorn = WornPtr && WornPtr->AnyIn(Ia * Cfg.Cell, J * Cfg.Cell, (Ib + 1) * Cfg.Cell, (J + 1) * Cfg.Cell);
					for (int I = Ia; I <= Ib; ++I)
					{
						const int Steps = bWorn ? WornSteps(I, J, WornLevel) : 0;
						Row[I - I0] = Steps * Unit;
						if (Depth) Depth[I - I0] = std::max(0, -Steps);
					}
					continue;
				}
				const uint16_t* D = T->Data.data() + (J - Tj * N) * N;
				const uint16_t* B = D + DigTilePoints;
				for (int I = Ia; I <= Ib; ++I)
				{
					const int K = I - Ti * N;
					Row[I - I0] = (static_cast<int>(B[K]) - static_cast<int>(D[K])) * Unit;
					if (Depth) Depth[I - I0] = D[K];
				}
			}
		}
	}
}

void FDigMap::Press(double X, double Z, double Depth)
{
	if (!(Depth > 0)) return;
	const int Units = std::min(Cfg.MaxSteps, JsRound(Depth / Cfg.Unit));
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
	case FDigOp::EKind::Plough: return ApplyPlough(Op.Xc, Op.Zc, Op.Code, Op.Key);
	case FDigOp::EKind::Slump: return ApplySlump(Op.Key, Op.Code & 255, Op.Code >> 8);
	case FDigOp::EKind::Wear: return ApplyWear(std::clamp(static_cast<int>(Op.Code), 0, IWornGround::Levels - 1));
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
			uint16_t& Dep = T.Data[K];
			uint16_t& Ber = T.Data[DigTilePoints + K];
			if (Down > 0)
			{
				if (Down > Dep)
				{
					Dep = static_cast<uint16_t>(Down);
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
				Ber = static_cast<uint16_t>(Up);
				bChanged = true;
			}
		}
	}
	if (bChanged)
	{
		Touched.push_back(Xc / 100.0);
		Touched.push_back(Zc / 100.0);
		Changed(Xc, Zc, Cfg.Tread + Cfg.BermWidth + Cfg.Cell);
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
			uint16_t& First = bFill ? T.Data[K] : T.Data[DigTilePoints + K];
			uint16_t& Then = bFill ? T.Data[DigTilePoints + K] : T.Data[K];
			const int Off = std::min(static_cast<int>(First), Amount);
			First = static_cast<uint16_t>(First - Off);
			Amount -= Off;
			if (Amount > 0 && !First) Then = static_cast<uint16_t>(std::min(Cfg.MaxSteps, Then + Amount));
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
		Changed(Xc, Zc, Cfg.ShovelRadius + Cfg.Cell);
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
		Changed(Xc, Zc, RadiusCm / 100.0 + Cfg.Cell);
	}
	return bChanged;
}

void FDigMap::Forget(int64_t Key)
{
	if (!Tiles.erase(Key)) return;
	LastKey = INT64_MIN;
	LastTile = nullptr;
	// The drawing redraws only this tile (and its edges), in its own time; the dug-ground collision rebuilds.
	int Ti = 0, Tj = 0;
	TileOfKey(Key, Ti, Tj);
	AddRedraw(Ti, Tj);
	WipeRev = ++Rev;
}

void FDigMap::AddRedraw(int Ti, int Tj)
{
	const double Span = N * Cfg.Cell;
	const double Pts[4] = {Ti * Span - Cfg.Cell, Tj * Span - Cfg.Cell, (Ti + 1) * Span + Cfg.Cell, (Tj + 1) * Span + Cfg.Cell};
	Redraw.insert(Redraw.end(), Pts, Pts + 4);
}

// ---- Worn ways (not Dead Iron's; WornGround.h, Docs/Ground.md "Worn ways") ------------------------------
// The worn ground is read at the grid's own points, in whole steps, so a tile seeded from it and ground read
// straight from it agree point for point, and so do every machine's copies.

int FDigMap::WornSteps(int I, int J, int Level) const
{
	if (!WornPtr) return 0;
	const double W = WornPtr->Change((I + 0.5) * Cfg.Cell, (J + 0.5) * Cfg.Cell, Level);
	return std::clamp(JsRound(W / Cfg.Unit), -Cfg.MaxSteps, Cfg.MaxSteps);
}

void FDigMap::Seed(FTile& T, int TileI, int TileJ) const
{
	if (!WornPtr) return;
	const double Span = N * Cfg.Cell;
	if (!WornPtr->AnyIn(TileI * Span, TileJ * Span, (TileI + 1) * Span, (TileJ + 1) * Span)) return;
	for (int J = 0; J < N; ++J)
		for (int I = 0; I < N; ++I)
		{
			const int W = WornSteps(TileI * N + I, TileJ * N + J, WornLevel);
			T.Data[J * N + I] = static_cast<uint16_t>(std::max(0, -W));
			T.Data[DigTilePoints + J * N + I] = static_cast<uint16_t>(std::max(0, W));
		}
}

void FDigMap::SetWorn(const IWornGround* InWorn)
{
	WornPtr = InWorn;
	LastKey = INT64_MIN;
	LastTile = nullptr;
	bWiped = true;
	WipeRev = ++Rev;
}

int FDigMap::WornLevelOf(double Wetness, int Now)
{
	// "Very wet" (the weather's words) from 0.65, a level each 0.1 wetter; a level is left only 0.015 past its edge.
	const auto Of = [](double W) { return std::clamp(static_cast<int>(std::floor((W - 0.55) / 0.1)), 0, IWornGround::Levels - 1); };
	const int To = Of(Wetness);
	if (Now < 0 || To == Now) return To;
	return Of(Wetness + (To > Now ? -0.015 : 0.015)) == To ? To : Now;
}

void FDigMap::SetWornWet(int Level)
{
	Level = std::clamp(Level, 0, IWornGround::Levels - 1);
	if (!ApplyWear(Level)) return;
	FDigOp Op;
	Op.Kind = FDigOp::EKind::Wear;
	Op.Code = static_cast<uint16_t>(Level);
	Emit(Op);
}

void FDigMap::LoadWornWet(int Level)
{
	ApplyWear(std::clamp(Level, 0, IWornGround::Levels - 1));
}

bool FDigMap::ApplyWear(int Level)
{
	if (Level == WornLevel) return false;
	const int Old = WornLevel;
	WornLevel = Level;
	if (WornPtr)
	{
		// Worn ground no wheel has touched since (in its tile still exactly as it was seeded) takes the new level;
		// ruts pressed into it stay as they were.
		const double Span = N * Cfg.Cell;
		for (auto& KV : Tiles)
		{
			int Ti = 0, Tj = 0;
			TileOfKey(KV.first, Ti, Tj);
			if (!WornPtr->AnyIn(Ti * Span, Tj * Span, (Ti + 1) * Span, (Tj + 1) * Span)) continue;
			FTile& T = *KV.second;
			bool bAny = false;
			for (int J = 0; J < N; ++J)
				for (int I = 0; I < N; ++I)
				{
					const int K = J * N + I;
					const int Was = WornSteps(Ti * N + I, Tj * N + J, Old);
					if (T.Data[K] != std::max(0, -Was) || T.Data[DigTilePoints + K] != std::max(0, Was)) continue;
					const int Now = WornSteps(Ti * N + I, Tj * N + J, Level);
					T.Data[K] = static_cast<uint16_t>(std::max(0, -Now));
					T.Data[DigTilePoints + K] = static_cast<uint16_t>(std::max(0, Now));
					bAny = true;
				}
			if (bAny)
			{
				T.Rev = Rev + 1;
				AddRedraw(Ti, Tj);
			}
		}
		// (Only the tiles that took the new level are drawn again, and found again by ForEachChangedTile.)
		++Rev;
	}
	return true;
}

void FDigMap::Clear()
{
	Tiles.clear();
	LastKey = INT64_MIN;
	LastTile = nullptr;
	Outbox.clear();
	Touched.clear();
	Redraw.clear();
	++Epoch;
	bWiped = true;
	WipeRev = ++Rev;
	Unsettled.clear();
	SlumpNext = 0;
}

std::vector<int64_t> FDigMap::Keys() const
{
	std::vector<int64_t> Out;
	Out.reserve(Tiles.size());
	for (const auto& KV : Tiles) Out.push_back(KV.first);
	return Out;
}

const uint16_t* FDigMap::TileData(int64_t Key) const
{
	const auto It = Tiles.find(Key);
	return It == Tiles.end() ? nullptr : It->second->Data.data();
}

void FDigMap::LoadTile(int64_t Key, const uint16_t* Data)
{
	auto& Slot = Tiles[Key];
	if (!Slot) Slot = std::make_unique<FTile>();
	std::copy(Data, Data + 2 * DigTilePoints, Slot->Data.begin());
	Slot->LastPressed = Presses;
	LastKey = INT64_MIN;
	LastTile = nullptr;
	bWiped = true;
	WipeRev = ++Rev;
	// (A joiner's copy: whatever it holds may still be settling on the host; the host's slump ops say how.)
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
	if (!Slot)
	{
		Slot = std::make_unique<FTile>();
		int Ti = 0, Tj = 0;
		TileOfKey(Key, Ti, Tj);
		Seed(*Slot, Ti, Tj);
	}
	Slot->Work.assign(Data, Data + size_t(WorkN) * WorkN);
	Slot->WorkHost.resize(Slot->Work.size());
	for (size_t K = 0; K < Slot->Work.size(); ++K) Slot->WorkHost[K] = Slot->Work[K] / 255.0f;
	LastKey = INT64_MIN;
	LastTile = nullptr;
}

// ---- Deep mud (not Dead Iron's; Docs/Ground.md "Deep mud") ---------------------------------------------
// Everything here is whole steps and a fixed order, so a client replaying the host's ops comes out point for
// point the same. A plough's heading, wetness and footprint travel packed in its op's Key (bytes, low first):
// heading (1/256 turns), wetness (/255), half width (cm), half length (cm).

void FDigMap::Plough(double X, double Z, double Depth, double Fx, double Fz, double HalfWid, double HalfLen, double Wet)
{
	if (!Cfg.bDeep)
	{
		Press(X, Z, Depth);
		return;
	}
	if (!(Depth > 0)) return;
	const int Units = std::min(Cfg.MaxSteps, JsRound(Depth / Cfg.Unit));
	if (Units <= 0) return;
	const int32_t Xc = JsRound(X * 100);
	const int32_t Zc = JsRound(Z * 100);
	const int64_t A = static_cast<int64_t>(JsRound(std::atan2(Fz, Fx) / TwoPi * 256.0)) & 255;
	const int64_t W = std::clamp(JsRound(Wet * 255), 0, 255);
	const int64_t Hw = std::clamp(JsRound(HalfWid * 100), 1, 255);
	const int64_t Hl = std::clamp(JsRound(HalfLen * 100), 1, 255);
	const int64_t Packed = A | (W << 8) | (Hw << 16) | (Hl << 24);
	++Presses;
	if (ApplyPlough(Xc, Zc, Units, Packed))
	{
		FDigOp Op;
		Op.Kind = FDigOp::EKind::Plough;
		Op.Xc = Xc;
		Op.Zc = Zc;
		Op.Code = static_cast<uint16_t>(Units);
		Op.Key = Packed;
		Emit(Op);
	}
	Weather();
}

void FDigMap::AddMud(int I, int J, int Amount)
{
	if (Amount <= 0) return;
	const int Ti = FloorDiv(I, N);
	const int Tj = FloorDiv(J, N);
	FTile& T = Make(Ti, Tj);
	const int K = (J - Tj * N) * N + (I - Ti * N);
	uint16_t& Dep = T.Data[K];
	uint16_t& Ber = T.Data[DigTilePoints + K];
	const int Off = std::min(static_cast<int>(Dep), Amount);
	Dep = static_cast<uint16_t>(Dep - Off);
	Amount -= Off;
	if (Amount > 0) Ber = static_cast<uint16_t>(std::min(Cfg.MaxSteps, Ber + Amount));
}

void FDigMap::Unsettle(FTile& T, int64_t Key)
{
	if (!Cfg.bDeep || T.bUnsettled) return;
	T.bUnsettled = true;
	Unsettled.push_back(Key);
}

void FDigMap::Changed(int32_t Xc, int32_t Zc, double Radius)
{
	++Rev;
	const double Span = N * Cfg.Cell;
	const double X = Xc / 100.0, Z = Zc / 100.0;
	for (int Tj = static_cast<int>(std::floor((Z - Radius) / Span)); Tj <= static_cast<int>(std::floor((Z + Radius) / Span)); ++Tj)
		for (int Ti = static_cast<int>(std::floor((X - Radius) / Span)); Ti <= static_cast<int>(std::floor((X + Radius) / Span)); ++Ti)
			if (FTile* T = Find(Ti, Tj))
			{
				T->Rev = Rev;
				Unsettle(*T, KeyOf(Ti, Tj));
			}
}

bool FDigMap::ApplyPlough(int32_t Xc, int32_t Zc, int Units, int64_t Packed)
{
	const double Ang = static_cast<double>(Packed & 255) * TwoPi / 256.0;
	const double Fx = std::cos(Ang), Fz = std::sin(Ang);
	const double Sx = -Fz, Sz = Fx;
	const double Wet = static_cast<double>((Packed >> 8) & 255) / 255.0;
	const double Rw = static_cast<double>((Packed >> 16) & 255) / 100.0 / Cfg.Cell + 1; // (tapering over one step at the edge, as Press)
	const double Rl = static_cast<double>((Packed >> 24) & 255) / 100.0 / Cfg.Cell + 0.5;
	const double Band = Cfg.BermWidth / Cfg.Cell;
	const double Bow = Cfg.BowLength / Cfg.Cell;
	const double Cx = Xc / 100.0 / Cfg.Cell - 0.5;
	const double Cz = Zc / 100.0 / Cfg.Cell - 0.5;
	const double Reach = std::sqrt((Rl + Bow) * (Rl + Bow) + (Rw + Band) * (Rw + Band));
	const int I0 = static_cast<int>(std::ceil(Cx - Reach)), I1 = static_cast<int>(std::floor(Cx + Reach));
	const int J0 = static_cast<int>(std::ceil(Cz - Reach)), J1 = static_cast<int>(std::floor(Cz + Reach));

	// 1. Under the footprint: down to the depth; whatever stood above it is the mud moved.
	int64_t Moved = 0, Heap = 0; // ground pressed out, and loose mud already heaped there (a bow wave met again)
	bool bChanged = false;
	for (int J = J0; J <= J1; ++J)
		for (int I = I0; I <= I1; ++I)
		{
			const double L = (I - Cx) * Fx + (J - Cz) * Fz, S = std::fabs((I - Cx) * Sx + (J - Cz) * Sz);
			if (std::fabs(L) > Rl || S >= Rw) continue;
			const int Down = JsRound(Units * std::min(1.0, Rw - S));
			if (Down <= 0) continue;
			const int Ti = FloorDiv(I, N), Tj = FloorDiv(J, N);
			FTile& T = Make(Ti, Tj);
			const int K = (J - Tj * N) * N + (I - Ti * N);
			uint16_t& Dep = T.Data[K];
			uint16_t& Ber = T.Data[DigTilePoints + K];
			const int H = static_cast<int>(Ber) - static_cast<int>(Dep);
			if (H <= -Down) continue;
			Heap += std::max(H, 0);
			Moved += std::min(H, 0) + Down;
			Dep = static_cast<uint16_t>(Down);
			Ber = 0;
			bChanged = true;
		}
	if (!bChanged) return false;

	// 2. Less what is pressed firm (most of it in dry ground, little in wet mud), it goes up beside the
	// footprint and in front of it, most at the edge, none at the band's far side. Loose mud met again (the
	// bow wave) is not pressed firm and is mostly carried on ahead, so the wave builds until it spills aside.
	const double Keep = Cfg.KeepDry + (Cfg.KeepWet - Cfg.KeepDry) * Wet;
	const double Fresh = static_cast<double>(Moved) * (1 - Keep);
	const int64_t Push = static_cast<int64_t>(JsRound(Fresh)) + Heap;
	auto Weight = [&](int I, int J, double& SideW, double& BowW) {
		const double L = (I - Cx) * Fx + (J - Cz) * Fz, S = std::fabs((I - Cx) * Sx + (J - Cz) * Sz);
		SideW = BowW = 0;
		if (std::fabs(L) <= Rl && S >= Rw && S < Rw + Band) SideW = 1 - (S - Rw) / Band;
		else if (L > Rl && L <= Rl + Bow && S < Rw) BowW = (1 - (L - Rl) / Bow) * std::min(1.0, Rw - S);
	};
	double SumSide = 0, SumBow = 0;
	for (int J = J0; J <= J1; ++J)
		for (int I = I0; I <= I1; ++I)
		{
			double Sw, Bw;
			Weight(I, J, Sw, Bw);
			SumSide += Sw;
			SumBow += Bw;
		}
	if (Push > 0 && SumSide + SumBow > 0)
	{
		const double Mixed = (Fresh * Cfg.BowShare + static_cast<double>(Heap) * Cfg.BowCarry) / static_cast<double>(Push);
		const double BowPart = SumBow > 0 ? (SumSide > 0 ? Mixed : 1.0) : 0.0;
		const double ToSide = SumSide > 0 ? static_cast<double>(Push) * (1 - BowPart) / SumSide : 0.0;
		const double ToBow = SumBow > 0 ? static_cast<double>(Push) * BowPart / SumBow : 0.0;
		int64_t Given = 0;
		for (int J = J0; J <= J1; ++J)
			for (int I = I0; I <= I1; ++I)
			{
				double Sw, Bw;
				Weight(I, J, Sw, Bw);
				const int A = static_cast<int>(std::floor(Sw * ToSide + Bw * ToBow));
				if (A <= 0) continue;
				AddMud(I, J, A);
				Given += A;
			}
		// (What the rounding left over: a step each to the band's points in order, so none is lost.)
		for (int J = J0; J <= J1 && Given < Push; ++J)
			for (int I = I0; I <= I1 && Given < Push; ++I)
			{
				double Sw, Bw;
				Weight(I, J, Sw, Bw);
				if (Sw <= 0 && Bw <= 0) continue;
				AddMud(I, J, 1);
				++Given;
			}
	}
	Touched.push_back(Xc / 100.0);
	Touched.push_back(Zc / 100.0);
	Changed(Xc, Zc, Reach * Cfg.Cell + Cfg.Cell);
	return true;
}

void FDigMap::Slump(const ITerrain& Ground, int MaxTiles)
{
	if (!Cfg.bDeep) return;
	const double Span = N * Cfg.Cell;
	for (int Done = 0; Done < MaxTiles && !Unsettled.empty(); ++Done)
	{
		if (SlumpNext >= Unsettled.size()) SlumpNext = 0;
		const int64_t Key = Unsettled[SlumpNext];
		const auto It = Tiles.find(Key);
		int Ti = 0, Tj = 0;
		TileOfKey(Key, Ti, Tj);
		bool bMoved = false;
		int Code = 0;
		if (It != Tiles.end())
		{
			// How wet: the ground's softness at the tile's middle (weather and bog), firm 0.25 to bog 0.85.
			const double Soft = Ground.Softness((Ti + 0.5) * Span, (Tj + 0.5) * Span);
			const double Wet = std::clamp((Soft - 0.25) / 0.6, 0.0, 1.0);
			const double Repose = Cfg.ReposeDry + (Cfg.ReposeWet - Cfg.ReposeDry) * Wet;
			const int Step = std::clamp(JsRound(Repose * Cfg.Cell / Cfg.Unit), 1, 255);
			const int Passes = std::clamp(Cfg.SlumpPasses, 1, 255);
			Code = Step | (Passes << 8);
			bMoved = ApplySlump(Key, Step, Passes);
		}
		if (bMoved)
		{
			FDigOp Op;
			Op.Kind = FDigOp::EKind::Slump;
			Op.Key = Key;
			Op.Code = static_cast<uint16_t>(Code);
			Emit(Op);
			++SlumpNext;
		}
		else
		{
			// Settled (or gone): out of the list until a wheel moves it again.
			if (It != Tiles.end()) It->second->bUnsettled = false;
			Unsettled.erase(Unsettled.begin() + static_cast<std::ptrdiff_t>(SlumpNext));
		}
	}
	Weather();
}

bool FDigMap::ApplySlump(int64_t Key, int MaxStep, int Passes)
{
	if (!Tiles.count(Key) || MaxStep <= 0) return false;
	int Ti = 0, Tj = 0;
	TileOfKey(Key, Ti, Tj);
	const int Gi = Ti * N, Gj = Tj * N;
	bool bMoved = false;
	// Every point and its neighbour toward +i and +j (and, on the tile's low edges, toward -i and -j, so mud
	// can leave the tile either way): where one stands more than MaxStep above the other, half the excess
	// slides down. Whole steps, a fixed order.
	auto Pair = [&](int Ia, int Ja, int Ib, int Jb) {
		const int Ha = Change(Ia, Ja), Hb = Change(Ib, Jb);
		const int D = Ha - Hb;
		const int Over = std::abs(D) - MaxStep;
		if (Over < 2) return;
		const int Move = Over / 2;
		const int Hi = D > 0 ? Ia : Ib, Hj = D > 0 ? Ja : Jb, Li = D > 0 ? Ib : Ia, Lj = D > 0 ? Jb : Ja;
		// Off the high one: its heap first, then it is hollowed.
		{
			const int TI = FloorDiv(Hi, N), TJ = FloorDiv(Hj, N);
			FTile& T = Make(TI, TJ);
			const int K = (Hj - TJ * N) * N + (Hi - TI * N);
			uint16_t& Ber = T.Data[DigTilePoints + K];
			uint16_t& Dep = T.Data[K];
			const int Off = std::min(static_cast<int>(Ber), Move);
			Ber = static_cast<uint16_t>(Ber - Off);
			if (Move > Off) Dep = static_cast<uint16_t>(std::min(Cfg.MaxSteps, Dep + (Move - Off)));
		}
		AddMud(Li, Lj, Move);
		bMoved = true;
	};
	for (int P = 0; P < Passes; ++P)
		for (int J = Gj; J < Gj + N; ++J)
			for (int I = Gi; I < Gi + N; ++I)
			{
				Pair(I, J, I + 1, J);
				Pair(I, J, I, J + 1);
				if (I == Gi) Pair(I, J, I - 1, J);
				if (J == Gj) Pair(I, J, I, J - 1);
			}
	if (bMoved)
	{
		// (The drawing reads the whole tile and its edges again: points 2 m apart over it.)
		const double Span = N * Cfg.Cell;
		for (int B = 0; B <= 4; ++B)
			for (int A = 0; A <= 4; ++A)
			{
				Touched.push_back((Ti + A / 4.0) * Span);
				Touched.push_back((Tj + B / 4.0) * Span);
			}
		++Rev;
		for (int Dj = -1; Dj <= 1; ++Dj)
			for (int Di = -1; Di <= 1; ++Di)
				if (FTile* T = Find(Ti + Di, Tj + Dj))
				{
					T->Rev = Rev;
					if (Di || Dj) Unsettle(*T, KeyOf(Ti + Di, Tj + Dj));
				}
	}
	return bMoved;
}
} // namespace DeadIronSim
