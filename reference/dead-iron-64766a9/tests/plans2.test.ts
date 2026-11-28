import { it } from 'vitest';
import { checkPlans } from './planCheck';

// The recovery plan check (W3), estates 21 to 30 of fifty, in the wettest weather: tests/planCheck.ts.
it('every truck in trouble on ten estates has a way home in the wettest weather', async () => {
  await checkPlans([58390, 66309, 74228, 82147, 90066, 97985, 5913, 13832, 21751, 29670]);
}, 300_000);
