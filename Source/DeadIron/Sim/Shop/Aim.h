// What the eyes are on at the shed's east wall, where the parts book hangs a hand's width from the
// noticeboard (Docs/Shop.md), plain C++17 with no Unreal types.
//
// The person, 0.7.1: "the click spot for the shop catalogue is very fussy and often selects the
// noticeboard, please make it easier to click on the catalogue". Both were found by how squarely the
// eyes were on a thing's middle, the nearer middle winning, so a step towards the board gave the board
// the click with the crosshair on the book. Now:
//
//   - THE BOOK'S CLICK BOX is its own box (the backboard, the shelf, the books on it and the telephone
//     over them) grown by Grow on every side. A look that passes through it within reach is on the book.
//   - THE BOOK COMES FIRST: with the look through that box, the noticeboard beside it does not take the
//     click, however near its middle is.
//   - NEAR MISSES still count: a look within Cone of the book's middle is on the book too, unless the
//     look passes through the noticeboard's own box (then it is the board that is meant).
#pragma once

#include <algorithm>
#include <cmath>

namespace DeadIronShop
{
struct AimV
{
	double x = 0.0, y = 0.0, z = 0.0;
};

struct AimBox
{
	AimV Lo, Hi;
	AimV Mid() const { return {(Lo.x + Hi.x) / 2, (Lo.y + Hi.y) / 2, (Lo.z + Hi.z) / 2}; }
	AimBox Grown(double By) const { return {{Lo.x - By, Lo.y - By, Lo.z - By}, {Hi.x + By, Hi.y + By, Hi.z + By}}; }
};

struct AimRule
{
	double Grow = 14.0;    // cm the book's click box is bigger than the book, every side
	double Cone = 0.9;     // the cosine a near miss must be within of the book's middle (about 26 degrees)
};

// Where a look from Eye along Dir (a unit vector) first meets Box: the distance in T (0 with the eye
// inside it). False: it passes it by, or the box is behind.
inline bool LookMeets(const AimV& Eye, const AimV& Dir, const AimBox& Box, double& T)
{
	double T0 = 0.0, T1 = 1e18;
	const double E[3] = {Eye.x, Eye.y, Eye.z}, D[3] = {Dir.x, Dir.y, Dir.z};
	const double Lo[3] = {Box.Lo.x, Box.Lo.y, Box.Lo.z}, Hi[3] = {Box.Hi.x, Box.Hi.y, Box.Hi.z};
	for (int I = 0; I < 3; ++I)
	{
		if (std::fabs(D[I]) < 1e-9)
		{
			if (E[I] < Lo[I] || E[I] > Hi[I]) return false;
			continue;
		}
		double A = (Lo[I] - E[I]) / D[I], B = (Hi[I] - E[I]) / D[I];
		if (A > B) std::swap(A, B);
		T0 = std::max(T0, A);
		T1 = std::min(T1, B);
		if (T0 > T1) return false;
	}
	T = T0;
	return true;
}

// Whether a look from Eye along Dir is on the parts book (Book: its own box), with Reach cm of arm and
// the noticeboards' own boxes in Boards. Dist: how far the book is along the look (what it claims the
// click with). bSquare: the look passes through the click box itself (the book then comes before the
// noticeboard, whatever the board's own rule finds).
inline bool OnBook(const AimV& Eye, const AimV& Dir, double Reach, const AimBox& Book, const AimBox* Boards, int BoardCount, double& Dist, bool& bSquare,
	const AimRule& Rule = AimRule())
{
	bSquare = false;
	double T = 0.0;
	if (LookMeets(Eye, Dir, Book.Grown(Rule.Grow), T) && T < Reach)
	{
		bSquare = true;
		Dist = T;
		return true;
	}
	const AimV Mid = Book.Mid();
	const AimV To{Mid.x - Eye.x, Mid.y - Eye.y, Mid.z - Eye.z};
	const double D = std::sqrt(To.x * To.x + To.y * To.y + To.z * To.z);
	if (D >= Reach || D < 1.0 || (To.x * Dir.x + To.y * Dir.y + To.z * Dir.z) / D < Rule.Cone) return false;
	for (int I = 0; I < BoardCount; ++I)
		if (LookMeets(Eye, Dir, Boards[I], T) && T < Reach) return false;
	Dist = D;
	return true;
}
} // namespace DeadIronShop
