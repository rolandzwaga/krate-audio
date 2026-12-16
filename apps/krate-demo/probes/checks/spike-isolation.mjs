// spike-isolation: the spike C++ carries no plugin knowledge and uses only the VST3 pathway (specs/krate-demo-phase1
// plan §3.8, spec SC-007, FR-001, FR-005, FR-007, FR-030; task T026).
//
//   node spike-isolation.mjs [--self-test] [--repo <root>]
//
// Scans apps/krate-demo/probes/ (comments stripped by lib/scan.mjs) and prints each hit as `relPath:line: pattern`.
// Exit 0 = clean, 1 = a hit (or a failed self-test case), 2 = a usage error. Node built-ins only.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { scanFiles, stripComments } from './lib/scan.mjs';

const SCAN_ROOT = 'apps/krate-demo/probes';
const SPIKE_DIR = `${SCAN_ROOT}/host-spike/`;
const SPIKE_SRC = `${SPIKE_DIR}src/`;
const EXTS = ['.cpp', '.h', '.hpp', 'CMakeLists.txt'];

export const RULE_IDS = ['include', 'cmake-target', 'class-id', 'param-id-arg', 'param-id-decl', 'step-file'];

// ---------------------------------------------------------------------------------------------------------------
// Rule 1 (include): an #include under host-spike/ that resolves to plugins/ or dsp/.
// Plan §3.8 resolves lexically from the file's directory, extern/vst3sdk and the repo root. A header that exists in
// KrateDSP's or KratePluginsShared's public include directory (dsp/CMakeLists.txt:23-26, plugins/shared/CMakeLists.txt
// :104-107) is a hit too, unless the file's own directory has it (the compiler finds a quoted local header first):
// otherwise `#include <krate/dsp/...>`, the canonical DSP include form, would slip through. One named allowance
// (specs/krate-demo-phase3 plan 3.6): an include resolving under plugins/shared/src/presentation/ is not a hit.
// ---------------------------------------------------------------------------------------------------------------
const LEXICAL_ROOTS = ['extern/vst3sdk', '.'];
const LIBRARY_INCLUDE_ROOTS = ['dsp/include', 'plugins/shared/src'];
// Allowance: the plugin-neutral Presentation API contract and its VST3 transport (Phase 3 FR-026); no plugin knowledge.
const ALLOWED_INCLUDE_PREFIX = 'plugins/shared/src/presentation/';
const INCLUDE_RE = /^[ \t]*#[ \t]*include[ \t]*(?:"([^"\n]+)"|<([^>\n]+)>)/gm;

const toSlashes = (p) => p.split(path.sep).join('/');

function underPluginsOrDsp(repoRoot, abs) {
  const rel = toSlashes(path.relative(repoRoot, abs));
  return /^(plugins|dsp)\//.test(rel) ? rel : null;
}

function resolveIncludeHit(repoRoot, relPath, header) {
  const rel = resolveInclude(repoRoot, relPath, header);
  return rel && !rel.startsWith(ALLOWED_INCLUDE_PREFIX) ? rel : null;
}

function resolveInclude(repoRoot, relPath, header) {
  const fileDir = path.dirname(path.join(repoRoot, relPath));
  for (const base of [fileDir, ...LEXICAL_ROOTS.map((r) => path.join(repoRoot, r))]) {
    const rel = underPluginsOrDsp(repoRoot, path.resolve(base, header));
    if (rel) return rel;
  }
  if (fs.existsSync(path.resolve(fileDir, header))) return null;
  for (const root of LIBRARY_INCLUDE_ROOTS) {
    const abs = path.resolve(repoRoot, root, header);
    if (fs.existsSync(abs)) return underPluginsOrDsp(repoRoot, abs);
  }
  return null;
}

