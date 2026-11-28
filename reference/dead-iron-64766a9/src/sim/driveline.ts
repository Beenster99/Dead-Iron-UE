/**
 * The driveline as a small network of spinning things joined by "grippy" couplings, solved
 * all at once each step.
 *
 * The spinning things are the engine and the four wheels. Between them sit couplings that
 * each try to bring some combination of speeds to zero, as hard as they can up to a limit:
 *
 *   the clutch          engine speed against gearbox input speed, up to what the clutch carries
 *   the transfer box    front prop shaft against rear (locked solid in four-wheel drive)
 *   the diff lock       left rear wheel against right rear (and left front against right front on a kind whose lock is both: CONFIG.truck.diffLock.front)
 *   each tyre           tread speed against ground speed, up to the tyre's grip
 *   each brake          a wheel against standing still, up to the brake's torque
 *   rolling and mud     the same, up to the drag's torque
 *   engine friction     the crank against standing still
 *
 * An open differential needs no coupling of its own: it is in how the clutch's torque is
 * shared (half to each wheel, whatever their speeds), which is exactly why a spinning wheel
 * takes the drive from the one with grip.
 *
 * Why solve it all at once: these couplings are very stiff (a locked diff doesn't give),
 * and stepping them one after another with a plain time step shakes itself to pieces. So
 * the step is written as a set of linear equations for the speeds at the END of the step
 * (implicit Euler), which is steady however stiff the couplings are. A coupling that would
 * need more than its limit is held at its limit instead (it slips) and the equations are
 * solved again; a few rounds settle which ones slip.
 */
export interface Coupling {
  /** The slip this coupling fights is sum(a[i] x speed[i]) + b. */
  a: number[];
  b: number;
  /** Torque (or force) per unit of slip while it grips. */
  k: number;
  /** The most it can carry. */
  limit: number;
  /** Out: what it carried this step (signed; positive when the slip was positive). */
  out: number;
  /** Out: whether it slipped (was at its limit). */
  slipping: boolean;
}

export const coupling = (a: number[], b: number, k: number, limit: number): Coupling => ({ a, b, k, limit, out: 0, slipping: false });

/**
 * One step. `inertia`, `omega` (speeds now, rad/s) and `torque` (steady torques this step:
 * combustion, the starter) are per spinning thing. Returns the speeds at the end of the step
 * and fills in each coupling's `out`. The torque a coupling puts on thing i is -a[i] x out.
 */
export function solveDriveline(inertia: number[], omega: number[], torque: number[], couplings: Coupling[], dt: number): number[] {
  const n = inertia.length;
  // 0: gripping; +1 / -1: slipping at its limit that way.
  const state = new Int8Array(couplings.length);
  let x = omega.slice();
  for (let round = 0; round < 8; round++) {
    // (I/dt + sum k a a^T) x = I/dt omega + torque - sum k b a - sum sign limit a
    const m: number[][] = [];
    const rhs: number[] = [];
    for (let i = 0; i < n; i++) {
      m.push(new Array<number>(n).fill(0));
      m[i][i] = inertia[i] / dt;
      rhs.push((inertia[i] / dt) * omega[i] + torque[i]);
    }
    couplings.forEach((c, ci) => {
      if (c.limit <= 0) return;
      if (state[ci] === 0) {
        for (let i = 0; i < n; i++) {
          if (!c.a[i]) continue;
          rhs[i] -= c.k * c.b * c.a[i];
          for (let j = 0; j < n; j++) if (c.a[j]) m[i][j] += c.k * c.a[i] * c.a[j];
        }
      } else {
        for (let i = 0; i < n; i++) if (c.a[i]) rhs[i] -= state[ci] * c.limit * c.a[i];
      }
    });
    x = solve(m, rhs);
    let changed = false;
    couplings.forEach((c, ci) => {
      if (c.limit <= 0) return;
      let s = c.b;
      for (let i = 0; i < n; i++) s += c.a[i] * x[i];
      const want = c.k * s;
      if (state[ci] === 0) {
        if (Math.abs(want) > c.limit) {
          state[ci] = want > 0 ? 1 : -1;
          changed = true;
        }
      } else if (want * state[ci] < c.limit) {
        // It no longer needs all its limit that way: it grips again.
        if (want * state[ci] < c.limit * 0.999) {
          state[ci] = 0;
          changed = true;
        }
      }
    });
    if (!changed) break;
  }
  couplings.forEach((c, ci) => {
    if (c.limit <= 0) {
      c.out = 0;
      c.slipping = false;
      return;
    }
    let s = c.b;
    for (let i = 0; i < n; i++) s += c.a[i] * x[i];
    c.slipping = state[ci] !== 0;
    c.out = state[ci] !== 0 ? state[ci] * c.limit : Math.max(-c.limit, Math.min(c.limit, c.k * s));
  });
  return x;
}

/** Gaussian elimination with pivoting (the matrix is small and well behaved). */
function solve(m: number[][], rhs: number[]): number[] {
  const n = rhs.length;
  for (let col = 0; col < n; col++) {
    let p = col;
    for (let r = col + 1; r < n; r++) if (Math.abs(m[r][col]) > Math.abs(m[p][col])) p = r;
    if (p !== col) {
      [m[p], m[col]] = [m[col], m[p]];
      [rhs[p], rhs[col]] = [rhs[col], rhs[p]];
    }
    const d = m[col][col];
    for (let r = col + 1; r < n; r++) {
      const f = m[r][col] / d;
      if (!f) continue;
      for (let c = col; c < n; c++) m[r][c] -= f * m[col][c];
      rhs[r] -= f * rhs[col];
    }
  }
  const x = new Array<number>(n).fill(0);
  for (let r = n - 1; r >= 0; r--) {
    let s = rhs[r];
    for (let c = r + 1; c < n; c++) s -= m[r][c] * x[c];
    x[r] = s / m[r][r];
  }
  return x;
}
