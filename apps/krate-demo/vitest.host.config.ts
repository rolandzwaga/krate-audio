import { defineConfig } from "vitest/config";

// The opt-in host cases (specs/krate-demo-phase5/plan.md PD17): `npm run test:host` only. vitest.config.ts includes
// tests/unit/**/*.test.ts alone, so these files are never collected by the gate and never counted as skipped there;
// each throws at collection when its environment variables are missing (tests/host-real/real-host-env.ts).
export default defineConfig({
  test: { include: ["tests/host-real/**/*.test.ts"], environment: "node", testTimeout: 180_000 },
});
