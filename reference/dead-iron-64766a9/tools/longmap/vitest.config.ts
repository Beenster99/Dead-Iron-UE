import { defineConfig } from 'vitest/config';

// The long route's validation (docs/long-map-validation.md): `npm run validate:long`, and one seed driven: `npm run drive:long`.
export default defineConfig({
  test: { include: ['tools/longmap/validate.ts', 'tools/longmap/drive.ts'], environment: 'node', testTimeout: 3600000 },
});
