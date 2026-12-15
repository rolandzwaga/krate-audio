# SC-014 record: contracts package, Ajv 8.20.0, lockfile (T001, repeated at the close by T062)

**Date:** 2026-12-15 · **Commit:** `a503386c49a9df2cfa2bc89b974eb3a012431fde` (`feat/krate-demo`, files uncommitted)
**Machine:** Windows 11, Node v24.23.0, npm 12.2.3 · **FR / SC:** FR-057, FR-061 (setup), SC-014.

## Close-time result (T062): PASS

Every check of T001 was run again at the close. All hold; the lockfile and its package list are unchanged from T001.

| Check | Exit | Result |
|---|---|---|
| `npm ci --prefix apps/krate-demo/contracts` (FR-061 setup) | 0 | `added 5 packages, and audited 6 packages in 2s` · `found 0 vulnerabilities` |
| The SC-014 `node -e` check of section 1 below | 0 | passes |
| Lockfile: `lockfileVersion === 3`, `packages["node_modules/ajv"].version === "8.20.0"`, every other package one of the four expected, none with `hasInstallScript` | 0 | `lockfileVersion 3`, `ajv 8.20.0`, `bad 0` (0 unexpected packages, 0 install scripts) |
| Installed copy: `node -p "require('./apps/krate-demo/contracts/node_modules/ajv/package.json').version"` | 0 | `8.20.0` |
| `git check-ignore -q apps/krate-demo/contracts/node_modules/` | 0 | ignored |
| `git status --porcelain --untracked-files=all apps/krate-demo/contracts` | 0 | 58 untracked paths (the package, lockfile, 15 schemas, fixtures and the four `.mjs`); none contains `node_modules` |

Lockfile root entry: `{"name":"krate-demo-contracts","devDependencies":{"ajv":"8.20.0"}}`.

Package list read from the lockfile at the close:

```
node_modules/ajv 8.20.0 MIT dev=true hasInstallScript=false matches
node_modules/fast-deep-equal 3.1.3 MIT dev=true hasInstallScript=false matches
node_modules/fast-uri 3.1.9 BSD-3-Clause dev=true hasInstallScript=false matches
node_modules/json-schema-traverse 1.0.0 MIT dev=true hasInstallScript=false matches
node_modules/require-from-string 2.0.2 MIT dev=true hasInstallScript=false matches
```

## 1. Failing check first (T001, before `package.json` existed)

```
node -e "const p=require('./apps/krate-demo/contracts/package.json');const d=p.devDependencies||{};if(Object.keys(d).length!==1||d.ajv!=='8.20.0'||p.scripts||p.dependencies)process.exit(1)"
```

Exit 1: `Error: Cannot find module './apps/krate-demo/contracts/package.json'`.

## 2. Package and lockfile (T001)

`apps/krate-demo/contracts/package.json` written exactly as tasks.md T001 step 1 (no `scripts`, no `dependencies`).

| Command | Exit | Output |
|---|---|---|
| `npm install --prefer-offline --prefix apps/krate-demo/contracts` (creates the lockfile, once) | 0 | `added 5 packages, and audited 6 packages in 7s` · `found 0 vulnerabilities` |
| `npm ci --prefix apps/krate-demo/contracts` (the FR-061 setup from then on) | 0 | `added 5 packages, and audited 6 packages in 2s` · `found 0 vulnerabilities` |

## 3. Package list from the lockfile

| Package | Version | License | Install script | Plan §5 expectation |
|---|---|---|---|---|
| `node_modules/ajv` | 8.20.0 | MIT | no | 8.20.0 (binds, FR-057) |
| `node_modules/fast-deep-equal` | 3.1.3 | MIT | no | 3.1.3, matches |
| `node_modules/fast-uri` | 3.1.9 | BSD-3-Clause | no | 3.1.9, matches |
| `node_modules/json-schema-traverse` | 1.0.0 | MIT | no | 1.0.0, matches |
| `node_modules/require-from-string` | 2.0.2 | MIT | no | 2.0.2, matches |

Five packages, all `dev`. No transitive version differs from plan §5.

## 4. git outputs

`git check-ignore -q apps/krate-demo/contracts/node_modules/`: exit 0, no output (`.gitignore:93`, `node_modules/`).

At T001, `git status --porcelain --untracked-files=all apps/krate-demo/contracts` listed only:

```
?? apps/krate-demo/contracts/package-lock.json
?? apps/krate-demo/contracts/package.json
```

At the close it lists those two plus the 56 files of `presentation/` (schemas, fixtures, `.mjs`); the full list is in
`records/sc015-scope.md`. No line contains `node_modules`.
