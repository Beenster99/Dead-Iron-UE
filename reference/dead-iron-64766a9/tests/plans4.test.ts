import { it } from 'vitest';
import { checkPlans } from './planCheck';

// The recovery plan check (W3), estates 41 to 50 of fifty, in the wettest weather: tests/planCheck.ts.
it('every truck in trouble on ten estates has a way home in the wettest weather', async () => {
  await checkPlans([16788, 24707, 32626, 40545, 48464, 56383, 64302, 72221, 80140, 88059]);
}, 300_000);
