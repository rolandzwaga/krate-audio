#!/usr/bin/env node
//
// lint-plugin-state-paths.js
// =============================================================================
// Every Krate plugin has ONE state writer (Processor::getState) and ONE apply
// path (Processor::setState) for host state, preset save, preset load and the
// factory presets (specs/state-path-audit: report.md F1-F9, fix-plan.md T8).
//
// Why a lint: seven plugins saved presets only when the host's component
// handler answered IComponent, which real hosts do not (F1, a 0-byte preset
// in Plugin Buddy). Disrumpo and Membrum built presets from controller
// parameters (F2, F3), five generators hand-wrote the state format (F4), and
// seven plugins applied a browser load twice (F5). The tests hid every one.
//
// The behaviour is proven at run time by Krate::TestSupport::checkPresetStatePaths
// (tests/test_helpers/preset_state_paths_probe.h). This lint proves that every
// plugin runs that probe and uses the shared paths in
// plugins/shared/src/preset/preset_state_transport.h. It walks every directory
// under plugins/ (except shared), so a new plugin is checked from its first push.
//
// Checks per plugin:
//   probe                    a test under tests/ calls checkPresetStatePaths(, and a
//                            CMakeLists.txt of the plugin registers that test
//   state-request            the controller saves through the processor:
//                            setStateRequester( with requestProcessorState(,
//                            forwardStateBytes( in notify, no setStateProvider( left
//   processor-handler        src/processor forwards to handlePresetStateMessage(
//   no-icomponent-query      no IComponent query on the host's component handler
//                            anywhere under src/ (FUnknownPtr<...IComponent>,
//                            queryInterface(...IComponent::iid ...))
//   controller-state-writer  no component-state write in src/controller outside
//                            Controller::getState (which holds controller-only
//                            state): no IBStreamer write call and no call to the
//                            processor's state codec
//   load-single-path         every setLoadProvider( reaches
//                            loadPresetStateSinglePath( and never performEdit( or
//                            beginEdit( (the provider and the Controller::
//                            functions it calls, 3 levels deep, overloads included)
//   one-reader               (fix-plan Phase 5, T9.0) Processor::setState,
//                            Controller::setComponentState and every browser-load
//                            mirror reach the plugin's free readComponentState(
//                            (a Controller / Processor member of that name does not
//                            count), and no other code under src/ reads the
//                            component-state stream: no IBStreamer read and no call
//                            to the processor's reader codec (read/load/parse/decode
//                            functions taking an IBStream / IBStreamer that
//                            Processor::setState reaches, widened to their headers,
//                            so the load*ToController parsers count). Exempt:
//                            readComponentState and what it reaches, the codec's own
//                            bodies and helpers, Controller::setState and what it
//                            reaches (controller-only state)
//   generator                tools/<plugin>_preset_generator.cpp (Iterum:
//                            tools/preset_generator.cpp), when present, EITHER
//                            includes the plugin's processor header and calls
//                            getState(, OR calls the processor's state codec,
//                            resolved to the plugin (qualified, or its header
//                            included); no tools/ file defines a function named
//                            like the codec; and no tools/ file it includes writes
//                            state by hand (IBStreamer, BinaryWriter, serialize(,
//                            byte helpers such as writeI32 / writeF64, a byte vector
//                            filled with push_back / insert)
//
// "The processor's state codec": the write/save/serialize/encode functions that
// Processor::getState calls (following Processor:: members 3 levels deep),
// widened to every such function declared in the same header. For Membrum that
// is state_codec.h: writeKitBlob and writePadPresetBlob.
//
// Ratchet: tools/lint-plugin-state-paths-baseline.json lists today's
// violations, grouped by check, one repo-relative path per line (the plugin
// directory for a plugin-wide check, else the file). A violation that is not
// listed fails; a listed entry that is no longer violated fails too, so the
// list only shrinks. Each fix deletes its own entries by hand.
//
// Exemptions (EXEMPTIONS below, never the baseline): a load-single-path
// finding the static follow cannot rule out, but the behavioural probe does.
// Keyed by plugin, check, file (the setLoadProvider file) and function (the
// Controller member holding the beginEdit / performEdit), with a required
// reason. Honoured only when that plugin's tests call checkPresetStatePaths;
// an exemption that matches no finding is stale and fails, as does one
// without a reason. A one-reader exemption names a sub-preset reader of the
// codec (plugin, check 'one-reader', function, reason): it reads another
// stream than the component state, so its calls are not findings; stale when
// the function is no longer a reader of the codec.
//
// Usage:
//   node tools/lint-plugin-state-paths.js                  # report, exit 1 on violations
//   node tools/lint-plugin-state-paths.js --root <dir>     # lint another tree
//   node tools/lint-plugin-state-paths.js --print-baseline # print today's violations as a baseline (review it)
//   node tools/lint-plugin-state-paths.js --self-test      # check every rule on generated fixtures
//
// Exit codes: 0 = clean, 1 = violations or stale baseline entries, 2 = internal error.
// =============================================================================

const fs = require('fs');
const os = require('os');
const path = require('path');

const CHECKS = [
  'probe',
  'state-request',
  'processor-handler',
  'no-icomponent-query',
  'controller-state-writer',
  'load-single-path',
  'one-reader',
  'generator',  // last: its block of the baseline belongs to the generator rewrites (T4)
];
const BASELINE_NAME = 'lint-plugin-state-paths-baseline.json';
const FOLLOW_DEPTH = 3;
// A reader nests deeper (Ruinae: setState > loadStateStream > loadStateBytes > readStatePacks > the pack loaders).
const READER_FOLLOW_DEPTH = 6;

const EXEMPTIONS = [
  {
    plugin: 'membrum',
    check: 'one-reader',
    function: 'readPadPresetBlob',
    reason: 'pad preset, not the component stream',
  },
];

/// An exemption's baseline-style key: plugin, check, then the file and function it names.
function exemptionKey(e) {
  return [e.plugin, e.check, e.file, e.function].filter((part) => part !== undefined).join(' ');
}
const WRITE_NAME = /^(?:write|save|serialize|encode)/i;
const READ_NAME = /^(?:read|load|parse|decode|deseriali[sz]e)/i;
const READER = 'readComponentState';
const KEYWORDS = new Set(['if', 'for', 'while', 'switch', 'return', 'sizeof', 'catch', 'alignof', 'decltype',
  'static_cast', 'reinterpret_cast', 'const_cast', 'dynamic_cast', 'new', 'delete', 'throw', 'co_return', 'else',
  'case', 'do', 'noexcept', 'static_assert', 'defined']);

function rel(root, file) {
  return path.relative(root, file).replace(/\\/g, '/');
}

function read(file) {
  return fs.readFileSync(file, 'utf8').replace(/\r\n/g, '\n');
}

function filesUnder(dir, exts) {
  if (!fs.existsSync(dir)) return [];
  const out = [];
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) out.push(...filesUnder(full, exts));
    else if (exts.includes(path.extname(entry.name))) out.push(full);
  }
  return out.sort();
}

/// The text with comments and string / char literal contents blanked to spaces. Lengths and newlines are kept, so
/// an offset in the result is an offset in the source.
function codeOnly(text) {
  const out = [];
  const n = text.length;
  const blank = (ch) => (ch === '\n' ? '\n' : ' ');
  let i = 0;
  while (i < n) {
    const c = text[i];
    const d = text[i + 1];
    if (c === '/' && d === '/') {
      while (i < n && text[i] !== '\n') out.push(' '), i++;
    } else if (c === '/' && d === '*') {
      out.push(' ', ' ');
      i += 2;
      while (i < n && !(text[i] === '*' && text[i + 1] === '/')) out.push(blank(text[i])), i++;
      if (i < n) out.push(' ', ' '), (i += 2);
    } else if (c === 'R' && d === '"' && !/\w/.test(text[i - 1] || '')) {
      const open = text.indexOf('(', i + 2);
      const delim = open === -1 ? '' : text.slice(i + 2, open);
      const end = open === -1 ? -1 : text.indexOf(`)${delim}"`, open);
      const stop = end === -1 ? n : end + delim.length + 2;
      out.push('R', '"');
      for (let k = i + 2; k < stop - 1; k++) out.push(blank(text[k]));
      if (stop - 1 > i + 1) out.push('"');
      i = stop;
    } else if (c === "'" && /[0-9A-Fa-f]/.test(text[i - 1] || '') && /[0-9A-Fa-f]/.test(d || '')) {
      out.push(c);  // a digit separator (1'000), not a char literal
      i++;
    } else if (c === '"' || c === "'") {
      out.push(c);
      i++;
      while (i < n && text[i] !== c && text[i] !== '\n') {
        if (text[i] === '\\' && i + 1 < n) out.push(' '), i++;
        out.push(blank(text[i]));
        i++;
      }
      if (i < n && text[i] === c) out.push(c), i++;
    } else {
      out.push(c);
      i++;
    }
  }
  return out.join('');
}

