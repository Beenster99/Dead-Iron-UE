import { it } from 'vitest';
import { checkPlans } from './planCheck';

// The recovery plan check (W3), estates 31 to 40 of fifty, in the wettest weather: tests/planCheck.ts.
it('every truck in trouble on ten estates has a way home in the wettest weather', async () => {
  await checkPlans([37589, 45508, 53427, 61346, 69265, 77184, 85103, 93022, 950, 8869]);
}, 300_000);
