import { it } from 'vitest';
import { checkPlans } from './planCheck';

// The recovery plan check (W3), estates 1 to 10 of fifty, in the wettest weather: tests/planCheck.ts.
it('every truck in trouble on ten estates has a way home in the wettest weather', async () => {
  await checkPlans([1, 7920, 15839, 23758, 31677, 39596, 47515, 55434, 63353, 71272]);
}, 300_000);
