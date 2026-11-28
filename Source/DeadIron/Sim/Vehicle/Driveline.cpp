#include "Driveline.h"

#include <cmath>
#include <utility>

namespace DeadIronSim
{
// (Named, not anonymous: Unreal builds several .cpp files as one, and anonymous namespaces would meet.)
namespace DrivelineDetail
{
// Gaussian elimination with pivoting (driveline.ts solve): the matrix is small and well behaved.
void SolveLinear(int n, std::array<std::array<double, MaxSpin>, MaxSpin>& m, std::array<double, MaxSpin>& rhs, std::array<double, MaxSpin>& x)
{
	for (int col = 0; col < n; col++)
	{
		int p = col;
		for (int r = col + 1; r < n; r++)
			if (std::fabs(m[r][col]) > std::fabs(m[p][col])) p = r;
		if (p != col)
		{
			std::swap(m[p], m[col]);
			std::swap(rhs[p], rhs[col]);
		}
		const double d = m[col][col];
		for (int r = col + 1; r < n; r++)
		{
			const double f = m[r][col] / d;
			if (!f) continue;
			for (int c = col; c < n; c++) m[r][c] -= f * m[col][c];
			rhs[r] -= f * rhs[col];
		}
	}
	for (int r = n - 1; r >= 0; r--)
	{
		double s = rhs[r];
		for (int c = r + 1; c < n; c++) s -= m[r][c] * x[c];
		x[r] = s / m[r][r];
	}
}
} // namespace DrivelineDetail
using namespace DrivelineDetail;

void DrivelineProblem::Solve(double Dt, std::array<double, MaxSpin>& X)
{
	const int n = N;
	// 0 gripping; +1 / -1 slipping at its limit that way.
	std::array<signed char, MaxCouplings> State{};
	std::array<std::array<double, MaxSpin>, MaxSpin> M;
	std::array<double, MaxSpin> Rhs;
	for (int i = 0; i < n; i++) X[i] = Omega[i];
	for (int Round = 0; Round < 8; Round++)
	{
		// (I/dt + sum k a a^T) x = I/dt omega + torque - sum k b a - sum sign limit a
		for (int i = 0; i < n; i++)
		{
			M[i].fill(0.0);
			M[i][i] = Inertia[i] / Dt;
			Rhs[i] = (Inertia[i] / Dt) * Omega[i] + Torque[i];
		}
		for (int ci = 0; ci < NC; ci++)
		{
			const Coupling& c = C[ci];
			if (c.Limit <= 0) continue;
			if (State[ci] == 0)
			{
				for (int i = 0; i < n; i++)
				{
					if (!c.A[i]) continue;
					Rhs[i] -= c.K * c.B * c.A[i];
					for (int j = 0; j < n; j++)
						if (c.A[j]) M[i][j] += c.K * c.A[i] * c.A[j];
				}
			}
			else
			{
				for (int i = 0; i < n; i++)
					if (c.A[i]) Rhs[i] -= State[ci] * c.Limit * c.A[i];
			}
		}
		std::array<double, MaxSpin> Sol{};
		SolveLinear(n, M, Rhs, Sol);
		for (int i = 0; i < n; i++) X[i] = Sol[i];
		bool Changed = false;
		for (int ci = 0; ci < NC; ci++)
		{
			const Coupling& c = C[ci];
			if (c.Limit <= 0) continue;
			double s = c.B;
			for (int i = 0; i < n; i++) s += c.A[i] * X[i];
			const double Want = c.K * s;
			if (State[ci] == 0)
			{
				if (std::fabs(Want) > c.Limit)
				{
					State[ci] = Want > 0 ? 1 : -1;
					Changed = true;
				}
			}
			else if (Want * State[ci] < c.Limit)
			{
				// It no longer needs all its limit that way: it grips again.
				if (Want * State[ci] < c.Limit * 0.999)
				{
					State[ci] = 0;
					Changed = true;
				}
			}
		}
		if (!Changed) break;
	}
	for (int ci = 0; ci < NC; ci++)
	{
		Coupling& c = C[ci];
		if (c.Limit <= 0)
		{
			c.Out = 0;
			c.Slipping = false;
			continue;
		}
		double s = c.B;
		for (int i = 0; i < n; i++) s += c.A[i] * X[i];
		c.Slipping = State[ci] != 0;
		c.Out = State[ci] != 0 ? State[ci] * c.Limit : std::fmax(-c.Limit, std::fmin(c.Limit, c.K * s));
	}
}
} // namespace DeadIronSim