/// CMake text without its # comments (a commented-out source registers nothing).
function codeOnlyCmake(text) {
  return text.split('\n').map((line) => line.replace(/#.*$/, '')).join('\n');
}

function escapeRe(text) {
  return text.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
}

/// Index of the bracket that closes the one at `open` (code from codeOnly), or -1.
function matchBalanced(code, open) {
  const pairs = { '(': ')', '{': '}', '[': ']' };
  const close = pairs[code[open]];
  let depth = 0;
  for (let i = open; i < code.length; i++) {
    if (code[i] === code[open]) depth++;
    else if (code[i] === close && --depth === 0) return i;
  }
  return -1;
}

/// Every definition body of `<...>Class::name(...)` in `code` (with `className` null: of a free function
/// `<type> name(...)`), as [start, end] offsets of its braces.
function functionBodies(code, className, name) {
  const re = className === null
    ? new RegExp(`[\\w>&*]\\s+${name}\\s*\\(`, 'g')
    : new RegExp(`\\b${className}\\s*::\\s*${name}\\s*\\(`, 'g');
  const bodies = [];
  for (const m of code.matchAll(re)) {
    const closeParams = matchBalanced(code, m.index + m[0].length - 1);
    if (closeParams === -1) continue;
    // A definition reaches its body through qualifiers only (const, noexcept(...), override, -> type).
    let j = closeParams + 1;
    while (j < code.length && code[j] !== '{') {
      if (code[j] === '(') {
        j = matchBalanced(code, j);
        if (j === -1) break;
      } else if (';=)'.includes(code[j])) {
        j = -1;
        break;
      }
      j++;
    }
    if (j === -1 || j >= code.length) continue;
    const end = matchBalanced(code, j);
    if (end !== -1) bodies.push([j, end]);
  }
  return bodies;
}

/// Names called in `text` as plain or qualified functions (not obj.f( / ptr->f(, except this->f().
function calledNames(text) {
  const names = new Set();
  for (const m of text.matchAll(/([A-Za-z_]\w*)\s*\(/g)) {
    const name = m[1];
    if (KEYWORDS.has(name)) continue;
    const before = text.slice(Math.max(0, m.index - 6), m.index).replace(/\s+$/, '');
    if (before.endsWith('.')) continue;
    if (before.endsWith('->') && !/this\s*->$/.test(before)) continue;
    names.add(name);
  }
  return names;
}

/// `seeds` plus every `Class::` member body they reach, `depth` levels deep, as { name, text } (name '(seed)' for a
/// seed, else the member whose body the text is).
function followMembersNamed(code, className, seeds, depth) {
  const found = seeds.map((text) => ({ name: '(seed)', text }));
  const seen = new Set();
  let frontier = seeds;
  for (let level = 0; level < depth && frontier.length > 0; level++) {
    const next = [];
    for (const text of frontier) {
      for (const name of calledNames(text)) {
        if (seen.has(name)) continue;
        seen.add(name);
        for (const [a, b] of functionBodies(code, className, name)) {
          const body = code.slice(a, b + 1);
          next.push(body);
          found.push({ name, text: body });
        }
      }
    }
    frontier = next;
  }
  return found;
}

/// The text of `seeds` plus every `Class::` member body they reach, `depth` levels deep.
function followMembers(code, className, seeds, depth) {
  return followMembersNamed(code, className, seeds, depth).map((f) => f.text);
}

/// A state codec of the processor: the non-member functions named like `nameRe` that Processor::`member` reaches
/// (following Processor:: members `depth` levels deep), widened to every such function declared in the headers that
/// declare them. Returns name -> the include paths of those headers (relative to the plugin's src/ or
/// plugins/shared/src; empty for a name no header declares). With `streamOnly` (the reader), a codec function also
/// takes an IBStream / IBStreamer parameter and is never a Processor member, so atomics' load(), a route table's
/// loadAll() or a member declared beside the parsers do not count.
function processorCodecHeaders(root, pluginDir, member, nameRe, { depth = FOLLOW_DEPTH, streamOnly = false } = {}) {
  const processorCode = filesUnder(path.join(pluginDir, 'src', 'processor'), ['.cpp', '.h'])
    .map((f) => codeOnly(read(f))).join('\n');
  const isMember = (name) => functionBodies(processorCode, 'Processor', name).length > 0;
  const roots = [path.join(pluginDir, 'src'), path.join(root, 'plugins', 'shared', 'src')];
  const headerCodes = roots.map((dir) => filesUnder(dir, ['.h']).map((h) => ({ dir, header: h, code: codeOnly(read(h)) })));
  const allCode = streamOnly
    ? [...headerCodes.flat().map((h) => h.code), ...filesUnder(path.join(pluginDir, 'src'), ['.cpp']).map((f) => codeOnly(read(f)))]
      .join('\n')
    : '';
  const takesStream = (name) => {
    for (const m of allCode.matchAll(new RegExp(`(?:\\w+|[>&*])\\s+(?:\\w+\\s*::\\s*)*${name}\\s*\\(`, 'g'))) {
      const close = matchBalanced(allCode, m.index + m[0].length - 1);
      if (close !== -1 && /\bIBStream(?:er)?\b/.test(allCode.slice(m.index, close))) return true;
    }
    return false;
  };
  const isCodec = (name) => nameRe.test(name) && !isMember(name) && (!streamOnly || takesStream(name));
  const seeds = functionBodies(processorCode, 'Processor', member).map(([a, b]) => processorCode.slice(a, b + 1));
  const reached = followMembers(processorCode, 'Processor', seeds, depth).join('\n');
  const direct = [...calledNames(reached)].filter(isCodec);  // a member is no codec
  if (streamOnly) {
    // The reader's helpers a codec function calls (Ruinae: readStatePackFields > loadGlobalParams) are codec too.
    const bodies = direct.flatMap((n) => anyBodies(allCode, n).map(([a, b]) => allCode.slice(a, b + 1)));
    for (const name of followFreeNames(allCode, bodies, depth)) if (isCodec(name) && !direct.includes(name)) direct.push(name);
  }
  const codec = new Map();
  if (direct.length === 0) return codec;

  const declared = (code) => {
    const names = [];
    for (const m of code.matchAll(/(\w+|[>&*])\s+((?:\w+\s*::\s*)*)([A-Za-z_]\w*)\s*\(/g)) {
      if (KEYWORDS.has(m[1]) || !nameRe.test(m[3])) continue;
      if (streamOnly && !isCodec(m[3])) continue;
      names.push(m[3]);
    }
    return names;
  };
  const add = (name, include) => {
    if (!codec.has(name)) codec.set(name, new Set());
    if (include) codec.get(name).add(include);
  };
  for (const { dir, header, code } of headerCodes.flat()) {
    const names = declared(code);
    if (names.some((name) => direct.includes(name))) names.forEach((name) => add(name, rel(dir, header)));
  }
  direct.forEach((name) => add(name, null));
  return codec;
}

function callsAny(code, names) {
  return [...names].filter((name) => new RegExp(`\\b${name}\\s*\\(`).test(code));
}

const ICOMPONENT_QUERY = [
  /FUnknownPtr\s*<\s*(?:Steinberg\s*::\s*)?(?:Vst\s*::\s*)?IComponent\s*>/,
  /queryInterface\s*\(\s*(?:Steinberg\s*::\s*)?(?:Vst\s*::\s*)?IComponent\s*::\s*iid\b/,
];
const IBSTREAMER_WRITE = /(?:\.|->)\s*write(?:Int(?:8|16|32|64)u?|Float|Double|Bool|Char(?:8|16)|Str8|String8|(?:Float|Double|Int(?:16|32|64)u?)Array)\s*\(/;
const IBSTREAMER_READ = /(?:\.|->)\s*read(?:Int(?:8|16|32|64)u?|Float|Double|Bool|Char(?:8|16)|Str8|String8|(?:Float|Double|Int(?:16|32|64)u?)Array)\s*\(/;

/// Whether `line` declares or defines `name` (a type before it) rather than calling it.
function isDeclaration(line, name) {
  const m = new RegExp(`(\\w+|[>&*])\\s+((?:\\w+\\s*::\\s*)*)${name}\\s*\\(`).exec(line);
  return m !== null && !KEYWORDS.has(m[1]);
}

/// Every body (free or `Any::`-qualified) of a function named `name` in `code`.
function anyBodies(code, name) {
  return [...functionBodies(code, null, name), ...functionBodies(code, '\\w+', name)];
}

/// The names of `seeds`' callees that have a body in `code` (free or qualified), `depth` levels deep.
function followFreeNames(code, seeds, depth) {
  const names = new Set();
  let frontier = seeds;
  for (let level = 0; level < depth && frontier.length > 0; level++) {
    const next = [];
    for (const text of frontier) {
      for (const name of calledNames(text)) {
        if (names.has(name)) continue;
        const bodies = anyBodies(code, name);
        if (bodies.length === 0) continue;
        names.add(name);
        next.push(...bodies.map(([a, b]) => code.slice(a, b + 1)));
      }
    }
    frontier = next;
  }
  return names;
}
// A tools/ file that writes state bytes itself: an IBStreamer, a BinaryWriter, a serialize(), or byte helpers
// (writeI32 / writeF64 / writeInt32 / writeFloat style). A byte vector filled by hand is BYTE_VECTOR_FILL.
const HAND_WRITER = new RegExp([
  /\bIBStreamer\b/.source,
  /\bBinaryWriter\b/.source,
  /\bserialize\s*\(/.source,
  /\bwrite(?:I|U|Int|UInt|F)(?:8|16|32|64)u?\s*\(/.source,
  /\bwrite(?:Float|Double)(?:32|64)?\s*\(/.source,
].join('|'));
const BYTE_VECTOR = /vector\s*<\s*(?:std\s*::\s*)?u?int8_t\s*>\s*&?\s*([A-Za-z_]\w*)\s*[;=({,)]/g;
const byteVectorFill = (name) => new RegExp(`\\b${name}\\s*\\.\\s*(?:push_back|emplace_back|insert)\\s*\\(`);

function generatorFile(root, plugin) {
  return path.join(root, 'tools', plugin === 'iterum' ? 'preset_generator.cpp' : `${plugin}_preset_generator.cpp`);
}

/// The generator and every quoted include it reaches in tools/, the plugin's tests/ and tests/test_helpers. An
/// include of the plugin's src/ or plugins/shared/src is recorded, not followed (the processor header itself
/// declares getState).
function generatorChain(root, pluginDir, file) {
  const dirs = [path.join(root, 'tools'), path.join(pluginDir, 'tests'), path.join(root, 'tests', 'test_helpers')];
  const srcDirs = [path.join(pluginDir, 'src'), path.join(root, 'plugins', 'shared', 'src')];
  const chain = [];
  const srcIncludes = new Set();
  const visit = (f, depth) => {
    if (chain.includes(f) || depth > 6) return;
    chain.push(f);
    const raw = read(f).split('\n');
    const code = codeOnly(raw.join('\n')).split('\n');
    raw.forEach((line, i) => {
      if (!/^\s*#\s*include\b/.test(code[i])) return;
      const m = /^\s*#\s*include\s*[<"]([^">]+)[">]/.exec(line);
      if (!m) return;
      if (srcDirs.some((srcDir) => fs.existsSync(path.join(srcDir, m[1])))) {
        srcIncludes.add(m[1].replace(/\\/g, '/'));
        return;
      }
      for (const dir of [path.dirname(f), ...dirs]) {
        const candidate = path.join(dir, m[1]);
        if (fs.existsSync(candidate)) {
          visit(candidate, depth + 1);
          return;
        }
      }
    });
  };
  visit(file, 0);
  return { chain, srcIncludes };
}

/// Every problem of one plugin, as { check, entry, message }; `entry` is the baseline key.
function lintPlugin(root, plugin, exemptions = EXEMPTIONS) {
  const dir = path.join(root, 'plugins', plugin);
  const pluginEntry = rel(root, dir);
  const problems = [];
  const add = (check, entry, message) => problems.push({ check, entry, message });

  const srcFiles = filesUnder(path.join(dir, 'src'), ['.cpp', '.h']);
  const controllerFiles = filesUnder(path.join(dir, 'src', 'controller'), ['.cpp', '.h']);
  const controllerCodes = controllerFiles.map((f) => ({ file: f, code: codeOnly(read(f)) }));
  const controllerCode = controllerCodes.map((c) => c.code).join('\n');
  const processorCode = filesUnder(path.join(dir, 'src', 'processor'), ['.cpp', '.h'])
    .map((f) => codeOnly(read(f))).join('\n');
  const codecHeaders = processorCodecHeaders(root, dir, 'getState', WRITE_NAME);
  const codec = new Set(codecHeaders.keys());

  // probe: a test calls the probe, and that test is registered in a CMakeLists.txt of the plugin (else it never
  // runs: Innexus's registration was lost in a merge once).
  const probeFiles = filesUnder(path.join(dir, 'tests'), ['.cpp'])
    .filter((f) => /\bcheckPresetStatePaths\s*\(/.test(codeOnly(read(f))));
  const cmakeText = [path.join(dir, 'CMakeLists.txt'), ...filesUnder(path.join(dir, 'tests'), ['.txt'])
    .filter((f) => path.basename(f) === 'CMakeLists.txt')]
    .filter((f) => fs.existsSync(f)).map((f) => codeOnlyCmake(read(f))).join('\n');
  const registered = probeFiles.filter((f) => new RegExp(`(^|[\\s/"(])${escapeRe(path.basename(f))}([\\s")]|$)`, 'm').test(cmakeText));
  const probed = registered.length > 0;
  if (probeFiles.length === 0) {
    add('probe', pluginEntry, 'no test calls Krate::TestSupport::checkPresetStatePaths ' +
      '(tests/test_helpers/preset_state_paths_probe.h)');
  } else if (!probed) {
    add('probe', pluginEntry, `${probeFiles.map((f) => rel(root, f)).join(', ')} calls checkPresetStatePaths but ` +
      'no CMakeLists.txt of the plugin registers it, so it never runs');
  }

  // state-request
  const missing = [];
  if (/\bsetStateProvider\s*\(/.test(controllerCode)) missing.push('still saves through setStateProvider(');
  if (!/\bsetStateRequester\s*\(/.test(controllerCode)) missing.push('never calls PresetManager::setStateRequester(');
  if (!/\brequestProcessorState\s*\(/.test(controllerCode)) missing.push('never calls requestProcessorState(');
  if (!/\bforwardStateBytes\s*\(/.test(controllerCode)) missing.push('notify never calls forwardStateBytes(');
  if (missing.length > 0) add('state-request', pluginEntry, `controller ${missing.join('; ')}`);

  // processor-handler
  if (!/\bhandlePresetStateMessage\s*\(/.test(processorCode)) {
    add('processor-handler', pluginEntry, 'Processor::notify does not forward to handlePresetStateMessage(');
  }

  // no-icomponent-query
  for (const file of srcFiles) {
    const lines = codeOnly(read(file)).split('\n');
    const hits = [];
    lines.forEach((line, i) => {
      if (ICOMPONENT_QUERY.some((re) => re.test(line))) hits.push(i + 1);
    });
    if (hits.length > 0) {
      add('no-icomponent-query', rel(root, file), `queries IComponent at line ${hits.join(', ')}; real hosts do ` +
        'not answer it on the component handler (use requestProcessorState)');
    }
  }

  // controller-state-writer: Controller::getState and the functions it reaches (member or free, e.g. Disrumpo's
  // writeMidiBlob) write the controller-only state and are exempt.
  const exempt = new Set(['getState']);
  {
    let frontier = functionBodies(controllerCode, 'Controller', 'getState').map(([a, b]) => controllerCode.slice(a, b + 1));
    for (let level = 0; level < FOLLOW_DEPTH && frontier.length > 0; level++) {
      const next = [];
      for (const text of frontier) {
        for (const name of calledNames(text)) {
          if (exempt.has(name)) continue;
          const bodies = [...functionBodies(controllerCode, 'Controller', name), ...functionBodies(controllerCode, null, name)];
          if (bodies.length === 0) continue;
          exempt.add(name);
          next.push(...bodies.map(([a, b]) => controllerCode.slice(a, b + 1)));
        }
      }
      frontier = next;
    }
  }
  for (const { file, code } of controllerCodes) {
    let masked = code;
    for (const name of exempt) {
      for (const [a, b] of [...functionBodies(code, 'Controller', name), ...functionBodies(code, null, name)]) {
        masked = masked.slice(0, a) + masked.slice(a, b + 1).replace(/[^\n]/g, ' ') + masked.slice(b + 1);
      }
    }
    const hits = [];
    masked.split('\n').forEach((line, i) => {
      const what = [];
      if (IBSTREAMER_WRITE.test(line)) what.push('IBStreamer write');
      what.push(...callsAny(line, codec));
      if (what.length > 0) hits.push(`${i + 1} (${what.join(', ')})`);
    });
    if (hits.length > 0) {
      add('controller-state-writer', rel(root, file), `writes component state outside Controller::getState at line ` +
        `${hits.join(', ')}; the processor's getState is the one writer`);
    }
  }

  // load-single-path (an exemption names a member whose edits the probe proves never run during a load)
  const mine = exemptions.filter((e) => e.plugin === plugin);
  const used = new Set();
  for (const e of mine) {
    if (typeof e.reason !== 'string' || e.reason.trim() === '') {
      add('exemption', exemptionKey(e), 'exemption has no reason; it is not honoured');
    }
  }
  for (const { file, code } of controllerCodes) {
    const problemsHere = [];
    const entry = rel(root, file);
    for (const m of code.matchAll(/\bsetLoadProvider\s*\(/g)) {
      const open = m.index + m[0].length - 1;
      const close = matchBalanced(code, open);
      if (close === -1) continue;
      const line = code.slice(0, m.index).split('\n').length;
      const reached = followMembersNamed(controllerCode, 'Controller', [code.slice(open, close + 1)], FOLLOW_DEPTH);
      if (!reached.some((f) => /\bloadPresetStateSinglePath\s*\(/.test(f.text))) {
        problemsHere.push(`setLoadProvider at line ${line} never reaches loadPresetStateSinglePath(`);
      }
      const replaying = [...new Set(reached.filter((f) => /\b(performEdit|beginEdit)\s*\(/.test(f.text)).map((f) => f.name))];
      const remaining = replaying.filter((fn) => {
        const e = mine.find((x) => x.check === 'load-single-path' && x.file === entry && x.function === fn &&
          typeof x.reason === 'string' && x.reason.trim() !== '');
        if (!e) return true;
        used.add(e);
        return !probed;  // honoured only when the probe runs: it proves the edits stay silent during a load
      });
      if (remaining.length > 0) {
        problemsHere.push(`setLoadProvider at line ${line} replays the preset through beginEdit/performEdit in ` +
          `${remaining.map((fn) => (fn === '(seed)' ? 'the provider itself' : `Controller::${fn}`)).join(', ')}`);
      }
    }
    if (problemsHere.length > 0) add('load-single-path', entry, problemsHere.join('; '));
  }
  for (const e of mine.filter((x) => x.check === 'load-single-path')) {
    if (!used.has(e) && typeof e.reason === 'string' && e.reason.trim() !== '') {
      add('exemption', exemptionKey(e),
        'stale exemption: no load path reaches a beginEdit/performEdit in that function; delete it');
    }
  }

  // one-reader: Processor::setState, Controller::setComponentState and every browser-load mirror reach
  // readComponentState(, and no other code under src/ reads the component-state stream (an IBStreamer read, or a
  // call to the processor's reader codec: the read/load/parse/decode functions Processor::setState reaches, widened
  // to their headers). Exempt: readComponentState and what it reaches, the codec's own bodies, and
  // Controller::setState with what it reaches (controller-only state).
  {
    // The plugin's reader is a free (or namespace-qualified) readComponentState, never a Controller / Processor
    // member: Innexus's Controller::readComponentState is the controller's own parser.
    const readerBodiesIn = (code) => [...functionBodies(code, null, READER),
      ...functionBodies(code, '(?!Controller\\b|Processor\\b)\\w+', READER)];
    const srcCodes = srcFiles.map((f) => ({ file: f, code: codeOnly(read(f)) }));
    const srcCode = srcCodes.map((c) => c.code).join('\n');
    const hasReader = readerBodiesIn(srcCode).length > 0;
    const readerCall = new RegExp(`\\b${READER}\\s*\\(`);
    const reaches = (code, className, member) => hasReader && followMembers(code, className,
      functionBodies(code, className, member).map(([a, b]) => code.slice(a, b + 1)), FOLLOW_DEPTH)
      .some((text) => readerCall.test(text));
    const readerCodec = [...processorCodecHeaders(root, dir, 'setState', READ_NAME,
      { depth: READER_FOLLOW_DEPTH, streamOnly: true }).keys()]
      .filter((n) => n !== READER);
    // A sub-preset reader (another stream, e.g. Membrum's pad preset) is exempt by name, with a reason.
    const readerExemptions = mine.filter((e) => e.check === 'one-reader');
    const exemptReaders = new Set();
    for (const e of readerExemptions) {
      if (typeof e.reason !== 'string' || e.reason.trim() === '') continue;  // reported above, not honoured
      if (readerCodec.includes(e.function)) exemptReaders.add(e.function);
      else add('exemption', exemptionKey(e), `stale exemption: ${e.function} is not a reader of the processor's state codec; delete it`);
    }
    const missing = [];
    if (!reaches(processorCode, 'Processor', 'setState')) missing.push('Processor::setState');
    if (!reaches(controllerCode, 'Controller', 'setComponentState')) missing.push('Controller::setComponentState');
    for (const { file, code } of controllerCodes) {
      for (const m of code.matchAll(/\bsetLoadProvider\s*\(/g)) {
        const open = m.index + m[0].length - 1;
        const close = matchBalanced(code, open);
        if (close === -1) continue;
        const reached = followMembers(controllerCode, 'Controller', [code.slice(open, close + 1)], FOLLOW_DEPTH);
        // A mirror that reaches an exempt sub-preset reader (Membrum's pad preset) loads that other stream, not the
        // component state: it need not reach the component reader.
        const subPreset = [...exemptReaders].some((n) => reached.some((text) => new RegExp(`\\b${n}\\s*\\(`).test(text)));
        if (!subPreset && (!hasReader || !reached.some((text) => readerCall.test(text)))) {
          missing.push(`the browser-load mirror at ${rel(root, file)}:${code.slice(0, m.index).split('\n').length}`);
        }
      }
    }
    if (missing.length > 0) {
      const memberOnly = !hasReader && /\b(?:Controller|Processor)\s*::\s*readComponentState\s*\(/.test(srcCode)
        ? ` (src/ has no free ${READER}; a Controller / Processor member of that name is not the plugin's reader)` : '';
      add('one-reader', pluginEntry, `${missing.join(', ')} never reach${missing.length === 1 ? 'es' : ''} ` +
        `${READER}(${memberOnly}`);
    }

    const flaggedCodec = readerCodec.filter((n) => !exemptReaders.has(n));
    const exemptNames = new Set(readerCodec);
    // The reader and the codec's own bodies, with every helper they reach, are the reading itself.
    const readingBodies = [...readerBodiesIn(srcCode), ...readerCodec.flatMap((n) => anyBodies(srcCode, n))]
      .map(([a, b]) => srcCode.slice(a, b + 1));
    followFreeNames(srcCode, readingBodies, READER_FOLLOW_DEPTH).forEach((n) => exemptNames.add(n));
    const controllerOnly = followMembersNamed(controllerCode, 'Controller',
      functionBodies(controllerCode, 'Controller', 'setState').map(([a, b]) => controllerCode.slice(a, b + 1)), FOLLOW_DEPTH);
    const controllerOnlyMembers = new Set(['setState', ...controllerOnly.map((f) => f.name).filter((n) => n !== '(seed)')]);
    followFreeNames(srcCode, controllerOnly.map((f) => f.text), FOLLOW_DEPTH)
      .forEach((n) => { if (!readerCodec.includes(n)) exemptNames.add(n); });
    exemptNames.delete(READER);  // only the free reader is exempt (readerBodiesIn), never a member of that name
    for (const { file, code } of srcCodes) {
      let masked = code;
      const mask = ([a, b]) => {
        masked = masked.slice(0, a) + masked.slice(a, b + 1).replace(/[^\n]/g, ' ') + masked.slice(b + 1);
      };
      readerBodiesIn(code).forEach(mask);
      for (const name of exemptNames) anyBodies(code, name).forEach(mask);
      for (const name of controllerOnlyMembers) functionBodies(code, 'Controller', name).forEach(mask);
      const hits = [];
      masked.split('\n').forEach((line, i) => {
        const what = [];
        if (IBSTREAMER_READ.test(line)) what.push('IBStreamer read');
        what.push(...callsAny(line, flaggedCodec).filter((n) => !isDeclaration(line, n)));
        if (what.length > 0) hits.push(`${i + 1} (${what.join(', ')})`);
      });
      if (hits.length > 0) {
        add('one-reader', rel(root, file), `reads the component-state stream outside ${READER} at line ` +
          `${hits.slice(0, 8).join(', ')}${hits.length > 8 ? `, ... (${hits.length} lines)` : ''}`);
      }
    }
  }

  // generator
  const generator = generatorFile(root, plugin);
  if (fs.existsSync(generator)) {
    const { chain, srcIncludes } = generatorChain(root, dir, generator);
    const codes = chain.map((f) => ({ file: f, code: codeOnly(read(f)) }));
    const all = codes.map((c) => c.code).join('\n');
    const drivesProcessor = srcIncludes.has('processor/processor.h') && /\bgetState\s*\(/.test(all);
    const toolsDir = path.join(root, 'tools') + path.sep;
    const toolsCodes = codes.filter((c) => c.file.startsWith(toolsDir));
    const why = [];
    // A codec call counts only when it resolves to the plugin: qualified (State::writeKitBlob) or its header
    // included, and no tools/ file defines a function of that name (a hand writer named like the codec).
    const shadowed = [...codec].sort().flatMap((name) => toolsCodes
      .filter((c) => functionBodies(c.code, null, name).length > 0)
      .map((c) => ({ name, file: c.file })));
    for (const s of shadowed) {
      why.push(`${rel(root, s.file)} defines its own ${s.name}( (named like the processor's codec, so it is not it)`);
    }
    const usesCodec = callsAny(all, codec).some((name) =>
      !shadowed.some((s) => s.name === name) &&
      (new RegExp(`::\\s*${name}\\s*\\(`).test(all) || [...codecHeaders.get(name)].some((h) => srcIncludes.has(h))));
    if (!drivesProcessor && !usesCodec) {
      why.push('neither drives the Processor (#include "processor/processor.h" and getState) nor calls ' +
        `its state codec${codec.size > 0 ? ` (${[...codec].sort().join(', ')}, qualified or through its header)` : ''}`);
    }
    for (const { file, code } of toolsCodes) {
      const lines = code.split('\n');
      const byteVectors = [...new Set([...code.matchAll(BYTE_VECTOR)].map((m) => m[1]))];
      const hits = [];
      lines.forEach((line, i) => {
        if (HAND_WRITER.test(line) || byteVectors.some((v) => byteVectorFill(v).test(line))) hits.push(i + 1);
      });
      if (hits.length > 0) {
        why.push(`${rel(root, file)} writes state by hand (IBStreamer / BinaryWriter / serialize / byte helpers / ` +
          `a byte vector filled by hand) at line ${hits.slice(0, 5).join(', ')}` +
          `${hits.length > 5 ? `, ... (${hits.length} lines)` : ''}`);
      }
    }
    if (why.length > 0) add('generator', rel(root, generator), why.join('; '));
  }

  return problems;
}

function pluginsOf(root) {
  const dir = path.join(root, 'plugins');
  if (!fs.existsSync(dir)) return null;
  return fs.readdirSync(dir, { withFileTypes: true })
    .filter((e) => e.isDirectory() && e.name !== 'shared')
    .filter((e) => fs.existsSync(path.join(dir, e.name, 'CMakeLists.txt')))
    .map((e) => e.name)
    .sort();
}

function lintTree(root, exemptions = EXEMPTIONS) {
  return pluginsOf(root).flatMap((plugin) => lintPlugin(root, plugin, exemptions));
}

function baselineOf(problems) {
  const out = {};
  for (const check of CHECKS) {
    out[check] = [...new Set(problems.filter((p) => p.check === check).map((p) => p.entry))].sort();
  }
  return out;
}

/// Problems not in the baseline, and baseline entries no longer violated.
function compare(problems, baseline) {
  const unlisted = problems.filter((p) => !(baseline[p.check] || []).includes(p.entry));
  const stale = [];
  for (const check of Object.keys(baseline)) {
    if (!CHECKS.includes(check)) {
      stale.push({ check, entry: '(whole group)', message: `unknown check "${check}" in the baseline` });
      continue;
    }
    for (const entry of baseline[check]) {
      if (!problems.some((p) => p.check === check && p.entry === entry)) {
        stale.push({ check, entry, message: 'listed in the baseline but no longer violated: delete the entry' });
      }
    }
  }
  return { unlisted, stale };
}

// --self-test: a generated plugin that passes every check, then one defect at a time.
function selfTest() {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'lint-state-paths-'));
  const write = (relPath, text) => {
    const file = path.join(root, relPath);
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file, text);
  };

  const processorOk = [
    'tresult PLUGIN_API Processor::getState(IBStream* state) { return writeState(state); }',
    'tresult Processor::writeState(IBStream* state) {',
    '    IBStreamer s(state, kLittleEndian); s.writeInt32(1);',
    '    return State::writeZpBlob(state, blob_) ? kResultOk : kResultFalse;',
    '}',
    'tresult PLUGIN_API Processor::notify(IMessage* m) {',
    '    tresult r = kResultOk;',
    '    if (Krate::Plugins::handlePresetStateMessage(*this, m, r)) return r;',
    '    return AudioEffect::notify(m);',
    '}',
    'tresult PLUGIN_API Processor::setState(IBStream* state) {',
    '    ZpState s;',
    '    return readComponentState(state, s) ? apply(s) : kResultFalse;',
    '}',
  ].join('\n');
  // The plugin's one reader, and the pack parser it calls (a reader codec, widened to this header).
  const stateHeader = [
    'inline bool loadZpBlob(IBStreamer& r, Blob& b) { return r.readInt32(b.v); }',
    'inline bool readComponentState(IBStream* s, ZpState& st) {',
    '    IBStreamer r(s, kLittleEndian);',
    '    return loadZpBlob(r, st.blob);',
    '}',
  ].join('\n');
  const stateHeaderWithMirror = `${stateHeader}\n` +
    'inline void loadZpBlobToController(IBStreamer& r, Controller& c) { int v = 0; r.readInt32(v); c.setParamNormalized(1, v); }\n';
  const processorInline = processorOk.replace('    return readComponentState(state, s) ? apply(s) : kResultFalse;',
    '    IBStreamer r(state, kLittleEndian); r.readInt32(s.blob.v);\n    return apply(s);');
  const codecHeader = [
    'namespace State {',
    'bool writeZpBlob(IBStream* s, const Blob& b);',
    'bool writeZpPadBlob(IBStream* s, const Pad& p);',
    'bool readZpBlob(IBStream* s, Blob& b);',
    '}',
  ].join('\n');
  const controllerOk = [
    'tresult Controller::initialize(FUnknown* c) {',
    '    presetManager_->setStateRequester([this](std::uint32_t id) { return Krate::Plugins::requestProcessorState(*this, id); });',
    '    presetManager_->setLoadProvider([this](IBStream* s, const PresetInfo& info) { return loadPreset(s); });',
    '    return kResultOk;',
    '}',
    'bool Controller::loadPreset(IBStream* s) {',
    '    return Krate::Plugins::loadPresetStateSinglePath(*this, s, [this](IBStream* b) { return setComponentState(b); });',
    '}',
    'tresult PLUGIN_API Controller::notify(IMessage* m) {',
    '    if (Krate::Plugins::forwardStateBytes(m, *presetManager_)) return kResultOk;',
    '    return EditController::notify(m);',
    '}',
    'tresult PLUGIN_API Controller::getState(IBStream* state) {',
    '    IBStreamer s(state, kLittleEndian); s.writeInt32(ccBlobVersion_);',
    '    return kResultOk;',
    '}',
    'tresult PLUGIN_API Controller::setState(IBStream* state) {',
    '    IBStreamer s(state, kLittleEndian); s.readInt32(ccBlobVersion_);',
    '    return kResultOk;',
    '}',
    'tresult PLUGIN_API Controller::setComponentState(IBStream* state) {',
    '    ZpState s;',
    '    if (!readComponentState(state, s)) return kResultFalse;',
    '    mirror(s);',
    '    return kResultOk;',
    '}',
    '// a comment naming FUnknownPtr<IComponent> or streamer.writeFloat( is fine',
  ].join('\n');
  const controllerOwnParser = controllerOk.replace(
    '    if (!readComponentState(state, s)) return kResultFalse;\n    mirror(s);',
    '    IBStreamer r(state, kLittleEndian);\n    loadZpBlobToController(r, *this);');
  const controllerMirrorBypass = controllerOk.replace('[this](IBStream* b) { return setComponentState(b); }',
    '[this](IBStream* b) { return applyPreset(b); }');
  const applyPresetReads = 'bool Controller::applyPreset(IBStream* b) { IBStreamer r(b, kLittleEndian); return r.readInt32(x_); }\n';
  const controllerMemberReader = controllerOk
    .replace('    if (!readComponentState(state, s)) return kResultFalse;\n    mirror(s);',
      '    if (readComponentState(state, s) != kResultOk) return kResultFalse;')
    + '\ntresult Controller::readComponentState(IBStream* state, ZpState& s) { IBStreamer r(state, kLittleEndian); return r.readInt32(s.blob.v) ? kResultOk : kResultFalse; }\n';
  // A sub-preset reader beside the component-state parser (Membrum's pad preset), called by the processor.
  const stateHeaderWithPadReader = `${stateHeader}\n` +
    'inline bool readZpPadBlob(IBStream* s, Pad& p) { IBStreamer r(s, kLittleEndian); return r.readInt32(p.v); }\n';
  const processorPadLoad = `${processorOk}\ntresult Processor::loadPadPreset(IBStream* s) { Pad p; return readZpPadBlob(s, p) ? kResultOk : kResultFalse; }\n`;
  // A second preset browser for pad presets: its mirror reads the pad preset, not the component state.
  const padPresetMirror =
    'void Controller::createPadPresets() { padPresets_->setLoadProvider([this](IBStream* s, const PresetInfo& i) { return loadPadPreset(s); }); }\n' +
    'bool Controller::loadPadPreset(IBStream* s) {\n' +
    '    return Krate::Plugins::loadPresetStateSinglePath(*this, s, [this](IBStream* b) { Pad p; return readZpPadBlob(b, p); });\n' +
    '}\n';
  const readerExemption = (overrides = {}) => ({
    plugin: 'zp', check: 'one-reader', function: 'readZpPadBlob', reason: 'pad preset, not the component stream', ...overrides,
  });
  const processorDirectCodec = processorOk.replace('    return readComponentState(state, s) ? apply(s) : kResultFalse;',
    '    IBStreamer r(state, kLittleEndian);\n    return loadZpBlob(r, s.blob) ? apply(s) : kResultFalse;');
  const hostHeader = '#include "processor/processor.h"\ninline void save(Zp::Processor& p, IBStream* s) { p.getState(s); }\n';
  const generatorA = '#include "zp_preset_host.h"\n// IBStreamer is not used here\nint main() { return 0; }\n';
  const generatorB = '#include "state/zp_codec.h"\nint main() { State::writeZpBlob(nullptr, Blob{}); }\n';
  const generatorBPad = '#include "state/zp_codec.h"\nint main() { State::writeZpPadBlob(nullptr, Pad{}); }\n';
  const generatorNone = '#include "zp_preset_defs.h"\nint main() { writeMyOwnBytes(); }\n';
  const generatorHand = '#include "zp_preset_host.h"\n#include "zp_preset_format.h"\nint main() { return 0; }\n';
  const formatHeader = 'struct ZpState { std::vector<uint8_t> serialize() const; };\n';
  // The old Membrum generator: its own writer named like the codec, filling a byte vector through byte helpers.
  const generatorOldMembrum = [
    '#include "zp_preset_defs.h"',
    'inline void writeI32(std::vector<std::uint8_t>& b, std::int32_t v) {',
    '    auto* p = reinterpret_cast<const std::uint8_t*>(&v); b.insert(b.end(), p, p + 4);',
    '}',
    'std::vector<std::uint8_t> writeZpBlob(const Pads& pads) {',
    '    std::vector<std::uint8_t> buf;',
    '    writeI32(buf, 7);',
    '    return buf;',
    '}',
    'int main() { auto blob = writeZpBlob(pads); }',
  ].join('\n');
  // The new Membrum generator: the codec, qualified, then the processor's kit-preset writer (no getState).
  const generatorNewMembrum = '#include "processor/processor.h"\n#include "state/zp_codec.h"\n' +
    'int main() { Zp::Processor p; Zp::State::writeZpBlob(&in, kit); p.setState(&in); p.writeSubPresetForTest(1, 0, &out); }\n';
  const generatorByteHelper = `${generatorA}inline void writeF64(std::vector<uint8_t>& b, double v) {}\n`;
  const generatorByteVector = '#include "zp_preset_host.h"\nint main() { std::vector<std::uint8_t> bytes; bytes.push_back(7); }\n';
  const generatorCodecUnresolved = '#include "zp_preset_defs.h"\nint main() { writeZpBlob(nullptr, Blob{}); }\n';
  const generatorCodecByHeader = '#include "state/zp_codec.h"\nint main() { writeZpBlob(nullptr, Blob{}); }\n';

  const testsCmakeOk = 'add_executable(zp_tests\n    state_test.cpp   # the probe\n)\n';
  const make = ({ processor = processorOk, controller = controllerOk, extraController = '', test = 'checkPresetStatePaths(',
    generator = generatorA, state = stateHeader, testsCmake = testsCmakeOk } = {}) => {
    fs.rmSync(path.join(root, 'plugins'), { recursive: true, force: true });
    fs.rmSync(path.join(root, 'tools'), { recursive: true, force: true });
    write('plugins/shared/src/preset/preset_state_transport.h', '');
    write('plugins/zp/CMakeLists.txt', '');
    write('plugins/zp/src/processor/processor.h', 'class Processor { tresult getState(IBStream*); };');
    write('plugins/zp/src/processor/processor.cpp', processor);
    write('plugins/zp/src/state/zp_codec.h', codecHeader);
    write('plugins/zp/src/state/zp_state.h', state);
    write('plugins/zp/tests/CMakeLists.txt', testsCmake);
    write('plugins/zp/src/controller/controller.cpp', controller);
    if (extraController) write('plugins/zp/src/controller/controller_presets.cpp', extraController);
    write('plugins/zp/tests/state_test.cpp', `TEST_CASE("x") { Krate::TestSupport::${test}); }`);
    write('plugins/zp/tests/zp_preset_host.h', hostHeader);
    write('tools/zp_preset_defs.h', 'struct Def {};\n');
    write('tools/zp_preset_format.h', formatHeader);
    if (generator !== null) write('tools/zp_preset_generator.cpp', generator);
  };

  // The load's mirror (setComponentState) reaches a member that fans one parameter out with edits, which the
  // plugin suppresses during loads (the Gradus Markov preset case): 3 levels from the provider.
  const silentFanOut = 'tresult Controller::setComponentState(IBStream* s) { setParamNormalized(9, 0.5); return kResultOk; }\n' +
    'tresult Controller::setParamNormalized(ParamID id, ParamValue v) {\n' +
    '    if (id == 9 && !suppressFanOut_) { beginEdit(10); performEdit(10, v); endEdit(10); }\n' +
    '    return kResultOk;\n' +
    '}\n';
  const exemption = (overrides = {}) => ({
    plugin: 'zp', check: 'load-single-path', file: 'plugins/zp/src/controller/controller.cpp',
    function: 'setParamNormalized', reason: 'fan-out suppressed during loads; the probe proves 0 edits', ...overrides,
  });
  const replayTwoDeep = controllerOk.replace(
    '    return Krate::Plugins::loadPresetStateSinglePath(',
    '    replayParams();\n    return Krate::Plugins::loadPresetStateSinglePath(') +
    '\nvoid Controller::replayParams() { for (auto id : ids_) { beginEdit(id); performEdit(id, getParamNormalized(id)); endEdit(id); } }\n';
  const providerWithoutSinglePath = controllerOk.replace(
    'return Krate::Plugins::loadPresetStateSinglePath(*this, s, [this](IBStream* b) { return setComponentState(b); });',
    'return setComponentState(s) == kResultOk;');
  const query = (spelling) => `${controllerOk}\nIBStream* Controller::grab() { ${spelling} return nullptr; }\n`;

  // [name, fixture, expected problems as "check entry", needle in a message or null]
  const cases = [
    ['a fully wired plugin is clean', {}, [], null],
    ['probe: no test calls checkPresetStatePaths', { test: 'somethingElse(' }, ['probe plugins/zp'], 'checkPresetStatePaths'],
    ['state-request: still on setStateProvider', { controller: controllerOk.replace(
      'presetManager_->setStateRequester([this](std::uint32_t id) { return Krate::Plugins::requestProcessorState(*this, id); });',
      'presetManager_->setStateProvider([this]() { return createComponentStateStream(); });') },
    ['state-request plugins/zp'], 'setStateProvider'],
    ['state-request: notify does not forward', { controller: controllerOk.replace(
      '    if (Krate::Plugins::forwardStateBytes(m, *presetManager_)) return kResultOk;\n', '') },
    ['state-request plugins/zp'], 'forwardStateBytes'],
    ['processor-handler: notify does not forward', { processor: processorOk.replace(
      '    if (Krate::Plugins::handlePresetStateMessage(*this, m, r)) return r;\n', '') },
    ['processor-handler plugins/zp'], 'handlePresetStateMessage'],
    ['no-icomponent-query: FUnknownPtr<IComponent>', { controller: query('FUnknownPtr<IComponent> c(getComponentHandler());') },
      ['no-icomponent-query plugins/zp/src/controller/controller.cpp'], 'line 28'],
    ['no-icomponent-query: FUnknownPtr< Vst::IComponent >', { controller: query('FUnknownPtr< Vst::IComponent > c(getComponentHandler());') },
      ['no-icomponent-query plugins/zp/src/controller/controller.cpp'], 'IComponent'],
    ['no-icomponent-query: FUnknownPtr<Steinberg::Vst::IComponent>', { controller: query('FUnknownPtr<Steinberg :: Vst :: IComponent> c(getComponentHandler());') },
      ['no-icomponent-query plugins/zp/src/controller/controller.cpp'], 'IComponent'],
    ['no-icomponent-query: queryInterface(IComponent::iid)', { controller: query('void* o = nullptr; getComponentHandler()->queryInterface (Steinberg::Vst::IComponent::iid, &o);') },
      ['no-icomponent-query plugins/zp/src/controller/controller.cpp'], 'IComponent'],
    ['controller-state-writer: IBStreamer write outside getState', { extraController:
      'IBStream* Controller::createComponentStateStream() { IBStreamer s(stream, kLittleEndian); s.writeFloat(drive_); return stream; }\n' },
    ['controller-state-writer plugins/zp/src/controller/controller_presets.cpp'], 'IBStreamer write'],
    ['controller-state-writer: the processor codec outside getState', { extraController:
      'IBStream* Controller::kitPresetStateProvider() { State::writeZpBlob(stream, snapshot()); return stream; }\n' },
    ['controller-state-writer plugins/zp/src/controller/controller_presets.cpp'], 'writeZpBlob'],
    ['controller-state-writer: the widened codec (same header) outside getState', { extraController:
      'IBStream* Controller::padPresetStateProvider() { State::writeZpPadBlob(stream, pad()); return stream; }\n' },
    ['controller-state-writer plugins/zp/src/controller/controller_presets.cpp'], 'writeZpPadBlob'],
    ['controller-state-writer: a free helper Controller::getState calls is exempt', { controller: controllerOk.replace(
      'IBStreamer s(state, kLittleEndian); s.writeInt32(ccBlobVersion_);', 'IBStreamer s(state, kLittleEndian); writeCcBlob(s);'),
    extraController: 'namespace { bool writeCcBlob(IBStreamer& s) { return s.writeInt32(cc_); } }\n' }, [], null],
    ['controller-state-writer: the same helper, not reached from getState', { extraController:
      'namespace { bool writeCcBlob(IBStreamer& s) { return s.writeInt32(cc_); } }\n' },
    ['controller-state-writer plugins/zp/src/controller/controller_presets.cpp'], 'IBStreamer write'],
    ['load-single-path: performEdit two calls deep', { controller: replayTwoDeep },
      ['load-single-path plugins/zp/src/controller/controller.cpp'], 'beginEdit/performEdit'],
    ['load-single-path: provider never reaches loadPresetStateSinglePath', { controller: providerWithoutSinglePath },
      ['load-single-path plugins/zp/src/controller/controller.cpp'], 'never reaches loadPresetStateSinglePath'],
    ['load-single-path: provider in another file, overloaded member', { controller: controllerOk.replace(
      'bool Controller::loadPreset(IBStream* s) {\n    return Krate::Plugins::loadPresetStateSinglePath(*this, s, [this](IBStream* b) { return setComponentState(b); });\n}\n', ''),
    extraController: 'bool Controller::loadPreset(IBStream* s, int) { return true; }\n' +
      'bool Controller::loadPreset(IBStream* s) { return Krate::Plugins::loadPresetStateSinglePath(*this, s, ' +
      '[this](IBStream* b) { return setComponentState(b); }); }\n' }, [], null],
    ['probe: the probe test is not registered in CMake', { testsCmake: 'add_executable(zp_tests\n    # state_test.cpp\n    other_test.cpp\n)\n' },
      ['probe plugins/zp'], 'never runs'],
    ['one-reader: Processor::setState parses inline', { processor: processorInline },
      ['one-reader plugins/zp', 'one-reader plugins/zp/src/processor/processor.cpp'], 'Processor::setState never reaches'],
    ['one-reader: the controller keeps its own parser (load*ToController)',
      { controller: controllerOwnParser, state: stateHeaderWithMirror },
      ['one-reader plugins/zp', 'one-reader plugins/zp/src/controller/controller.cpp'], 'loadZpBlobToController'],
    ['one-reader: the parser beside the reader is not a finding where it is defined',
      { state: stateHeaderWithMirror }, [], null],
    ['one-reader: the browser-load mirror bypasses the reader', { controller: controllerMirrorBypass, extraController: applyPresetReads },
      ['one-reader plugins/zp', 'one-reader plugins/zp/src/controller/controller_presets.cpp'], 'browser-load mirror'],
    ['one-reader: a stream read in a member Controller::setState does not reach', { extraController:
      'void Controller::peekVersion(IBStream* s) { IBStreamer r(s, kLittleEndian); r.readInt32(v_); }\n' },
    ['one-reader plugins/zp/src/controller/controller_presets.cpp'], 'IBStreamer read'],
    ['one-reader: an exempt sub-preset reader passes',
      { processor: processorPadLoad, state: stateHeaderWithPadReader, exemptions: [readerExemption()] }, [], null],
    ['one-reader: the same sub-preset reader without an exemption fails',
      { processor: processorPadLoad, state: stateHeaderWithPadReader },
      ['one-reader plugins/zp/src/processor/processor.cpp'], 'readZpPadBlob'],
    ['one-reader: a sub-preset mirror (through the exempt reader) need not reach the component reader',
      { processor: processorPadLoad, state: stateHeaderWithPadReader, exemptions: [readerExemption()],
        extraController: padPresetMirror }, [], null],
    ['one-reader: the same sub-preset mirror without the exemption fails',
      { processor: processorPadLoad, state: stateHeaderWithPadReader, extraController: padPresetMirror },
      ['one-reader plugins/zp', 'one-reader plugins/zp/src/controller/controller_presets.cpp',
        'one-reader plugins/zp/src/processor/processor.cpp'], 'browser-load mirror'],
    ['one-reader: a stale reader exemption fails', { exemptions: [readerExemption()] },
      ['exemption zp one-reader readZpPadBlob'], 'stale exemption'],
    ['one-reader: a reader exemption without a reason is not honoured',
      { processor: processorPadLoad, state: stateHeaderWithPadReader, exemptions: [readerExemption({ reason: '' })] },
      ['exemption zp one-reader readZpPadBlob', 'one-reader plugins/zp/src/processor/processor.cpp'], 'no reason'],
    ['one-reader: a member named readComponentState is not the reader',
      { controller: controllerMemberReader, processor: processorDirectCodec,
        state: 'inline bool loadZpBlob(IBStreamer& r, Blob& b) { return r.readInt32(b.v); }\n' },
      ['one-reader plugins/zp', 'one-reader plugins/zp/src/controller/controller.cpp',
        'one-reader plugins/zp/src/processor/processor.cpp'], 'no free readComponentState'],
    ['generator: drives the Processor (branch 1)', { generator: generatorA }, [], null],
    ['generator: calls the processor codec (branch 2)', { generator: generatorB }, [], null],
    ['generator: calls the widened codec (branch 2, same header)', { generator: generatorBPad }, [], null],
    ['generator: neither branch', { generator: generatorNone }, ['generator tools/zp_preset_generator.cpp'], 'neither drives the Processor'],
    ['generator: a tools/ header writes by hand', { generator: generatorHand }, ['generator tools/zp_preset_generator.cpp'], 'zp_preset_format.h writes state by hand'],
    ['generator: none present, nothing checked', { generator: null }, [], null],
    ['generator: the old Membrum shape (own codec-named writer, byte helpers)', { generator: generatorOldMembrum },
      ['generator tools/zp_preset_generator.cpp'], 'defines its own writeZpBlob('],
    ['generator: the new Membrum shape (codec qualified, kit-preset writer)', { generator: generatorNewMembrum }, [], null],
    ['generator: byte helpers beside a driven Processor', { generator: generatorByteHelper },
      ['generator tools/zp_preset_generator.cpp'], 'byte helpers'],
    ['generator: a byte vector filled by hand', { generator: generatorByteVector },
      ['generator tools/zp_preset_generator.cpp'], 'writes state by hand'],
    ['generator: an unqualified codec call without its header', { generator: generatorCodecUnresolved },
      ['generator tools/zp_preset_generator.cpp'], 'neither drives the Processor'],
    ['generator: an unqualified codec call through its header', { generator: generatorCodecByHeader }, [], null],
    ['exemption: honoured with the probe', { extraController: silentFanOut, exemptions: [exemption()] }, [], null],
    ['exemption: without the probe it is not honoured', { extraController: silentFanOut, exemptions: [exemption()], test: 'somethingElse(' },
      ['probe plugins/zp', 'load-single-path plugins/zp/src/controller/controller.cpp'], 'Controller::setParamNormalized'],
    ['exemption: without it the fan-out is a finding', { extraController: silentFanOut },
      ['load-single-path plugins/zp/src/controller/controller.cpp'], 'Controller::setParamNormalized'],
    ['exemption: stale (no edit in that function)', { exemptions: [exemption()] },
      ['exemption zp load-single-path plugins/zp/src/controller/controller.cpp setParamNormalized'], 'stale exemption'],
    ['exemption: no reason', { extraController: silentFanOut, exemptions: [exemption({ reason: ' ' })] },
      ['exemption zp load-single-path plugins/zp/src/controller/controller.cpp setParamNormalized',
        'load-single-path plugins/zp/src/controller/controller.cpp'], 'no reason'],
  ];

  let failed = 0;
  const fail = (name, text) => {
    failed++;
    console.error(`self-test FAILED: ${name}: ${text}`);
  };
  try {
    for (const [name, fixture, expected, needle] of cases) {
      make(fixture);
      const problems = lintTree(root, fixture.exemptions || []);
      const got = problems.map((p) => `${p.check} ${p.entry}`).sort();
      const ok = JSON.stringify(got) === JSON.stringify([...expected].sort()) &&
        (needle === null || problems.some((p) => p.message.includes(needle)));
      if (!ok) {
        fail(name, `expected [${expected.join(', ')}]${needle ? ` naming "${needle}"` : ''}, got:`);
        for (const p of problems) console.error(`    [${p.check}] ${p.entry}: ${p.message}`);
      }
    }

    // The ratchet: a listed violation passes, an unlisted one fails, a stale entry fails.
    const violation = [{ check: 'probe', entry: 'plugins/zp', message: '' }];
    const ratchet = [
      ['a listed violation passes', violation, { probe: ['plugins/zp'] }, 0, 0],
      ['an unlisted violation fails', violation, {}, 1, 0],
      ['a stale entry fails', [], { probe: ['plugins/zp'] }, 0, 1],
      ['an unknown check fails', [], { probes: [] }, 0, 1],
    ];
    for (const [name, problems, baseline, unlisted, stale] of ratchet) {
      const r = compare(problems, baseline);
      if (r.unlisted.length !== unlisted || r.stale.length !== stale) {
        fail(name, `expected ${unlisted} unlisted / ${stale} stale, got ${r.unlisted.length} / ${r.stale.length}`);
      }
    }
    const order = Object.keys(baselineOf([]));
    if (JSON.stringify(order) !== JSON.stringify(CHECKS) || order[order.length - 1] !== 'generator') {
      fail('baseline layout', `groups ${order.join(', ')}; the generator group must be last`);
    }
    const total = cases.length + ratchet.length + 1;
    if (failed > 0) {
      console.error(`lint-plugin-state-paths --self-test: ${failed} of ${total} case(s) failed`);
      process.exit(1);
    }
    console.log(`lint-plugin-state-paths --self-test: OK - ${total} cases`);
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
}

function main() {
  const rootArg = process.argv.indexOf('--root');
  const root = rootArg > 0 ? path.resolve(process.argv[rootArg + 1]) : path.resolve(__dirname, '..');
  if (pluginsOf(root) === null) {
    console.error(`lint-plugin-state-paths: no plugins/ under ${root}`);
    process.exit(2);
  }
  const problems = lintTree(root);

  if (process.argv.includes('--print-baseline')) {
    console.log(JSON.stringify(baselineOf(problems), null, 2));
    return;
  }

  const baselineFile = path.join(root, 'tools', BASELINE_NAME);
  const baseline = fs.existsSync(baselineFile) ? JSON.parse(fs.readFileSync(baselineFile, 'utf8')) : {};
  const { unlisted, stale } = compare(problems, baseline);
  for (const p of unlisted) console.error(`  - [${p.check}] ${p.entry}: ${p.message}`);
  for (const p of stale) console.error(`  - [${p.check}] ${p.entry}: ${p.message}`);
  if (unlisted.length > 0 || stale.length > 0) {
    console.error(`\nlint-plugin-state-paths: ${unlisted.length} new violation(s), ${stale.length} stale baseline ` +
      `entr${stale.length === 1 ? 'y' : 'ies'}. Every plugin has one state writer (Processor::getState) and one ` +
      'apply path (Processor::setState); see the root CLAUDE.md and specs/state-path-audit/fix-plan.md T8. ' +
      `A fixed violation is deleted from tools/${BASELINE_NAME}; a new one is fixed, never listed.`);
    process.exit(1);
  }
  const listed = Object.values(baseline).reduce((n, list) => n + list.length, 0);
  console.log(`lint-plugin-state-paths: OK - ${pluginsOf(root).length} plugins, ${listed} baseline entr` +
    `${listed === 1 ? 'y' : 'ies'} left`);
}

try {
  if (process.argv.includes('--self-test')) selfTest();
  else main();
} catch (err) {
  console.error(`lint-plugin-state-paths: internal error: ${err.stack || err}`);
  process.exit(2);
}
