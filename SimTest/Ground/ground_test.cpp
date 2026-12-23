// The dig map (Source/DeadIron/Sim/Ground): checked against Dead Iron's own dig.ts (golden data), the
// behaviour Dead Iron's tests/dig.test.ts and tests/kit.test.ts asked of it, and the wire.
#include "Ground/DigMap.h"
#include "Ground/DigWire.h"
#include "Ground/GroundSurvey.h"
#include "Ground/MudContact.h"
#include "Ground/RutShade.h"
#include "Ground/RutWindow.h"

#include "simtest.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace DeadIronSim;

namespace
{
/** Every tile of `A` that holds anything is in `B` byte for byte, and the other way round. */
bool SameGround(const FDigMap& A, const FDigMap& B)
{
	auto Covered = [](const FDigMap& X, const FDigMap& Y) {
		for (const int64_t Key : X.Keys())
		{
			const uint16_t* Dx = X.TileData(Key);
			const uint16_t* Dy = Y.TileData(Key);
			bool bEmpty = true;
			for (int K = 0; K < 2 * DigTilePoints; ++K) bEmpty = bEmpty && Dx[K] == 0;
			if (!Dy)
			{
				if (!bEmpty) return false;
				continue;
			}
			if (std::memcmp(Dx, Dy, 2 * DigTilePoints * sizeof(uint16_t)) != 0) return false;
		}
		return true;
	};
	return Covered(A, B) && Covered(B, A);
}

struct FRng
{
	uint32_t S;
	double Next()
	{
		S = S * 1103515245u + 12345u;
		return S / 4294967296.0;
	}
};

void GoldenAgainstDeadIron()
{
	SIMTEST_SECTION("Golden: the same ruts as Dead Iron's dig.ts, point for point");
	std::ifstream F("SimTest/Ground/data/dig_golden.txt");
	if (!SIMTEST_CHECK(F.good(), "golden data found (run from the repository root)")) return;
	std::string Line;
	std::getline(F, Line); // header
	std::string Word;
	int Count = 0;
	F >> Word >> Count;
	FDigMap D;
	for (int K = 0; K < Count; ++K)
	{
		std::string Kind;
		double X, Z, Depth;
		F >> Kind >> X >> Z >> Depth;
		if (Kind == "press") D.Press(X, Z, Depth);
		else D.Spade(X, Z, Kind == "fill");
	}
	F >> Word >> Count;
	bool bOutbox = static_cast<int>(D.Outbox.size()) == Count;
	for (int K = 0; K < Count; ++K)
	{
		int Xc, Zc, Code;
		F >> Xc >> Zc >> Code;
		if (!bOutbox) continue;
		const FDigOp& Op = D.Outbox[K];
		// (Dead Iron told a spadeful apart by adding 1000 (out) or 2000 (in) to its depth.)
		const int Want = Op.Kind == FDigOp::EKind::Press ? Op.Code : Op.Code + (Op.Kind == FDigOp::EKind::Fill ? 2000 : 1000);
		bOutbox = Op.Xc == Xc && Op.Zc == Zc && Want == Code;
	}
	SIMTEST_CHECK(bOutbox, "the same changes sent, in the same order, with the same numbers");
	F >> Word >> Count;
	SIMTEST_CHECK(D.Size() == Count, "the same number of tiles");
	F >> Word >> Count;
	double Worst = 0;
	int InRut = 0, OnBerm = 0;
	for (int K = 0; K < Count; ++K)
	{
		double X, Z, Depth, Height;
		F >> X >> Z >> Depth >> Height;
		Worst = std::max(Worst, std::fabs(D.DepthAt(X, Z) - Depth));
		Worst = std::max(Worst, std::fabs(D.HeightAt(X, Z) - Height));
		InRut += Depth > 0;
		OnBerm += Height > 0;
	}
	SIMTEST_CHECK(F.good() && Count == 4000, "4000 samples read");
	SIMTEST_CHECK(InRut > 1000 && OnBerm > 1000, "the samples land in ruts and on berms, not just on bare ground");
	SIMTEST_NEAR(Worst, 0.0, 1e-12, "depth and height at every sample as Dead Iron's (m)");
}

void PressHoldsAndBlends()
{
	SIMTEST_SECTION("A press stays where it was made, blends between points, never springs back");
	FDigMap D;
	const FDigConfig& C = D.Config();
	SIMTEST_CHECK(D.DepthAt(3, 4) == 0, "nothing dug at first");
	D.Press(3, 4, 0.2);
	SIMTEST_NEAR(D.DepthAt(3, 4), 0.2, 0.005, "pressed to its depth");
	SIMTEST_CHECK(D.DepthAt(3 + C.Tread * 0.8, 4) > 0.15, "under the tread");
	SIMTEST_CHECK(D.DepthAt(3.6, 4) == 0, "beside it, nothing");
	D.Press(3, 4, 0.05);
	SIMTEST_NEAR(D.DepthAt(3, 4), 0.2, 0.005, "a shallower press doesn't lift it");
	SIMTEST_CHECK(D.Size() == 1, "one tile, and none anywhere a wheel hasn't been");
	const uint32_t Epoch = D.Epoch;
	D.Clear();
	SIMTEST_CHECK(D.DepthAt(3, 4) == 0 && D.Size() == 0, "a new game: surveyed ground again");
	SIMTEST_CHECK(D.Epoch == Epoch + 1 && D.bWiped, "the epoch moves on and the drawing is told");
	D.Press(-20.3, -7.9, 0.1);
	SIMTEST_NEAR(D.DepthAt(-20.3, -7.9), 0.1, 0.005, "below zero on both axes too");
	SIMTEST_CHECK(D.DepthAt(-20.3, -7.9 + 0.5) == 0, "and only there");
	const int Before = D.Size();
	const size_t Sent = D.Outbox.size();
	D.Press(1, 1, 0.0);
	D.Press(1, 1, -1);
	D.Press(1, 1, std::nan(""));
	SIMTEST_CHECK(D.Size() == Before && D.Outbox.size() == Sent, "no depth, a negative one or nonsense presses nothing");
}

void BermAndWheelsOver()
{
	SIMTEST_SECTION("A rut has a berm either side, which a wheel going over flattens");
	FDigMap D;
	const FDigConfig& C = D.Config();
	for (double Z = 0; Z < 4; Z += 0.1) D.Press(0, Z, 0.3);
	SIMTEST_NEAR(D.HeightAt(0, 2), -0.3, 0.005, "the rut's floor");
	const double Beside = C.Tread + C.Cell + 0.1;
	SIMTEST_CHECK(D.HeightAt(Beside, 2) > 0.03, "the berm stands up");
	SIMTEST_CHECK(D.HeightAt(Beside, 2) < 0.3 * C.Berm + 0.01, "no higher than its share of the depth");
	SIMTEST_CHECK(D.HeightAt(1.2, 2) == 0, "further out, the ground as surveyed");
	SIMTEST_CHECK(D.DepthAt(Beside, 2) == 0, "the wheels' reckoning is on pressed ground only");
	for (double Z = 0; Z < 4; Z += 0.1) D.Press(Beside, Z, 0.05);
	SIMTEST_CHECK(D.HeightAt(Beside, 2) < 0, "a wheel over the berm presses it flat and below");
}

void Weathering()
{
	SIMTEST_SECTION("At most so many tiles: the one longest untouched weathers away");
	FDigConfig Cfg;
	FDigMap D(Cfg);
	const double Span = Cfg.Cell * DigTileSide;
	auto Far = [&](int K) { return (2 * K + 0.5) * Span; }; // the middle of a tile of its own
	for (int K = 0; K < Cfg.MaxTiles + 5; ++K) D.Press(Far(K), 0.5 * Span, 0.2);
	SIMTEST_CHECK(D.Size() == Cfg.MaxTiles, "kept to the most");
	int Forgets = 0;
	for (const FDigOp& Op : D.Outbox) Forgets += Op.Kind == FDigOp::EKind::Forget;
	SIMTEST_CHECK(Forgets == 5, "five tiles forgotten, each told in the stream");
	SIMTEST_CHECK(D.DepthAt(Far(0), 0.5 * Span) == 0, "the first made has gone");
	SIMTEST_CHECK(D.DepthAt(Far(Cfg.MaxTiles + 4), 0.5 * Span) > 0.15, "the last is there");
	D.Press(Far(5), 0.5 * Span, 0.25);
	for (int K = 0; K < 3; ++K) D.Press(Far(K), -4.5 * Span, 0.2);
	SIMTEST_CHECK(D.DepthAt(Far(5), 0.5 * Span) > 0.2, "one pressed again lately is kept in its turn");

	// Port fix: a tile pressed again and again (from the one-tile cache) is still fresh.
	FDigConfig Small;
	Small.MaxTiles = 3;
	FDigMap S(Small);
	S.Press(Far(0), 0.5 * Span, 0.2);
	S.Press(Far(1), 0.5 * Span, 0.2);
	S.Press(Far(2), 0.5 * Span, 0.2);
	for (int K = 0; K < 50; ++K) S.Press(Far(2) + 0.01 * K, 0.5 * Span, 0.2); // same tile, from the cache
	S.Press(Far(1), 0.5 * Span, 0.25);
	S.Press(Far(3), 0.5 * Span, 0.2); // one too many
	SIMTEST_CHECK(S.DepthAt(Far(2), 0.5 * Span) > 0.15, "the tile in use survives (Dead Iron would have dropped it)");
	SIMTEST_CHECK(S.DepthAt(Far(0), 0.5 * Span) == 0, "the untouched one goes");
}

void Shovel()
{
	SIMTEST_SECTION("The shovel: a hole here, a heap there, thrown back it fills");
	FDigMap D;
	D.Spade(80, 100, false);
	SIMTEST_CHECK(D.HeightAt(80, 100) < -0.06, "a spadeful out makes a hole");
	D.Spade(83, 100, true);
	SIMTEST_CHECK(D.HeightAt(83, 100) > 0.06, "a spadeful in makes a heap");
	D.Spade(86, 100, false);
	D.Spade(80, 100, true);
	SIMTEST_CHECK(std::fabs(D.HeightAt(80, 100)) < 0.005, "thrown back into the hole, it fills it");
	FDigMap Copy;
	for (const FDigOp& Op : D.Outbox) Copy.ApplyOp(Op);
	bool bSame = true;
	for (double X : {80.0, 80.2, 83.0, 83.3, 86.0}) bSame = bSame && Copy.HeightAt(X, 100) == D.HeightAt(X, 100);
	SIMTEST_CHECK(bSame, "another player's copy comes out the same from the ops");
	// Digging in a berm takes the berm first.
	FDigMap B;
	for (double Z = 0; Z < 2; Z += 0.1) B.Press(0, Z, 0.3);
	const double Berm = B.HeightAt(0.5, 1);
	B.Spade(0.5, 1, false);
	SIMTEST_CHECK(Berm > 0 && B.HeightAt(0.5, 1) < Berm, "a spadeful off a berm lowers it");
}

void SampleMatchesHeight()
{
	SIMTEST_SECTION("SampleChange (the drawing's copy) agrees with HeightAt at the grid points");
	FDigMap D;
	for (double X = -9; X < 9; X += 0.1) D.Press(X, 0.3 * X, 0.25);
	D.Spade(2, 2, false);
	const int I0 = D.GridOf(-10), J0 = D.GridOf(-10), W = 170, H = 165; // crosses tiles and zero
	std::vector<float> Out(W * H, 99.f);
	D.SampleChange(I0, J0, W, H, Out.data());
	std::vector<int> Depth(W * H, -1);
	std::vector<float> Both(W * H);
	D.SampleChange(I0, J0, W, H, Both.data(), Depth.data());
	bool Matches = Both == Out;
	for (int J = 0; J < H; ++J)
		for (int I = 0; I < W; ++I)
			Matches &= Depth[J * W + I] == D.DepthSteps(I0 + I, J0 + J);
	SIMTEST_CHECK(Matches, "batched shading depths and displacement match separate samples");
	const double Cell = D.Config().Cell;
	double Worst = 0;
	int Dug = 0;
	for (int J = 0; J < H; ++J)
		for (int I = 0; I < W; ++I)
		{
			const double Want = D.HeightAt((I0 + I + 0.5) * Cell, (J0 + J + 0.5) * Cell);
			Worst = std::max(Worst, std::fabs(Out[J * W + I] - Want));
			Dug += Want != 0;
		}
	SIMTEST_CHECK(Dug > 1000, "the window holds ruts");
	SIMTEST_NEAR(Worst, 0.0, 1e-6, "every point as HeightAt says (m)");
	SIMTEST_CHECK(D.AnyIn(-1, -1, 1, 1) && !D.AnyIn(200, 200, 210, 210), "AnyIn finds dug ground and not bare");
}

void Wire()
{
	SIMTEST_SECTION("Over the wire: a joiner's copy stays point for point the host's");
	FDigMap Host;
	FRng R{7};
	auto Drive = [&](int Presses) {
		for (int K = 0; K < Presses; ++K)
		{
			const double X = (R.Next() - 0.5) * 60, Z = (R.Next() - 0.5) * 60;
			if (R.Next() < 0.05) Host.Spade(X, Z, R.Next() < 0.5);
			else Host.Press(X, Z, R.Next() * 0.35);
		}
	};
	Drive(300); // before anyone joins
	FDigMap Early;
	FDigReceiver Rx(Early);
	SIMTEST_CHECK(Rx.OnDelta(DigWire::TakeDelta(Host)), "a delta before the map is held, not refused");
	Drive(500);
	// Joins with changes still unsent in the outbox: the snapshot has them; their delta is skipped.
	FDigMap Joiner;
	FDigReceiver Jx(Joiner);
	const auto Chunks = DigWire::EncodeSnapshot(Host, 2048);
	SIMTEST_CHECK(Chunks.size() > 2, "a big map comes in several chunks");
	Drive(50);
	const auto Between = DigWire::TakeDelta(Host); // the unsent ones and 50 more
	bool bOk = Jx.OnSnapshot(Chunks[0]);
	bOk = bOk && Jx.OnDelta(Between); // arrives while the chunks are still coming
	for (size_t C = 1; C < Chunks.size(); ++C) bOk = bOk && Jx.OnSnapshot(Chunks[C]);
	SIMTEST_CHECK(bOk && Jx.Ready(), "the map and the held delta taken");
	SIMTEST_CHECK(SameGround(Host, Joiner), "the joiner's ground is the host's");
	size_t Bytes = 0, Ops = 0;
	for (int Tick = 0; Tick < 60; ++Tick)
	{
		Drive(20);
		Ops += Host.Outbox.size();
		const auto D = DigWire::TakeDelta(Host);
		Bytes += D.size();
		bOk = bOk && Jx.OnDelta(D);
	}
	SIMTEST_CHECK(bOk && SameGround(Host, Joiner), "after a minute of ticks, still the same");
	std::printf("       %zu ops in %zu bytes (%.1f a op, scattered presses: the worst case)\n", Ops, Bytes, double(Bytes) / Ops);

	// A rut driven along: presses close together go small.
	FDigMap Rut;
	for (double Z = 0; Z < 50; Z += 0.08)
		for (double X : {-0.95, 0.95}) Rut.Press(X, Z, 0.12);
	const size_t RutOps = Rut.Outbox.size();
	const size_t RutBytes = DigWire::TakeDelta(Rut).size();
	std::printf("       a rut: %zu ops in %zu bytes (%.1f a op)\n", RutOps, RutBytes, double(RutBytes) / RutOps);
	SIMTEST_CHECK(RutBytes < RutOps * 6, "a rut's presses take under 6 bytes each");
	size_t Squeezed = 0;
	for (const int64_t Key : Rut.Keys()) Squeezed += DigWire::SqueezedSize(Rut.TileData(Key));
	std::printf("       its %d tiles squeezed: %zu bytes (of %d)\n", Rut.Size(), Squeezed, Rut.Size() * 2 * DigTilePoints);
	SIMTEST_CHECK(Squeezed < static_cast<size_t>(Rut.Size()) * 2 * DigTilePoints / 4, "a rutted tile squeezes to under a quarter");

	SIMTEST_SECTION("Weathering, new games and bad bytes over the wire");
	FDigConfig Small;
	Small.MaxTiles = 4;
	FDigMap H2(Small), C2(Small);
	FDigReceiver X2(C2);
	X2.OnSnapshot(DigWire::EncodeSnapshot(H2)[0]);
	const double Span = Small.Cell * DigTileSide;
	// Tile 0 pressed, forgotten, and pressed again all in one delta: it must be there afterwards.
	H2.Press(0.5 * Span, 0.5 * Span, 0.2);
	for (int K = 1; K <= 4; ++K) H2.Press((2 * K + 0.5) * Span, 0.5 * Span, 0.2);
	H2.Press(0.5 * Span, 0.5 * Span, 0.3);
	H2.Press(9.5 * Span, 0.5 * Span, 0.2);
	SIMTEST_CHECK(X2.OnDelta(DigWire::TakeDelta(H2)), "delta taken");
	SIMTEST_CHECK(SameGround(H2, C2) && C2.DepthAt(0.5 * Span, 0.5 * Span) > 0.25, "forgotten then pressed again comes out as on the host");
	H2.Clear();
	H2.Press(1, 1, 0.1);
	SIMTEST_CHECK(X2.OnDelta(DigWire::TakeDelta(H2)), "a new game's delta taken");
	SIMTEST_CHECK(C2.Epoch == H2.Epoch && C2.Size() == 1 && SameGround(H2, C2), "a new game wipes the copy too");

	FDigMap Fresh;
	for (double Z = 0; Z < 3; Z += 0.2) Fresh.Press(3, Z, 0.2);
	Fresh.Spade(5, 5, false);
	const auto Good = DigWire::TakeDelta(Fresh);

	// A delta lost on the way: the next one shows the gap and the copy asks for the map again.
	Drive(10);
	DigWire::TakeDelta(Host); // never arrives
	Drive(10);
	SIMTEST_CHECK(!Jx.OnDelta(DigWire::TakeDelta(Host)) && Jx.NeedsMap(), "a lost delta is noticed");
	for (const auto& C : DigWire::EncodeSnapshot(Host, 2048)) Jx.OnSnapshot(C);
	SIMTEST_CHECK(!Jx.NeedsMap() && SameGround(Host, Joiner), "and a fresh map puts it right");

	// Deltas sent before the first chunk got there (both orders on the wire): held, then the right ops kept.
	FDigMap Late;
	FDigReceiver Lx(Late);
	Drive(30);
	const auto Snap = DigWire::EncodeSnapshot(Host, 4096);
	Drive(30);
	const auto After = DigWire::TakeDelta(Host);
	bOk = Lx.OnDelta(After);
	for (const auto& C : Snap) bOk = bOk && Lx.OnSnapshot(C);
	SIMTEST_CHECK(bOk && Lx.Ready() && SameGround(Host, Late), "a delta that beat the map there is kept and replayed");
	// A delta from a game already over (older epoch) changes nothing.
	FDigMap Old;
	Old.Press(4, 4, 0.2);
	Old.Epoch = Late.Epoch;
	Late.Epoch += 1; // (as if the host had started a new game since)
	Host.Epoch += 1;
	const auto Stale = DigWire::TakeDelta(Old);
	SIMTEST_CHECK(Lx.OnDelta(Stale) && SameGround(Host, Late), "an old game's delta is ignored");
	bool bSafe = true;
	for (size_t Cut = 0; Cut < Good.size(); ++Cut)
	{
		FDigMap M;
		FDigReceiver Q(M);
		Q.OnSnapshot(DigWire::EncodeSnapshot(FDigMap())[0]);
		bSafe = bSafe && !Q.OnDelta(Good.data(), Cut);
	}
	SIMTEST_CHECK(bSafe, "a cut-short delta is refused, never read past its end");
	bSafe = true;
	for (size_t Cut = 0; Cut + 1 < Chunks[0].size(); Cut += 7)
	{
		FDigMap M;
		FDigReceiver Q(M);
		bSafe = bSafe && !Q.OnSnapshot(Chunks[0].data(), Cut);
	}
	SIMTEST_CHECK(bSafe, "a cut-short snapshot is refused");
}

void Speed()
{
	SIMTEST_SECTION("Cost: well inside a 60 Hz tick");
	FDigMap D;
	// Eight trucks of six wheels, four sub-steps a tick (as Dead Iron steps them): 192 presses and,
	// for each wheel and sub-step, the five reads vehicle.ts makes.
	FRng R{3};
	const int Ticks = 600;
	const auto T0 = std::chrono::steady_clock::now();
	double Sink = 0;
	for (int Tick = 0; Tick < Ticks; ++Tick)
		for (int W = 0; W < 192; ++W)
		{
			const double X = (W % 48) * 4.0 + Tick * 0.05 + R.Next() * 0.02, Z = (W / 48) * 30.0 + R.Next() * 0.02;
			for (int K = 0; K < 5; ++K) Sink += D.DepthAt(X + 0.1 * K, Z);
			D.Press(X, Z, 0.1 + 0.05 * R.Next());
		}
	const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count() / Ticks;
	std::printf("       %.3f ms a tick (%d tiles, sink %g)\n", Ms, D.Size(), Sink > 0 ? 1.0 : 0.0);
	SIMTEST_CHECK(Ms < 1.0, "under 1 ms a tick for eight six-wheeled trucks");
}

void Survey()
{
	SIMTEST_SECTION("The survey contract: heights linear on triangles split (+x,-z) to (-x,+z)");
	// A 3 x 3 grid, 2 m cells: a lump in the middle.
	FGridSurvey G({0, 0, 0, 0, 4, 0, 0, 0, 0}, 3, 3, 2.0);
	SIMTEST_NEAR(G.Height(2, 2), 4, 1e-12, "a vertex is its own height");
	SIMTEST_NEAR(G.Height(1, 2), 2, 1e-12, "halfway along an edge, half");
	// Cell (0,0): corners h00=0 (0,0), h10=0 (2,0), h01=0 (0,2), h11=4 (2,2). On the diagonal: 0.
	SIMTEST_NEAR(G.Height(1, 1), 0, 1e-12, "on the diagonal (2,0)-(0,2) the lump's corner has no say");
	SIMTEST_NEAR(G.Height(1.5, 1.5), 2, 1e-12, "above it, the (1,1) triangle");
	SIMTEST_NEAR(G.Height(-5, 2), 0, 1e-12, "beyond the edge, the edge");
	FFlatSurvey F(0.05);
	SIMTEST_CHECK(F.Height(123, -4) == 0.05 && F.Cell() == 2.0, "the yard's flat pad");
	SIMTEST_CHECK(F.Drawn(1, 1) && G.Drawn(-5, 2), "drawn everywhere unless a survey says there is a gap");
}

void Window()
{
	SIMTEST_SECTION("The rut picture's window: only new rows, columns and changes are copied");
	FDigMap D;
	FRutWindow W(256);
	auto Area = [](const std::vector<FRutRegion>& Rs) {
		long A = 0;
		for (const auto& R : Rs) A += long(R.W) * R.H;
		return A;
	};
	auto InTexture = [&](const std::vector<FRutRegion>& Rs) {
		for (const auto& R : Rs)
			if (R.Tx < 0 || R.Ty < 0 || R.Tx + R.W > W.TexSize() || R.Ty + R.H > W.TexSize() || R.W <= 0 || R.H <= 0) return false;
		return true;
	};
	auto First = W.Follow(-3.3, 7.1, D);
	SIMTEST_CHECK(Area(First) == 256L * 256 && InTexture(First), "first, the whole window, in pieces that fit the texture");
	SIMTEST_CHECK(W.Follow(-3.3, 7.1, D).empty(), "standing still with nothing dug: nothing");
	auto Moved = W.Follow(-3.3 + 1.0, 7.1, D); // 8 columns
	SIMTEST_CHECK(Area(Moved) == 8L * 256 && InTexture(Moved), "a metre east: eight new columns");
	D.Press(-2.0, 7.0, 0.2);
	auto Dug = W.Follow(-2.3, 7.1, D);
	SIMTEST_CHECK(!Dug.empty() && Area(Dug) < 40L * 40 && InTexture(Dug) && D.Touched.empty(), "a press: a small square round it");
	// Duplicate wheel contacts across both wrap seams must touch each texel once.
	D.Touched = {0., 0.};
	const auto Single = W.Follow(-2.3, 7.1, D);
	D.Touched = {0., 0., 0., 0., 0., 0.};
	const auto Repeated = W.Follow(-2.3, 7.1, D);
	SIMTEST_CHECK(Single.size() == 4 && Repeated.size() == Single.size() && Area(Repeated) == Area(Single)
		&& InTexture(Repeated), "overlapping wheel contacts share uploads across the texture seams");
	D.Touched = {0., 0., D.Config().Cell, 0.};
	const auto Adjacent = W.Follow(-2.3, 7.1, D);
	SIMTEST_CHECK(Area(Adjacent) == Area(Single) + long(std::sqrt(double(Area(Single)))) && InTexture(Adjacent),
		"one grid step along a tread adds only the new column");
	D.Clear();
	SIMTEST_CHECK(Area(W.Follow(-2.3, 7.1, D)) == 256L * 256, "a new game: the whole window");
	SIMTEST_CHECK(Area(W.Follow(500, 500, D)) == 256L * 256, "a jump: the whole window");
	// Every texel of the window maps to one grid point and back.
	std::vector<int> Seen(256 * 256, 0);
	for (const auto& R : W.Follow(900, -900, D))
		for (int J = 0; J < R.H; ++J)
			for (int I = 0; I < R.W; ++I) Seen[(R.Ty + J) * 256 + R.Tx + I]++;
	bool bOnce = true;
	for (int S : Seen) bOnce = bOnce && S == 1;
	SIMTEST_CHECK(bOnce, "each texel filled exactly once");
	{
		// Whole tiles changed at once (the wear level moving with the weather, a tile forgotten) are drawn a little a
		// frame, never the whole picture at once (19 Dec: 467 ms in a storm on worked ground).
		FDigConfig Few;
		Few.MaxTiles = 2;
		FDigMap Fm(Few);
		FRutWindow Fw(256);
		Fw.Follow(1.0, 1.0, Fm);
		const double Span = DigTileSide * Few.Cell;
		Fm.Press(1.0, 1.0, 0.2);
		Fm.Press(1.0 + Span, 1.0, 0.2);
		Fw.Follow(1.0, 1.0, Fm);
		Fm.Press(1.0 + 2 * Span, 1.0, 0.2); // the first tile is forgotten
		const auto R1 = Fw.Follow(1.0, 1.0, Fm, 1000);
		SIMTEST_CHECK(!Fm.bWiped && Fm.Redraw.empty() && Area(R1) < 3000 && Area(R1) < 256L * 256 && InTexture(R1), "a tile forgotten: not the whole window, at most the budget (and the press) this frame");
		long Rest = 0;
		int Frames = 0;
		bool bInBudget = true;
		while (Fw.Queued() > 0 && Frames < 100)
		{
			const auto Rk = Fw.Follow(1.0, 1.0, Fm, 1000);
			Rest += Area(Rk);
			bInBudget = bInBudget && Area(Rk) <= 1000 + 70 && InTexture(Rk);
			++Frames;
		}
		SIMTEST_CHECK(bInBudget && Fw.Queued() == 0 && Frames >= 2 && Rest >= 66L * 66 - 1000, "the forgotten tile is drawn again over the next frames, a budget's worth each");
		// Queued work that has left the window is dropped (it is read afresh when it comes back in).
		Fm.Press(1.0 + 3 * Span, 1.0, 0.2);
		Fw.Follow(1.0, 1.0, Fm, 1000);
		const auto Far = Fw.Follow(500.0, 500.0, Fm, 1000);
		SIMTEST_CHECK(Area(Far) == 256L * 256 && Fw.Queued() == 0, "a jump: the whole window, nothing left queued");
	}

	SIMTEST_SECTION("The patch's place: rim on the base ground's vertices, hole inside it");
	FPatchPlacer P(2.0, 48.0, 4.0);
	const FPatchPlace& A = P.Follow(13.7, -5.2);
	auto OnGrid = [](double V, double Cell) { return std::fabs(V / Cell - std::round(V / Cell)) < 1e-9; };
	SIMTEST_CHECK(A.bMoved && OnGrid(A.CentreX - A.Half, 2.0) && OnGrid(A.CentreZ + A.Half, 2.0), "its rim lies on base vertices");
	SIMTEST_CHECK(OnGrid(2.0, D.Config().Cell) && OnGrid(2 * A.Half, 2.0), "its cells divide the base cell; it is whole base cells wide");
	SIMTEST_CHECK(A.HoleHalf < A.Half && A.HoleHalf > A.Half - 2.0, "the hole stops short of the rim, past the next vertex in");
	SIMTEST_CHECK(!P.Follow(15.0, -3.0).bMoved, "a step's walk: it stays");
	SIMTEST_CHECK(P.Follow(19.0, -5.2).bMoved && std::fabs(P.Place().CentreX - 19.0) <= 1.0, "further: it moves to keep up");
	FPatchPlacer Odd(2.5, 40.0, 5.0);
	const FPatchPlace& B = Odd.Follow(1.0, 1.0);
	SIMTEST_CHECK(OnGrid(B.CentreX - B.Half, 2.5) && OnGrid(2.5, D.Config().Cell), "Dead Iron's 2.5 m ground works too");
}
} // namespace

