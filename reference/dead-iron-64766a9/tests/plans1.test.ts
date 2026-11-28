import { it } from 'vitest';
import { checkPlans } from './planCheck';

// The recovery plan check (W3), estates 11 to 20 of fifty, in the wettest weather: tests/planCheck.ts.
it('every truck in trouble on ten estates has a way home in the wettest weather', async () => {
  await checkPlans([79191, 87110, 95029, 2957, 10876, 18795, 26714, 34633, 42552, 50471]);
}, 300_000);
