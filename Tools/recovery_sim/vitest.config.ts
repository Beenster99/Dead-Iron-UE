// Runs record_recovery.rec.ts with Dead Iron's own vitest, from inside a Dead Iron checkout.
import { defineConfig } from 'vitest/config';
export default defineConfig({ test: { include: [`${__dirname}/*.rec.ts`], environment: 'node', testTimeout: 600000 } });