void Shade()
{
	SIMTEST_SECTION("The rut shade: Dead Iron's markShade and RutMap.shade");
	using namespace RutShade;
	SIMTEST_NEAR(Shade(0, 1), 0, 0, "no mark, no shade");
	SIMTEST_NEAR(Shade(0.01, 0), 0.32 * 0.01 / 0.012, 1e-12, "a shallow mark on firm ground: the mark's own shade");
	SIMTEST_NEAR(Shade(0.04, 0.5), 0.32 + 0.34 * 0.015 / 0.035, 1e-12, "torn turf outweighs the wet");
	SIMTEST_NEAR(Shade(0.3, 0.9), 0.55 * 0.78 / 0.88 + 0.45 * 0.3 / 0.42, 1e-12, "a deep rut in bog: the wet and the depth");
	SIMTEST_NEAR(Puddle(Shade(0.3, 0.9), 0.9), 1, 1e-12, "water stands in it");
	SIMTEST_NEAR(Puddle(Shade(0.3, 0.3), 0.3), 0, 1e-12, "not on firm ground");
	SIMTEST_NEAR(Earth(Shade(0.01, 0)), 0, 1e-12, "a pressed track keeps its grass");
	SIMTEST_NEAR(Earth(Shade(0.07, 0)), 1, 1e-12, "turf torn deep is bare earth");
	FFlatSurvey F;
	SIMTEST_CHECK(F.Softness(3, 4) == 0, "a survey with no softness is firm");
}