// ---------------------------------------------------------------------------------------------------------------
// Rule 2 (cmake-target): host-spike CMake names KrateDSP, a plugins/shared target or a plugin target in
// target_link_libraries, add_dependencies or target_include_directories. The plugin names are read at run time: the
// directory names under plugins/ (except shared) and every add_library( name of each plugins/<x>/CMakeLists.txt.
// One named allowance (specs/krate-demo-phase3 plan 3.6): scan() drops krate_presentation_vst3 after targetNames.
// ---------------------------------------------------------------------------------------------------------------
const FIXED_TARGETS = ['KrateDSP', 'KratePluginsShared'];
// Allowance: the plugin-neutral Presentation API contract and its VST3 transport (Phase 3 FR-026); no plugin knowledge.
const ALLOWED_TARGET = 'krate_presentation_vst3';
const CMAKE_COMMAND_RE = /\b(target_link_libraries|add_dependencies|target_include_directories)\s*\(/gi;
const ADD_LIBRARY_RE = /\badd_library\s*\(\s*([A-Za-z0-9_.+-]+)/gi;

export function targetNames(repoRoot) {
  const names = new Set(FIXED_TARGETS);
  const pluginsDir = path.join(repoRoot, 'plugins');
  if (!fs.existsSync(pluginsDir)) return [...names];
  for (const entry of fs.readdirSync(pluginsDir, { withFileTypes: true })) {
    if (!entry.isDirectory()) continue;
    if (entry.name !== 'shared') names.add(entry.name);
    const cmake = path.join(pluginsDir, entry.name, 'CMakeLists.txt');
    if (!fs.existsSync(cmake)) continue;
    const code = stripComments(fs.readFileSync(cmake, 'utf8'), 'cmake');
    for (const m of code.matchAll(ADD_LIBRARY_RE)) names.add(m[1]);
  }
  return [...names];
}

const escapeRe = (s) => s.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');

// End (exclusive) of the argument list whose '(' is at `open`.
function closingParen(code, open) {
  let depth = 0;
  for (let i = open; i < code.length; i++) {
    if (code[i] === '(') depth++;
    else if (code[i] === ')' && --depth === 0) return i;
  }
  return code.length;
}

// ---------------------------------------------------------------------------------------------------------------
// Rules 3 to 5, on host-spike/src/: Profundum's class IDs as hex text (plugins/profundum/src/plugin_ids.h:107-108;
// any case, any separators: GUID dashes, FUID "0x..., 0x..." words, braces, spaces); a covered parameter ID as the
// literal first argument of a parameter call; a ParamID initialised with a numeric literal (tasks.md rule 6, which
// covers the plan's covered-ID initialiser).
// ---------------------------------------------------------------------------------------------------------------
const CLASS_IDS = [
  { name: 'processor', hex: '94C64960F7E844BEB439A0F395AF84C9' },
  { name: 'controller', hex: '449C9192E39F4DA0AD6E7BCA260F4CA0' },
];
const ID_SEPARATOR = '(?:[\\s,{}_-]|0[xX])*';
const CLASS_ID_RES = CLASS_IDS.map(({ name, hex }) => ({
  name,
  re: new RegExp(`(?<![0-9A-Fa-f])${hex.split('').join(ID_SEPARATOR)}(?![0-9A-Fa-f])`, 'gi'),
}));

const COVERED_IDS = '0|1|100|105|420|1001|1002';
const PARAM_CALLS = 'setParamNormalized|getParamNormalized|addParameterData|getParamStringByValue|getParameterInfo';
const PARAM_ARG_RE = new RegExp(
  `\\b(${PARAM_CALLS})\\s*\\(\\s*(${COVERED_IDS})(?:[uU][lL]{0,2}|[lL]{1,2}[uU]?)?\\s*[,)]`, 'g');
const PARAM_DECL_RE = /\bParamID\s+\w+\s*(?:=|\{)\s*[-+]?\(?\s*\d/g;

// ---------------------------------------------------------------------------------------------------------------
// Rule 6 (step-file), on host-spike/src/: the spike reads no probe-step file and waits for no person (FR-007).
// ---------------------------------------------------------------------------------------------------------------
const STEP_RES = [
  { re: /steps\//g, what: 'names steps/' },
  { re: /\bwait_for_user\b/g, what: 'names wait_for_user' },
  { re: /\b(?:ReadFile|CreateFile[AW]?|w?ifstream|_?w?fopen)\b[^;]*?\.json\b/g, what: 'reads a .json path' },
];

const lineAt = (code, index) => code.slice(0, index).split('\n').length;

function checkFile(repoRoot, file, names) {
  const { relPath, code } = file;
  const hits = [];
  const add = (index, pattern) => hits.push({ relPath, line: lineAt(code, index), pattern });
  if (!relPath.startsWith(SPIKE_DIR)) return hits;

  if (path.posix.basename(relPath) === 'CMakeLists.txt') {
    const nameRe = new RegExp(`(?<![A-Za-z0-9_])(${names.map(escapeRe).join('|')})(?![A-Za-z0-9_])`, 'gi');
    for (const cmd of code.matchAll(CMAKE_COMMAND_RE)) {
      const open = cmd.index + cmd[0].length - 1;
      const args = code.slice(open, closingParen(code, open));
      for (const m of args.matchAll(nameRe)) add(open + m.index, `cmake-target: ${cmd[1]} names ${m[1]}`);
    }
    return hits;
  }

  for (const m of code.matchAll(INCLUDE_RE)) {
    const header = m[1] ?? m[2];
    const rel = resolveIncludeHit(repoRoot, relPath, header);
    if (rel) add(m.index, `include: ${header} resolves to ${rel}`);
  }
  if (!relPath.startsWith(SPIKE_SRC)) return hits;

  for (const { name, re } of CLASS_ID_RES) {
    for (const m of code.matchAll(re)) add(m.index, `class-id: Profundum ${name} class ID as hex text`);
  }
  for (const m of code.matchAll(PARAM_ARG_RE)) add(m.index, `param-id-arg: covered ID ${m[2]} passed to ${m[1]}`);
  for (const m of code.matchAll(PARAM_DECL_RE)) add(m.index, 'param-id-decl: ParamID initialised with a numeric literal');
  for (const { re, what } of STEP_RES) {
    for (const m of code.matchAll(re)) add(m.index, `step-file: ${what}`);
  }
  return hits;
}

/** Every hit under apps/krate-demo/probes/ of `repoRoot`, as { relPath, line, pattern }, in file then line order. */
export function scan({ repoRoot }) {
  const names = targetNames(repoRoot).filter((n) => n !== ALLOWED_TARGET);
  const hits = [];
  for (const file of scanFiles({ repoRoot, roots: [SCAN_ROOT], exts: EXTS })) hits.push(...checkFile(repoRoot, file, names));
  return hits.sort((a, b) => (a.relPath === b.relPath ? a.line - b.line : a.relPath < b.relPath ? -1 : 1));
}

// ---------------------------------------------------------------------------------------------------------------
// The pattern table's fixtures, shared by --self-test and spike-isolation.test.mjs. `file` places the text:
// 'src' = host-spike/src/case.cpp, 'top' = host-spike/case.h, 'cmake' = host-spike/CMakeLists.txt,
// 'outside' = probes/driver/case.cpp (outside the spike).
// ---------------------------------------------------------------------------------------------------------------
const FIXTURE_FILES = {
  'plugins/fakeplug/CMakeLists.txt':
    'add_library(fakeplug_core STATIC core.cpp)\nadd_library(fakeplug_dsp INTERFACE)\n'
    + '# add_library(fakeplug_commented STATIC x.cpp)\n',
  'plugins/fakeplug/y.h': '#pragma once\n',
  'plugins/shared/CMakeLists.txt':
    'add_library(KratePluginsShared STATIC a.cpp)\nadd_library(krate_presentation_vst3 STATIC t.cpp)\n',
  'plugins/shared/src/preset/p.h': '#pragma once\n',
  'plugins/shared/src/preset/preset_manager.h': '#pragma once\n',
  'plugins/shared/src/presentation/vst3/presentation_host_adapter.h': '#pragma once\n',
  'plugins/shared/src/local.h': '#pragma once\n',
  'dsp/include/krate/dsp/core/z.h': '#pragma once\n',
  'extern/vst3sdk/pluginterfaces/base/ftypes.h': '#pragma once\n',
  [`${SPIKE_SRC}local.h`]: '#pragma once\n',
};

const CASE_PATHS = {
  src: `${SPIKE_SRC}case.cpp`,
  top: `${SPIKE_DIR}case.h`,
  cmake: `${SPIKE_DIR}CMakeLists.txt`,
  outside: `${SCAN_ROOT}/driver/case.cpp`,
};

const TLL = 'target_link_libraries(krate_demo_host_spike PRIVATE';

export const CASES = [
  // include
  { rule: 'include', name: 'relative include of a plugins/ header', file: 'top', text: '#include "../../../../plugins/fakeplug/y.h"\n', hits: 1 },
  { rule: 'include', name: 'SDK include', file: 'src', text: '#include "pluginterfaces/base/ftypes.h"\n', hits: 0 },
  { rule: 'include', name: 'KrateDSP header through its include root', file: 'src', text: '#include <krate/dsp/core/z.h>\n', hits: 1 },
  { rule: 'include', name: 'shared header through its include root', file: 'src', text: '#include "preset/p.h"\n', hits: 1 },
  { rule: 'include', name: 'local header shadowing an include root', file: 'src', text: '#include "local.h"\n', hits: 0 },
  { rule: 'include', name: 'standard header', file: 'src', text: '#include <vector>\n', hits: 0 },
  { rule: 'include', name: 'plugins/ include in a line comment', file: 'top', text: '// #include "../../../../plugins/fakeplug/y.h"\n', hits: 0 },
  { rule: 'include', name: 'plugins/ include in a block comment', file: 'top', text: '/* #include "../../../../plugins/fakeplug/y.h" */\n', hits: 0 },
  { rule: 'include', name: 'caught include of a plugins/shared/src/preset header (Presentation API allowance)', file: 'src', text: '#include "preset/preset_manager.h"\n', hits: 1 },
  { rule: 'include', name: 'clean include of the Presentation API host adapter', file: 'src', text: '#include "presentation/vst3/presentation_host_adapter.h"\n', hits: 0 },
  // cmake-target
  { rule: 'cmake-target', name: 'links KrateDSP', file: 'cmake', text: `${TLL} KrateDSP)\n`, hits: 1, line: 1 },
  { rule: 'cmake-target', name: 'links KratePluginsShared', file: 'cmake', text: `${TLL} KratePluginsShared)\n`, hits: 1 },
  { rule: 'cmake-target', name: 'depends on a plugin target from the plugins/ directory name', file: 'cmake', text: 'add_dependencies(krate_demo_host_spike Fakeplug)\n', hits: 1 },
  { rule: 'cmake-target', name: 'links a plugin _core library from its add_library line', file: 'cmake', text: `${TLL} fakeplug_core)\n`, hits: 1 },
  { rule: 'cmake-target', name: 'multi-line link of a plugin _dsp library', file: 'cmake', text: `${TLL}\n    nlohmann_json::nlohmann_json\n    fakeplug_dsp)\n`, hits: 1, line: 3 },
  { rule: 'cmake-target', name: 'include directories of a plugin target', file: 'cmake', text: 'target_include_directories(krate_demo_host_spike PRIVATE $<TARGET_PROPERTY:fakeplug_core,INTERFACE_INCLUDE_DIRECTORIES>)\n', hits: 1 },
  { rule: 'cmake-target', name: 'links nlohmann_json', file: 'cmake', text: `${TLL} nlohmann_json::nlohmann_json)\n`, hits: 0 },
  { rule: 'cmake-target', name: 'a name not on an add_library line', file: 'cmake', text: `${TLL} fakeplug_other fakeplug_commented)\n`, hits: 0 },
  { rule: 'cmake-target', name: 'KrateDSP outside a link command', file: 'cmake', text: 'message(STATUS "KrateDSP")\n', hits: 0 },
  { rule: 'cmake-target', name: 'link in a line comment', file: 'cmake', text: `# ${TLL} KrateDSP)\n`, hits: 0 },
  { rule: 'cmake-target', name: 'link in a bracket comment', file: 'cmake', text: `#[[ ${TLL} KrateDSP) ]]\n`, hits: 0 },
  { rule: 'cmake-target', name: 'caught link of KratePluginsShared (Presentation API allowance)', file: 'cmake', text: `${TLL} krate_presentation_vst3 KratePluginsShared)\n`, hits: 1 },
  { rule: 'cmake-target', name: 'clean link of krate_presentation_vst3', file: 'cmake', text: `${TLL} krate_presentation_vst3)\n`, hits: 0 },
  // class-id
  { rule: 'class-id', name: 'processor ID with dashes, upper case', file: 'src', text: 'auto u = "94C64960-F7E8-44BE-B439-A0F395AF84C9";\n', hits: 1 },
  { rule: 'class-id', name: 'processor ID without dashes, lower case', file: 'src', text: 'auto u = "94c64960f7e844beb439a0f395af84c9";\n', hits: 1 },
  { rule: 'class-id', name: 'processor ID as FUID words', file: 'src', text: 'FUID id(0x94C64960, 0xF7E844BE, 0xB439A0F3, 0x95AF84C9);\n', hits: 1 },
  { rule: 'class-id', name: 'controller ID', file: 'src', text: 'auto u = "449C9192E39F4DA0AD6E7BCA260F4CA0";\n', hits: 1 },
  { rule: 'class-id', name: 'another class ID', file: 'src', text: 'auto u = "94C64960F7E844BEB439A0F395AF84C8";\n', hits: 0 },
  { rule: 'class-id', name: 'processor ID in a line comment', file: 'src', text: '// 94C64960-F7E8-44BE-B439-A0F395AF84C9\n', hits: 0 },
  { rule: 'class-id', name: 'processor ID in a block comment', file: 'src', text: '/* 94C64960F7E844BEB439A0F395AF84C9 */\n', hits: 0 },
  { rule: 'class-id', name: 'processor ID outside the spike', file: 'outside', text: 'auto u = "94C64960F7E844BEB439A0F395AF84C9";\n', hits: 0 },
  // param-id-arg
  { rule: 'param-id-arg', name: 'getParamNormalized(105)', file: 'src', text: 'auto v = c->getParamNormalized(105);\n', hits: 1 },
  { rule: 'param-id-arg', name: 'setParamNormalized(1001, value)', file: 'src', text: 'c->setParamNormalized(1001u, 0.5);\n', hits: 1 },
  { rule: 'param-id-arg', name: 'addParameterData(420, index)', file: 'src', text: 'q->addParameterData (420, idx);\n', hits: 1 },
  { rule: 'param-id-arg', name: 'getParamNormalized(id)', file: 'src', text: 'auto v = c->getParamNormalized(id);\n', hits: 0 },
  { rule: 'param-id-arg', name: 'a literal value, not the ID', file: 'src', text: 'c->setParamNormalized(id, 1);\n', hits: 0 },
  { rule: 'param-id-arg', name: 'an uncovered literal', file: 'src', text: 'auto v = c->getParamNormalized(1050);\n', hits: 0 },
  { rule: 'param-id-arg', name: 'getParamNormalized(105) in a comment', file: 'src', text: '// auto v = c->getParamNormalized(105);\n', hits: 0 },
  // param-id-decl
  { rule: 'param-id-decl', name: 'ParamID pid = 1001;', file: 'src', text: 'ParamID pid = 1001;\n', hits: 1 },
  { rule: 'param-id-decl', name: 'Vst::ParamID pid{0};', file: 'src', text: 'Steinberg::Vst::ParamID pid{0};\n', hits: 1 },
  { rule: 'param-id-decl', name: 'ParamID pid = kNoParamId;', file: 'src', text: 'ParamID pid = kNoParamId;\n', hits: 0 },
  { rule: 'param-id-decl', name: 'ParamID from JSON', file: 'src', text: 'ParamID pid = params.at("id").get<ParamID>();\n', hits: 0 },
  { rule: 'param-id-decl', name: 'ParamID pid = 1001; in a comment', file: 'src', text: '/* ParamID pid = 1001; */\n', hits: 0 },
  // step-file
  { rule: 'step-file', name: 'a steps/ path', file: 'src', text: 'const char* p = "steps/x.json";\n', hits: 1 },
  { rule: 'step-file', name: 'wait_for_user', file: 'src', text: 'bool wait_for_user = false;\n', hits: 1 },
  { rule: 'step-file', name: 'ifstream on a .json path', file: 'src', text: 'std::ifstream f("a.json");\n', hits: 1 },
  { rule: 'step-file', name: 'ReadFile on a pipe handle', file: 'src', text: 'ReadFile(h, buf, n, &got, nullptr);\n', hits: 0 },
  { rule: 'step-file', name: 'steps/ and wait_for_user in comments', file: 'src', text: '// steps/x.json\n/* wait_for_user; std::ifstream f("a.json"); */\n', hits: 0 },
];

/** Writes the fake repo layout every case runs in: a fake plugin, the shared and DSP include roots, an SDK header. */
export function writeFixtureTree(root) {
  for (const [rel, text] of Object.entries(FIXTURE_FILES)) {
    const full = path.join(root, ...rel.split('/'));
    fs.mkdirSync(path.dirname(full), { recursive: true });
    fs.writeFileSync(full, text);
  }
}

/** Writes one case's file into a writeFixtureTree root, scans the root, removes the file, and returns its hits. */
export function runCase(root, c) {
  const rel = CASE_PATHS[c.file];
  if (!rel) throw new Error(`case '${c.name}': unknown file kind '${c.file}'`);
  const full = path.join(root, ...rel.split('/'));
  fs.mkdirSync(path.dirname(full), { recursive: true });
  fs.writeFileSync(full, c.text);
  try {
    return scan({ repoRoot: root }).filter((h) => h.relPath === rel);
  } finally {
    fs.rmSync(full);
  }
}

/** Runs every case in a temporary tree; returns the failure messages (empty = pass). */
export function selfTest() {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-spike-isolation-self-'));
  const failures = [];
  try {
    writeFixtureTree(root);
    for (const c of CASES) {
      const hits = runCase(root, c);
      const wrongRule = hits.filter((h) => !h.pattern.startsWith(`${c.rule}:`));
      if (hits.length !== c.hits || wrongRule.length > 0) {
        failures.push(`${c.rule}: ${c.name}: expected ${c.hits} hit(s), got ${JSON.stringify(hits)}`);
      }
    }
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
  return failures;
}

function main(argv) {
  let repoRoot = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..', '..', '..');
  let selfTestOnly = false;
  for (let i = 0; i < argv.length; i++) {
    if (argv[i] === '--self-test') selfTestOnly = true;
    else if (argv[i] === '--repo' && argv[i + 1]) repoRoot = path.resolve(argv[++i]);
    else {
      console.error('usage: node spike-isolation.mjs [--self-test] [--repo <root>]');
      return 2;
    }
  }
  if (selfTestOnly) {
    const failures = selfTest();
    for (const f of failures) console.log(`self-test FAIL ${f}`);
    console.log(failures.length === 0 ? `self-test: ${CASES.length} cases passed` : `self-test: ${failures.length} failed`);
    return failures.length === 0 ? 0 : 1;
  }
  const hits = scan({ repoRoot });
  for (const h of hits) console.log(`${h.relPath}:${h.line}: ${h.pattern}`);
  console.log(hits.length === 0 ? 'spike-isolation: clean' : `spike-isolation: ${hits.length} hit(s)`);
  return hits.length === 0 ? 0 : 1;
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  process.exitCode = main(process.argv.slice(2));
}
