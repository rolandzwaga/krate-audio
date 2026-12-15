# No AI, no network record (T022 script, FR-082, Cross-Cutting "No AI inside")

**Date:** 2026-12-15T17:51:16.820Z · **Commit:** `a503386c49a9df2cfa2bc89b974eb3a012431fde` · **Script:** `specs/krate-demo-phase2/evidence/check-no-ai-no-network.js`

| Check | Scope | Verdict |
|---|---|---|
| Lockfile packages within {ajv, fast-deep-equal, fast-uri, json-schema-traverse, require-from-string} | `apps/krate-demo/contracts/package-lock.json`, 5 packages | PASS |
| No package name matches `/openai\|anthropic\|langchain\|ollama\|mistral\|cohere\|gemini\|speech\|tts\|mcp/i` | same | PASS |
| No import of `http` / `node:http`, `https` / `node:https`, `net` / `node:net`, `tls` / `node:tls`, `dgram` / `node:dgram` | `apps/krate-demo/contracts/presentation/`, 4 files | PASS |
| No `fetch(` outside a comment | same | PASS |

**Overall:** PASS

## Files scanned

- `apps/krate-demo/contracts/presentation/lib/bound-table.mjs`
- `apps/krate-demo/contracts/presentation/lib/doc-requirements.mjs`
- `apps/krate-demo/contracts/presentation/lib/wire-checks.mjs`
- `apps/krate-demo/contracts/presentation/presentation-wire.test.mjs`