void WorkedGround()
{
	SIMTEST_SECTION("Worked ground: churned by wheels, shared, settles");
	{
		FDigMap Off;
		Off.Press(1, 1, 0.05);
		const size_t Ops = Off.Outbox.size();
		Off.Work(1, 1, 0.5);
		SIMTEST_CHECK(Off.Worked(1, 1) == 0 && Off.Outbox.size() == Ops, "off (Dead Iron's own map): no work kept, nothing sent");
	}
	FDigConfig C;
	C.bWork = true;
	FDigMap Host(C), Copy(C);
	FDigReceiver Rx(Copy);
	SIMTEST_CHECK(Rx.OnSnapshot(DigWire::EncodeSnapshot(Host)[0]), "an empty map loads");
	// Wheels pass over (10.5, 4.5) again and again: little by little.
	for (int K = 0; K < 400; ++K) Host.Work(10.5, 4.5, 0.001);
	SIMTEST_NEAR(Host.Worked(10.5, 4.5), 0.4, 0.01, "small amounts add up (400 x 0.001)");
	SIMTEST_CHECK(Host.Worked(14.5, 4.5) == 0, "ground nobody worked is not");
	SIMTEST_CHECK(Host.Worked(11.0, 4.5) > 0 && Host.Worked(11.0, 4.5) < Host.Worked(10.5, 4.5), "blended toward the next cell");
	const size_t Ops = Host.Outbox.size();
	SIMTEST_CHECK(Ops > 50 && Ops <= 103, "sent only when the shared level changes");
	for (int K = 0; K < 2000; ++K) Host.Work(10.5, 4.5, 0.01);
	SIMTEST_NEAR(Host.Worked(10.5, 4.5), 1, 1e-12, "it stops at 1");
	SIMTEST_CHECK(Rx.OnDelta(DigWire::TakeDelta(Host)), "the deltas replay");
	SIMTEST_NEAR(Copy.Worked(10.5, 4.5), Host.Worked(10.5, 4.5), 1e-12, "a client's copy is the host's");
	SIMTEST_NEAR(Copy.Worked(11.2, 4.1), Host.Worked(11.2, 4.1), 1e-12, "blended alike");
	// A joiner gets it in the snapshot.
	Host.Press(-3.2, 7.7, 0.08);
	Host.Work(-3.2, 7.7, 0.3);
	FDigMap Joiner(C);
	FDigReceiver Jx(Joiner);
	bool bOk = true;
	for (const auto& Chunk : DigWire::EncodeSnapshot(Host)) bOk = Jx.OnSnapshot(Chunk) && bOk;
	SIMTEST_CHECK(bOk && Jx.Ready(), "the snapshot loads");
	SIMTEST_NEAR(Joiner.Worked(10.5, 4.5), 1, 1e-12, "a joiner gets the worked ground");
	SIMTEST_NEAR(Joiner.Worked(-3.2, 7.7), Host.Worked(-3.2, 7.7), 1e-12, "everywhere");
	SIMTEST_CHECK(Joiner.DepthAt(-3.2, 7.7) == Host.DepthAt(-3.2, 7.7), "and the ruts as before");
	// Dry weather: it settles, on every machine alike.
	Host.Settle(100);
	SIMTEST_NEAR(Host.Worked(10.5, 4.5), 155 / 255.0, 1e-12, "it settles");
	SIMTEST_CHECK(Rx.OnDelta(DigWire::TakeDelta(Host)), "the settling replays");
	SIMTEST_NEAR(Copy.Worked(10.5, 4.5), Host.Worked(10.5, 4.5), 1e-12, "settled alike");
	Host.Work(10.5, 4.5, 0.5 / 255);
	SIMTEST_NEAR(Host.Worked(10.5, 4.5), 155 / 255.0, 1e-12, "after settling, the host's count starts from the shared level");
	Host.Settle(255);
	SIMTEST_CHECK(Host.Worked(10.5, 4.5) == 0, "and firms up entirely");
	const size_t Before = Host.Outbox.size();
	Host.Settle(10);
	SIMTEST_CHECK(Host.Outbox.size() == Before, "nothing worked: nothing sent");
	// A malformed op kind is refused.
	std::vector<uint8_t> Bad = {'D', DigWire::Version, 0, 0, 1, 10, 0, 0, 0};
	FDigMap Other(C);
	FDigReceiver Ox(Other);
	Ox.OnSnapshot(DigWire::EncodeSnapshot(Other)[0]);
	SIMTEST_CHECK(!Ox.OnDelta(Bad), "an unknown op is refused");
}

