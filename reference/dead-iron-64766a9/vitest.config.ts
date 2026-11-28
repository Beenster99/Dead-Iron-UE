import { defineConfig } from 'vitest/config';

// Tests run in plain Node: simulation code must never need a DOM or a WebGL context. The
// truck's whole model (suspension, driveline, mud, winch) runs there, so the tests drive her.
export default defineConfig({
  test: { include: ['tests/**/*.test.ts'], environment: 'node', testTimeout: 20000 },
});
