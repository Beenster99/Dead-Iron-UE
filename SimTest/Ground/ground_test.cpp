// The dig map (Source/DeadIron/Sim/Ground): checked against Dead Iron's own dig.ts (golden data), the
// behaviour Dead Iron's tests/dig.test.ts and tests/kit.test.ts asked of it, and the wire.
#include "Ground/DigMap.h"
#include "Ground/DigWire.h"
#include "Ground/GroundSurvey.h"
#include "Ground/MudThrow.h"
#include "Ground/RutShade.h"
#include "Ground/RutWindow.h"

#include "simtest.h"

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
			const uint8_t* Dx = X.TileData(Key);
			const uint8_t* Dy = Y.TileData(Key);
			bool bEmpty = true;
			for (int K = 0; K < 2 * DigTilePoints; ++K) bEmpty = bEmpty && Dx[K] == 0;
			if (!Dy)
			{
				if (!bEmpty) return false;
				continue;
			}
			if (std::memcmp(Dx, Dy, 2 * DigTilePoints) != 0) return false;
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

void Mud()
{
	SIMTEST_SECTION("Thrown mud: a spinning wheel on soft ground throws clods that fall");
	const V3 At(0, 0, 0), Back(0, 0, 1), Side(1, 0, 0);
	auto Flat = [](double, double) { return 0.0; };
	{
		FMudThrow M;
		for (int K = 0; K < 60; ++K) M.Emit(At, Back, Side, 0.3, 0.8, 1.0 / 60);
		SIMTEST_CHECK(M.Flying() == 0, "a wheel barely slipping throws nothing");
		for (int K = 0; K < 60; ++K) M.Emit(At, Back, Side, 4, 0.1, 1.0 / 60);
		SIMTEST_CHECK(M.Flying() == 0, "nor does one spinning on firm ground");
	}
	FMudThrow M;
	// One second of a wheel spinning 4 m/s in mud of softness 0.6: 4 x 0.5 x 70 = 140 clods.
	for (int K = 0; K < 60; ++K) M.Emit(At, Back, Side, 4, 0.6, 1.0 / 60);
	SIMTEST_CHECK(std::abs(M.Flying() - 140) <= 1, "the rate is Dead Iron's: slip x (softness - 0.1) x 70 a second");
	double MinSize = 1, MaxSize = 0, Back0 = 0, LeastUp = 99;
	for (const FMudClod& C : M.Clods())
		if (C.Life > 0)
		{
			MinSize = std::min(MinSize, C.Size);
			MaxSize = std::max(MaxSize, C.Size);
			Back0 += C.Vel.z;
			LeastUp = std::min(LeastUp, C.Vel.y);
		}
	SIMTEST_CHECK(LeastUp > 1.19, "each is thrown up");
	SIMTEST_CHECK(MinSize >= 0.02 && MaxSize <= 0.11, "sizes between a speck and a clod");
	SIMTEST_CHECK(Back0 > 0, "thrown back, the way the tread goes");
	double Furthest = 0;
	for (int K = 0; K < 240 && M.Flying() > 0; ++K)
	{
		for (const FMudClod& C : M.Clods())
			if (C.Life > 0) Furthest = std::max(Furthest, C.Pos.z);
		M.Step(1.0 / 60, Flat);
	}
	SIMTEST_CHECK(M.Flying() == 0, "all of it comes down within its life");
	SIMTEST_CHECK(Furthest > 1.5 && Furthest < 8, "thrown a few metres behind the wheel");
	FMudThrow Full;
	for (int K = 0; K < 600; ++K) Full.Emit(At, Back, Side, 6, 1, 1.0 / 60);
	SIMTEST_CHECK(Full.Flying() == 900, "never more than the pool");
	const auto T0 = std::chrono::steady_clock::now();
	for (int K = 0; K < 100; ++K) Full.Step(1e-4, Flat);
	const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count() / 100;
	std::printf("       %.3f ms a frame for 900 clods\n", Ms);
	SIMTEST_CHECK(Ms < 0.5, "cheap: well under half a millisecond a frame");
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
	Mud();
	Speed();
	return SimTest::Finish("ground_test");
}