/** Flat ground of one softness, for the slump (it asks how wet the ground is). */
struct FSoftGround : ITerrain
{
	double Soft = 0.5;
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return Soft; }
	int Surface(double, double) const override { return SurfaceEarth; }
};

/** Sum of every point's change (berm less depth), in steps: the mud above the survey less the holes. */
long long MudSum(const FDigMap& M)
{
	long long Sum = 0;
	for (const int64_t Key : M.Keys())
	{
		const uint16_t* D = M.TileData(Key);
		for (int K = 0; K < DigTilePoints; ++K) Sum += static_cast<long long>(D[DigTilePoints + K]) - D[K];
	}
	return Sum;
}

void DeepMud()
{
	SIMTEST_SECTION("Deep mud: ploughed mud kept beside and ahead, slumping, a metre deep, shared");
	FDigConfig C;
	C.bWork = true;
	C.bDeep = true;
	C.MaxSteps = 600;
	{
		// Wet mud: almost nothing is pressed firm, so what leaves the rut is beside and ahead of it.
		FDigConfig W = C;
		W.KeepWet = 0;
		FDigMap M(W);
		M.Plough(4.0, 4.0, 0.3, 1, 0, 0.18, 0.2, 1.0);
		SIMTEST_CHECK(std::llabs(MudSum(M)) <= 2, ("wet mud is kept, not lost (sum " + std::to_string(MudSum(M)) + " steps)").c_str());
		SIMTEST_NEAR(M.DepthAt(4.0, 4.0), 0.3, 0.01, "the rut is as deep as pressed");
		SIMTEST_CHECK(M.HeightAt(4.0, 4.0 + 0.38) > 0.02, "a berm beside it");
		SIMTEST_CHECK(M.HeightAt(4.0 + 0.4, 4.0) > 0.02, "and a bow wave in front (heading +x)");
		SIMTEST_CHECK(M.HeightAt(4.0 - 0.45, 4.0) < 0.005, "none behind");
		// Rolling on, the bow wave is pushed on ahead: the mud in front of the wheel grows.
		const double Bow1 = M.HeightAt(4.4, 4.0);
		double Bow = 0;
		for (int K = 1; K <= 12; ++K)
		{
			M.Plough(4.0 + 0.1 * K, 4.0, 0.3, 1, 0, 0.18, 0.2, 1.0);
			Bow = M.HeightAt(4.0 + 0.1 * K + 0.4, 4.0);
		}
		SIMTEST_CHECK(Bow > Bow1 * 1.5, ("the bow wave builds as it is pushed (" + std::to_string(Bow1) + " to " + std::to_string(Bow) + " m)").c_str());
		SIMTEST_CHECK(std::llabs(MudSum(M)) <= 30, "still nothing lost after pushing it on");
	}
	{
		// Dry ground: most is pressed firm; small berms.
		FDigMap M(C);
		M.Plough(4.0, 4.0, 0.1, 1, 0, 0.18, 0.2, 0.0);
		const long long Pressed = 0;
		(void)Pressed;
		SIMTEST_CHECK(MudSum(M) < -50, "dry ground is pressed firm (most of it lost)");
	}
	{
		// A metre deep (Dead Iron's map stops at 51 cm).
		FDigMap M(C);
		M.Plough(1.0, 1.0, 1.0, 0, 1, 0.25, 0.3, 1.0);
		SIMTEST_NEAR(M.DepthAt(1.0, 1.0), 1.0, 0.01, "a metre deep");
		FDigMap Old{FDigConfig()};
		Old.Press(1.0, 1.0, 1.0);
		SIMTEST_NEAR(Old.DepthAt(1.0, 1.0), 0.51, 1e-9, "Dead Iron's own map still stops at 51 cm");
	}
	{
		// Slumping: wet mud sags toward a low angle, dry stands; mud is kept.
		FSoftGround Wet, Dry;
		Wet.Soft = 0.9;
		Dry.Soft = 0.1;
		FDigConfig W = C;
		W.KeepWet = 0;
		FDigMap A(W), B(W);
		A.Plough(4.0, 4.0, 0.5, 1, 0, 0.18, 0.2, 1.0);
		B.Plough(4.0, 4.0, 0.5, 1, 0, 0.18, 0.2, 1.0);
		const long long Sum0 = MudSum(A);
		const double Berm0 = A.HeightAt(4.0, 4.0 + 0.38);
		for (int K = 0; K < 40; ++K)
		{
			A.Slump(Wet);
			B.Slump(Dry);
		}
		SIMTEST_CHECK(MudSum(A) == Sum0, "slumping keeps the mud");
		SIMTEST_CHECK(A.DepthAt(4.0, 4.0) < 0.45 && A.HeightAt(4.0, 4.0 + 0.38) < Berm0, "wet: the rut fills a little and the berm sags");
		SIMTEST_CHECK(B.DepthAt(4.0, 4.0) > A.DepthAt(4.0, 4.0) + 0.03, "dry: the walls stand better");
		SIMTEST_CHECK(A.UnsettledCount() == 0, "and it comes to rest (nothing left to slump)");
		// Steepest step in the wet one is near its angle of rest.
		int Steepest = 0;
		for (int J = A.GridOf(3.0); J < A.GridOf(5.0); ++J)
			for (int I = A.GridOf(3.0); I < A.GridOf(5.0); ++I)
			{
				const int H0 = static_cast<int>(A.BermSteps(I, J)) - A.DepthSteps(I, J);
				const int H1 = static_cast<int>(A.BermSteps(I + 1, J)) - A.DepthSteps(I + 1, J);
				const int H2 = static_cast<int>(A.BermSteps(I, J + 1)) - A.DepthSteps(I, J + 1);
				Steepest = std::max({Steepest, std::abs(H0 - H1), std::abs(H0 - H2)});
			}
		const int Rest = static_cast<int>(std::lround((W.ReposeDry + (W.ReposeWet - W.ReposeDry) * 1.0) * W.Cell / W.Unit));
		SIMTEST_CHECK(Steepest <= Rest + 1, ("no step steeper than the angle of rest (" + std::to_string(Steepest) + " <= " + std::to_string(Rest + 1) + ")").c_str());
	}
	{
		// Over the wire: ploughs and slumps replay point for point; a joiner's snapshot holds steps over 255.
		FSoftGround G;
		G.Soft = 0.8;
		FDigMap Host(C), Copy(C);
		FDigReceiver Rx(Copy);
		SIMTEST_CHECK(Rx.OnSnapshot(DigWire::EncodeSnapshot(Host)[0]), "an empty map loads");
		for (int K = 0; K < 200; ++K)
		{
			const double A = K * 0.03;
			Host.Plough(2 + K * 0.05, 3 + std::sin(A) * 2, 0.2 + 0.6 * (K % 7) / 7.0, std::cos(A), std::sin(A) * 0.5, 0.2, 0.25, (K % 5) / 4.0);
			if (K % 10 == 0)
			{
				Host.Slump(G, 4);
				SIMTEST_CHECK(Rx.OnDelta(DigWire::TakeDelta(Host)), "a delta replays");
			}
		}
		for (int K = 0; K < 30; ++K) Host.Slump(G, 8);
		SIMTEST_CHECK(Rx.OnDelta(DigWire::TakeDelta(Host)), "the slumping replays");
		SIMTEST_CHECK(SameGround(Host, Copy), "the copy is point for point the host's, slumps and all");
		FDigMap Joiner(C);
		FDigReceiver Jx(Joiner);
		bool bOk = true;
		for (const auto& Chunk : DigWire::EncodeSnapshot(Host)) bOk = Jx.OnSnapshot(Chunk) && bOk;
		SIMTEST_CHECK(bOk && SameGround(Host, Joiner), "a joiner's snapshot holds the deep mud");
		int Deepest = 0;
		for (const int64_t Key : Host.Keys())
		{
			const uint16_t* D = Host.TileData(Key);
			for (int K = 0; K < DigTilePoints; ++K) Deepest = std::max(Deepest, static_cast<int>(D[K]));
		}
		SIMTEST_CHECK(Deepest * C.Unit > 0.51, "deeper than 51 cm somewhere along it");
		// The changed tiles since a revision (for rebuilt collision).
		const uint64_t Since = Host.Revision();
		int Before = 0;
		Host.ForEachChangedTile(Since, [&](int, int, double, double, double, double) { ++Before; });
		Host.Plough(40.3, 40.3, 0.3, 1, 0, 0.2, 0.25, 1.0);
		int After = 0;
		bool bRight = false;
		Host.ForEachChangedTile(Since, [&](int Ti, int Tj, double X0, double Z0, double X1, double Z1) {
			++After;
			bRight = bRight || (Ti == 5 && Tj == 5 && X0 <= 40.3 && X1 > 40.3 && Z0 <= 40.3 && Z1 > 40.3);
		});
		SIMTEST_CHECK(Before == 0 && After >= 1 && bRight, "a plough names the tile it changed, and only after its revision");
	}
}

// A wheel stands on the dug ground (MudContact::StandsAt): it drops into another's rut, rides up a berm, and its
// own sinkage counts only past the ground already pressed (the person, 0.13.0: "when someone drives over those
// ruts it doesn't affect their suspension at all"). And a rut's floor is never one even depth (MarkVariation).
void WheelOnDugGround()
{
	using namespace DeadIronSim;
	FDigConfig C;
	C.bDeep = true;
	C.MaxSteps = 600;
	FDigMap M(C);
	for (int K = 0; K < 40; ++K) M.Plough(10.0 + 0.1 * K, 10.0, 0.25, 1, 0, 0.18, 0.2, 0.3);
	const V3 F(1, 0, 0), S(0, 0, 1);
	const double R = 0.45, Hw = 0.12;
	const double InRut = MudContact::StandsAt(M, 12.0, 10.0, F, S, R, Hw, 0.05);
	const double Fresh = MudContact::StandsAt(M, 30.0, 30.0, F, S, R, Hw, 0.05);
	SIMTEST_CHECK(std::fabs(Fresh + 0.05) < 1e-9, "on fresh ground: the survey less its own sinkage, as before");
	SIMTEST_CHECK(InRut < -0.15, "in another's rut it stands on the rut's floor, well down");
	SIMTEST_CHECK(MudContact::StandsAt(M, 12.0, 10.0, F, S, R, Hw, 0.3) < InRut - 0.01, "sunk past the floor, lower still");
	double Most = -1, AtBerm = 0;
	for (double Z = 10.0; Z < 10.6; Z += 0.02)
	{
		const double H = M.HeightAt(12.0, Z);
		if (H > Most) { Most = H; AtBerm = Z; }
	}
	if (SIMTEST_CHECK(Most > 0.02, "the rut has a berm beside it"))
		SIMTEST_CHECK(MudContact::StandsAt(M, 12.0, AtBerm, F, S, R, Hw, 0.0) > 0.01, "on the berm it stands up on it");
	// Rolling across the rut's edge: its round meets the edge before its foot does (no sudden drop).
	const double Before = MudContact::StandsAt(M, 9.5, 10.0, F, S, R, Hw, 0.0), Edge = MudContact::StandsAt(M, 9.9, 10.0, F, S, R, Hw, 0.0);
	SIMTEST_CHECK(Before > -0.03 && Edge > InRut + 0.02, "its round eases it in over the rut's edge");
	double Lo = 1e9, Hi = -1e9;
	for (double X = 0; X < 20; X += 0.1)
	{
		const double V = MudContact::MarkVariation(X, 3.0);
		Lo = std::min(Lo, V);
		Hi = std::max(Hi, V);
	}
	SIMTEST_CHECK(Hi - Lo > 0.15 && Lo > 0.7 && Hi < 1.3, "the soil firmer and softer along a rut: its floor uneven");
}

/** A way's worn ground for the tests: a trough along z down x = 2 (10 cm), a ridge beside it, shallower wetter. */
struct FFakeWorn final : IWornGround
{
	double Change(double X, double Z, int Wet) const override
	{
		if (X < 0.5 || X > 3.5 || Z < 0 || Z > 16) return 0.0;
		const auto Bump = [](double U) { return std::fabs(U) >= 1 ? 0.0 : (1 - U * U) * (1 - U * U); };
		const double K = 1.0 - 0.15 * Wet;
		return -0.1 * Bump((X - 2.0) / 0.5) * (0.6 + 0.4 * K) + 0.03 * K * Bump((X - 2.9) / 0.25);
	}
	bool AnyIn(double X0, double Z0, double X1, double Z1) const override { return X1 >= 0.5 && X0 <= 3.5 && Z1 >= 0 && Z0 <= 16; }
};

void WornWays()
{
	SIMTEST_SECTION("Worn ways (Docs/Ground.md): the ways start worn; ruts, wire and wear level work on them");
	FDigConfig C;
	C.bWork = true;
	C.bDeep = true;
	C.MaxSteps = 600;
	FFakeWorn Worn;
	FDigMap Host(C);
	Host.SetWorn(&Worn);
	const double Unit = C.Unit;
	// Untouched ground reads as worn: no tile made, nothing sent.
	SIMTEST_CHECK(Host.Size() == 0 && Host.Outbox.empty(), "no tile and no op for the worn ground itself");
	SIMTEST_NEAR(Host.DepthAt(2.0625, 8.0625), -Worn.Change(2.0625, 8.0625, 0), Unit, "the trough's floor reads as worn (10 cm)");
	SIMTEST_NEAR(Host.HeightAt(2.0625, 8.0625), Worn.Change(2.0625, 8.0625, 0), Unit, "and its height below the survey");
	SIMTEST_CHECK(Host.HeightAt(2.9375, 8.0625) > 0.02, "the ridge beside it stands up");
	SIMTEST_CHECK(Host.DepthAt(6.0, 8.0) == 0 && Host.HeightAt(6.0, 8.0) == 0, "off the way: the survey");
	SIMTEST_CHECK(Host.AnyIn(1.0, 1.0, 2.0, 2.0) && !Host.AnyIn(10, 10, 12, 12), "AnyIn sees the way (so the drawing shows it)");
	// SampleChange agrees with HeightAt at the grid's points.
	{
		const int I0 = Host.GridOf(0.25), J0 = Host.GridOf(7.0), W = 40, H = 4;
		std::vector<float> Out(size_t(W) * H);
		Host.SampleChange(I0, J0, W, H, Out.data());
		std::vector<int> Depth(W * H, -1);
		std::vector<float> Both(W * H);
		Host.SampleChange(I0, J0, W, H, Both.data(), Depth.data());
		bool Matches = Both == Out;
		for (int J = 0; J < H; ++J)
			for (int I = 0; I < W; ++I)
				Matches &= Depth[J * W + I] == Host.DepthSteps(I0 + I, J0 + J);
		SIMTEST_CHECK(Matches, "batched shading depths and displacement match separate samples");
		double Worst = 0;
		for (int J = 0; J < H; ++J)
			for (int I = 0; I < W; ++I)
				Worst = std::max(Worst, std::fabs(Out[size_t(J) * W + I] - Host.HeightAt((I0 + I + 0.5) * C.Cell, (J0 + J + 0.5) * C.Cell)));
		SIMTEST_CHECK(Worst < 1e-6, "the drawing's sample is the worn ground, point for point");
	}
	// A wheel running in the trough no deeper than it is worn changes nothing.
	Host.Plough(2.0, 4.0, 0.08, 0, 1, 0.15, 0.2, 0.3);
	SIMTEST_CHECK(Host.Outbox.empty(), "a wheel in the trough, no deeper than it, leaves it as it was");
	SIMTEST_CHECK(Host.Size() > 0, "(its tile is made, seeded from the worn ground)");
	SIMTEST_NEAR(Host.HeightAt(2.9375, 4.0625), Worn.Change(2.9375, 4.0625, 0), 2 * Unit, "the seeded tile keeps the ridge: no seam");
	// Deeper: a rut in it, with its mud pushed aside.
	Host.Plough(2.0, 4.0, 0.16, 0, 1, 0.15, 0.2, 0.3);
	SIMTEST_CHECK(!Host.Outbox.empty() && Host.DepthAt(2.0625, 4.0625) > 0.15, "deeper than worn: ploughed down to 16 cm");
	// A wheel across the ridge flattens it.
	Host.Plough(2.9, 10.0, 0.0, 0, 1, 0.15, 0.2, 0.3);
	Host.Plough(2.9, 10.0, 0.01, 0, 1, 0.15, 0.2, 0.3);
	SIMTEST_CHECK(Host.HeightAt(2.9375, 10.0625) < 0.0, "a wheel over the ridge presses it down");

	// A client replays it all and comes out alike; the wear level goes as an op.
	FDigMap Client(C);
	Client.SetWorn(&Worn);
	FDigReceiver Rx(Client);
	Rx.OnSnapshot(DigWire::EncodeSnapshot(FDigMap(C))[0]);
	// (A fresh host's empty map first: the client then takes this host's deltas from op 0.)
	const std::vector<uint8_t> D1 = DigWire::TakeDelta(Host);
	SIMTEST_CHECK(Rx.OnDelta(D1), "the client takes the ploughs");
	auto Same = [&](const FDigMap& A, const FDigMap& B) {
		const int I0 = A.GridOf(0.0), J0 = A.GridOf(0.0), W = 40, H = 140;
		std::vector<float> Oa(size_t(W) * H), Ob(size_t(W) * H);
		A.SampleChange(I0, J0, W, H, Oa.data());
		B.SampleChange(I0, J0, W, H, Ob.data());
		return Oa == Ob;
	};
	SIMTEST_CHECK(Same(Host, Client), "the client's copy is the host's, point for point");
	const double TroughDry = Host.DepthAt(2.0625, 13.0625), RidgeDry = Host.HeightAt(2.9375, 13.0625);
	SIMTEST_CHECK(FDigMap::WornLevelOf(0.35) == 0 && FDigMap::WornLevelOf(0.66) == 1 && FDigMap::WornLevelOf(0.99) == IWornGround::Levels - 1,
		"the wear level by wetness: none as usual, from 'very wet' up");
	SIMTEST_CHECK(FDigMap::WornLevelOf(0.645, 1) == 1 && FDigMap::WornLevelOf(0.63, 1) == 0, "it is left only a little past its edge (no flapping)");
	Host.SetWornWet(4);
	SIMTEST_CHECK(Host.WornWet() == 4 && Host.Outbox.size() == 1 && Host.Outbox[0].Kind == FDigOp::EKind::Wear, "a new wear level is one op");
	SIMTEST_CHECK(Host.DepthAt(2.0625, 13.0625) < TroughDry && Host.HeightAt(2.9375, 13.0625) < RidgeDry, "really wet: the trough silts up, the ridge slumps");
	SIMTEST_CHECK(Host.DepthAt(2.0625, 4.0625) > 0.15, "but the rut ploughed into it stays as it was");
	SIMTEST_NEAR(Host.HeightAt(2.9375, 4.875), Worn.Change(2.9375, 4.875, 4), 2 * Unit, "untouched ground in a made tile takes the new level too");
	SIMTEST_CHECK(Rx.OnDelta(DigWire::TakeDelta(Host)) && Client.WornWet() == 4 && Same(Host, Client), "the client takes the new level and stays alike");
	// A player joining now gets the level with the map.
	FDigMap Joiner(C);
	Joiner.SetWorn(&Worn);
	FDigReceiver Jx(Joiner);
	bool bOk = true;
	for (const auto& Chunk : DigWire::EncodeSnapshot(Host, 4096)) bOk = bOk && Jx.OnSnapshot(Chunk);
	SIMTEST_CHECK(bOk && Joiner.WornWet() == 4 && Same(Host, Joiner), "a joiner's snapshot carries the wear level: alike");
	// Forgotten tiles go back to worn ground, not to flat.
	for (const int64_t Key : Host.Keys()) Host.Forget(Key);
	SIMTEST_NEAR(Host.DepthAt(2.0625, 4.0625), -Worn.Change(2.0625, 4.0625, 4), 2 * Unit, "a rut weathered away leaves the way as worn");
	// No worn ways: exactly as before (Dead Iron's goldens run with none).
	FDigMap Plain(C);
	SIMTEST_CHECK(Plain.HeightAt(2.0, 8.0) == 0 && !Plain.AnyIn(0, 0, 4, 16), "with no worn ways the map is as it always was");
}

int main()
{
	GoldenAgainstDeadIron();
	PressHoldsAndBlends();
	BermAndWheelsOver();
	Weathering();
	Shovel();
	SampleMatchesHeight();
	Wire();
	Survey();
	Window();
	Shade();
	WorkedGround();
	Speed();
	DeepMud();
	WheelOnDugGround();
	WornWays();
	return SimTest::Finish("ground_test");
}
