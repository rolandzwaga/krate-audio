#!/usr/bin/env node
//
// lint-plugin-editor-windows.js
// =============================================================================
// A host may show two editor windows of one plugin instance, and one process may
// hold two instances. Everything that belongs to one window lives in that window's
// set, in Krate::Plugins::EditorWindows<Views> (plugins/shared/src/ui/editor_windows.h).
//
// Why a lint: seven of nine plugins cached "the" editor and its views in the
// controller. A second window took the pointers over, so the first one froze, and
// any close nulled them all, so the window that stayed open froze too (2026-12-27).
//
// It walks every directory under plugins/ that has a CMakeLists.txt, so a new plugin
// is checked from its first push. The rules:
//   W1  a raw pointer to a view, an editor or a frame, single or in a container, as a
//       member of a controller class
//   W2  a timer, a control listener or a parameter watcher as a member of a
//       controller class, outside the shared solution
//   W3  a pointer (or a reference) to a pointer to an editor or view, as a member or
//       a parameter
//   W4  in didOpen or willClose: an assignment to a member, a clear, stop or reset of
//       a member, or an editor argument that is unnamed or cast to void
//   W5  a static or namespace-scope variable that is not constant, or a constant
//       pointer or handle to an object that can change
//   W6  newest() or newestEditor() outside a KRATE_PRESENTATION_API block and outside
//       a ...ForTest function
//
// Where: W1, W2 and W4 look at the controller classes in plugins/<p>/src/controller.
// W3 and W5 look at UI code: plugins/<p>/src/{controller,ui,update} and
// plugins/shared/src/{ui,display,midi,platform,preset,update}. W6 looks at all of
// plugins/<p>/src and plugins/shared/src.
//
// What the words mean here:
//   - A controller class derives from EditController or EditControllerEx1. Its nested
//     structs count too, and so does a struct of slots: every struct that is the
//     argument of an EditorWindows<> or PerEditorViews<>.
//   - A view type is one of VIEW_TYPES or EDITOR_TYPES below, whatever derives from
//     one in the plugin or in plugins/shared, and an interface declared there that such
//     a class implements (IArpLane). extern/ is not read: the CI job has no submodules.
//   - W2 leaves a struct of slots alone: a timer in it belongs to its window. A class
//     that derives from FObject is a watcher when it takes a Parameter or calls
//     addDependent. For a member declared as a base class (IPtr<FObject>) the classes
//     that the controller creates for it decide; when none is found, it is a hit.
//   - W3 does not count a local variable, nor the T** of a template: there the lint
//     sees a letter, not a view type.
//
// A line that is right carries "editor-window-ok: <reason>" on itself or on the line
// above. A marker without a reason, and one that no rule needs, are violations that no
// baseline can list.
//
// Baseline: tools/lint-plugin-editor-windows-baseline.json, { "entries": [ { rule,
// file, symbol } ] }, one entry per hit, sorted, without line numbers. It only
// shrinks: an unlisted hit fails, and so does an entry without a hit. A missing file
// counts as an empty one.
//
// What no lint can see. The runtime probe (tests/test_helpers/editor_windows_probe.h)
// covers each; the FR and SC numbers are those of specs/krate-demo-phase27/spec.md:
//
//   | Blind spot | Covered by |
//   |---|---|
//   | A view captured by a lambda or a callback | FR-041, and AddressSanitizer (SC-009) |
//   | The wrong window chosen at run time, through correct-looking code | FR-044 |
//   | An overlay or listener made only when none exists | FR-041 |
//   | Data consumed by the first window that asks | FR-041 step 1 |
//   | A gate or count that any close resets, outside `willClose` | FR-041 step 2 |
//   | State shared through an object that both windows hold | FR-041, FR-045 |
//   | A static inside vendored code | FR-045 |
//   | A static outside the folders of W5: the audio, state and preset code of a plugin, and `plugins/shared/src/{parameters,processor,presentation}` (in `presentation/`: seven test counters of the ON build, `helper/presentation_test_seams.cpp:17-47`) | FR-045 |
//
// The text of a macro is not read, so a static that a macro makes is not seen either.
//
// Usage:
//   node tools/lint-plugin-editor-windows.js                  # report, exit 1 on violations
//   node tools/lint-plugin-editor-windows.js --root <dir>     # lint another tree
//   node tools/lint-plugin-editor-windows.js --print-baseline # print today's hits as a baseline (review it)
//   node tools/lint-plugin-editor-windows.js --self-test      # check every rule on generated fixtures
//
// Exit codes: 0 = clean, 1 = violations or stale baseline entries, 2 = internal error
// (also a source file whose braces the lint cannot match).
// =============================================================================
'use strict';

const { spawnSync } = require('child_process');
const fs = require('fs');
const os = require('os');
const path = require('path');

const BASELINE = 'tools/lint-plugin-editor-windows-baseline.json';

// Everything in VSTGUI (lib, uidescription, plugin-bindings) that derives from CView. Compared with the vendored
// sources once: specs/krate-demo-phase27/evidence/base-check/shared.md, part 8.
const VIEW_TYPES = [
  'CView', 'CViewContainer', 'CFrame', 'CControl', 'CDataBrowser', 'CExternalView', 'CExternalControl', 'CGradientView',
  'CLayeredViewContainer', 'CAutoAnimation', 'COnOffButton', 'CCheckBox', 'CKickButton', 'CTextButton', 'CColorChooser',
  'CFontChooser', 'CKnobBase', 'CKnob', 'CAnimKnob', 'CListControl', 'CMovieBitmap', 'CMovieButton', 'COptionMenu',
  'CParamDisplay', 'CScrollbar', 'CSearchTextEdit', 'CSegmentButton', 'CSliderBase', 'CSlider', 'CVerticalSlider',
  'CHorizontalSlider', 'CSpecialDigit', 'CSplashScreen', 'CAnimationSplashScreen', 'CSwitchBase', 'CVerticalSwitch',
  'CHorizontalSwitch', 'CRockerSwitch', 'CTextEdit', 'CTextLabel', 'CMultiLineTextLabel', 'CVuMeter', 'CXYPad',
  'COpenGLView', 'CAutoLayoutContainerView', 'CRowColumnView', 'CScrollView', 'CShadowViewContainer', 'CSplitView',
  'CTabView', 'UIViewSwitchContainer', 'UIColorSlider', 'UICrossLines', 'UIEditView', 'UIOverlayView',
];
const EDITOR_TYPES = ['VST3Editor', 'AspectRatioVST3Editor', 'VSTGUIEditor', 'EditorView', 'VSTGUIEditorInterface',
  'AEffGUIEditor'];
const LISTENER_TYPES = ['IControlListener', 'IController', 'DelegationController', 'UIDescriptionViewSwitchController',
  'GroupController', 'PadController', 'IDependent'];
const CONTROLLER_BASES = ['EditController', 'EditControllerEx1'];
const SET_TEMPLATES = ['EditorWindows', 'PerEditorViews'];

const UI_FOLDERS = ['controller', 'ui', 'update'];
const SHARED_UI_FOLDERS = ['ui', 'display', 'midi', 'platform', 'preset', 'update'];
/// The two that define newest() and newestEditor().
const NEWEST_HOME = ['plugins/shared/src/ui/per_editor_views.h', 'plugins/shared/src/ui/editor_windows.h'];

// ---- Files and text -------------------------------------------------------------------------------------------

function filesUnder(dir) {
  if (!fs.existsSync(dir)) return [];
  const out = [];
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) out.push(...filesUnder(full));
    else if (['.h', '.hpp', '.cpp', '.mm'].includes(path.extname(entry.name))) out.push(full);
  }
  return out.sort();
}

/// Every directory under plugins/ with a CMakeLists.txt, `shared` among them.
function pluginsOf(root) {
  const dir = path.join(root, 'plugins');
  return fs.readdirSync(dir, { withFileTypes: true })
    .filter((e) => e.isDirectory() && fs.existsSync(path.join(dir, e.name, 'CMakeLists.txt')))
    .map((e) => e.name)
    .sort();
}

/// The text with comments and string / char literal contents blanked (newlines kept), so an offset in the result is an
/// offset in the source.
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

/// Blanks the preprocessor lines and tells for each line (from 0) whether it is inside a KRATE_PRESENTATION_API block.
function preprocess(code) {
  const lines = code.split('\n');
  const inPresentation = [];
  const stack = [];
  let continued = false;
  lines.forEach((line, i) => {
    const directive = continued ? null : /^\s*#\s*(\w+)\s*(.*)$/.exec(line);
    if (directive) {
      const [, word, rest] = directive;
      if (word.startsWith('if')) {
        const off = word === 'ifndef' || /^!\s*(?:defined\b\s*\(?\s*)?KRATE_PRESENTATION_API\b/.test(rest);
        const named = /^!?\s*(?:defined\b\s*\(?\s*)?KRATE_PRESENTATION_API\b/.test(rest) && !rest.includes('||');
        stack.push({ inside: named && !off, elseInside: named && off });
      } else if (word.startsWith('el') && stack.length > 0) {
        stack[stack.length - 1].inside = stack[stack.length - 1].elseInside;
      } else if (word === 'endif') {
        stack.pop();
      }
    }
    if (directive || continued) {
      continued = /\\\s*$/.test(line);
      lines[i] = ' '.repeat(line.length);
    }
    inPresentation.push(stack.some((block) => block.inside));
  });
  return { code: lines.join('\n'), inPresentation };
}

// ---- A small C++ reader: scopes, classes and variable declarations ---------------------------------------------

const IDENT = /^[A-Za-z_]\w*$/;
const TOKEN = /[A-Za-z_]\w*|\d[\w.']*|"[^"]*"|'[^']*'|::|->|\+\+|--|[-+*/|&^%=!<>]=|&&|\|\||\S/g;
const CLOSER = { '(': ')', '[': ']', '{': '}' };

/// [{ t: text, p: offset }]. Attributes are left out; `operator` takes its symbol or type with it.
function tokenize(code) {
  const raw = [...code.matchAll(TOKEN)].map((m) => ({ t: m[0], p: m.index }));
  const out = [];
  for (let i = 0; i < raw.length; i++) {
    if (raw[i].t === '[' && raw[i + 1]?.t === '[') {
      for (let depth = 0; i < raw.length; i++) {
        if (raw[i].t === '[') depth++;
        else if (raw[i].t === ']' && --depth === 0) break;
      }
      continue;
    }
    out.push(raw[i]);
    if (raw[i].t === 'operator') {
      if (raw[i + 1]?.t === '(') i += 2;
      while (i + 1 < raw.length && raw[i + 1].t !== '(') i++;
    }
  }
  return out;
}

/// The positions in `head` (token indexes) outside every bracket; an opening bracket itself counts as outside.
function outside(tok, head) {
  const positions = [];
  let depth = 0;
  let angle = 0;
  let assigned = false;
  head.forEach((index, k) => {
    const t = tok[index].t;
    if (depth === 0 && t === '>' && angle > 0) angle--;
    else if (t === ')' || t === ']') depth--;
    else {
      if (depth === 0 && angle === 0) positions.push(k);
      if (t === '(' || t === '[') depth++;
      else if (depth === 0 && t === '<' && !assigned && IDENT.test(tok[head[k - 1]]?.t ?? '')) angle++;
      else if (depth === 0 && angle === 0 && t === '=') assigned = true;
    }
  });
  return positions;
}

/// The position in `head` of the bracket that closes the one at `open`.
function closing(tok, head, open) {
  const from = tok[head[open]].t;
  let depth = 0;
  for (let k = open; k < head.length; k++) {
    if (tok[head[k]].t === from) depth++;
    else if (tok[head[k]].t === (CLOSER[from] ?? '>') && --depth === 0) return k;
  }
  return head.length - 1;
}

/// `head` without a leading template<...> and without leading macros (DELEGATE_REFCOUNT(X), DEFINE_INTERFACES).
function withoutPrefix(tok, head) {
  let rest = head;
  while (rest.length > 1) {
    const t = tok[rest[0]].t;
    const next = tok[rest[1]].t;
    if (t === 'template' && next === '<') rest = rest.slice(closing(tok, rest, 1) + 1);
    else if (/^[A-Z][A-Z0-9_]{3,}$/.test(t) && next === '(') rest = rest.slice(closing(tok, rest, 1) + 1);
    else if (/^[A-Z][A-Z0-9]*_[A-Z0-9_]+$/.test(t) && IDENT.test(next)) rest = rest.slice(1);
    else break;
  }
  return rest;
}

/// The position of the "(" of the parameter list when `head` declares a function, else -1.
function parameterList(tok, head) {
  for (const k of outside(tok, head)) {
    const t = tok[head[k]].t;
    if (t === '=' || t === '{') return -1;
    if (t !== '(') continue;
    const before = tok[head[k - 1]]?.t ?? '';
    const first = tok[head[k + 1]]?.t ?? '';
    if (/^(?:decltype|alignas|noexcept|__declspec|__attribute__|explicit|requires)$/.test(before)) continue;
    if (first === '*' || first === '^') return -1;                                 // a pointer to a function
    if (/^(?:[\d"'&-].*|nullptr|true|false)$/.test(first)) return -1;              // Type name(value)
    return IDENT.test(before) || before === '>' ? k : -1;
  }
  return -1;
}

/// "Controller::didOpen" for the tokens that end before position `k` of `head`.
function qualifiedName(tok, head, k) {
  const parts = [];
  let j = k - 1;
  while (j >= 0) {
    if (tok[head[j]].t === '>') {
      let depth = 0;
      for (; j >= 0; j--) {
        if (tok[head[j]].t === '>') depth++;
        else if (tok[head[j]].t === '<' && --depth === 0) break;
      }
      j--;
    }
    if (j < 0 || !IDENT.test(tok[head[j]].t)) break;
    parts.unshift(tok[head[j]].t);
    if (tok[head[j - 1]]?.t !== '::') break;
    j -= 2;
  }
  return parts.join('::');
}

const SPECIFIERS = new Set(['static', 'inline', 'const', 'constexpr', 'constinit', 'thread_local', 'extern', 'mutable',
  'typedef', 'friend']);

/// { word, name, bases } when `head` (before its "{") opens a class or an enum, else null.
function classHead(tok, head) {
  let k = 0;
  while (k < head.length && SPECIFIERS.has(tok[head[k]].t)) k++;
  const word = tok[head[k]]?.t;
  if (!['class', 'struct', 'union', 'enum'].includes(word)) return null;
  const top = outside(tok, head);
  if (top.some((p) => tok[head[p]].t === '=')) return null;
  const colon = top.find((p) => p > k && tok[head[p]].t === ':') ?? head.length;
  const names = top.filter((p) => p > k && p < colon && IDENT.test(tok[head[p]].t) && tok[head[p]].t !== 'final');
  const bases = [];
  let base = null;
  for (const p of [...top.filter((q) => q > colon), head.length]) {
    const t = tok[head[p]]?.t ?? ',';
    if (t === ',') {
      if (base !== null) bases.push(base);
      base = null;
    } else if (IDENT.test(t) && !['public', 'protected', 'private', 'virtual'].includes(t)) {
      base = t;
    }
  }
  return { word, name: names.length > 0 ? tok[head[names[names.length - 1]]].t : '', bases };
}

/// Reads one file: its scopes { kind, name, parent, open, close, bases, params } and its variable declarations
/// { name, type, prefix, head, scope, first, at }. Throws when the braces do not match.
function parse(file, code) {
  const tok = tokenize(code);
  const scopes = [];
  const variables = [];
  const newScope = (kind, name, parent, open) => {
    const scope = { kind, name, parent, open, close: tok.length, bases: [], params: null };
    scopes.push(scope);
    return scope;
  };
  const fail = (index) => {
    throw new Error(`${file}:${lineOf(code, tok[index]?.p ?? code.length)}: the braces do not match`);
  };

  /// Notes the variable that `head` declares, if it declares one.
  const declare = (scope, whole, bodyEnd) => {
    let head = scope.kind === 'block' ? whole : withoutPrefix(tok, whole);
    if (scope.kind === 'block') {  // only a static counts there; it may follow a label or a condition
      let from = head.findIndex((index) => ['static', 'thread_local'].includes(tok[index].t));
      if (from === -1) return;
      while (from > 0 && SPECIFIERS.has(tok[head[from - 1]].t)) from--;
      head = head.slice(from);
    } else if (bodyEnd === whole.length) {
      return;  // a class or an enum without a variable
    }
    const words = head.map((index) => tok[index].t);
    if (words.length < 2) return;
    let k = 0;
    while (k < words.length && SPECIFIERS.has(words[k])) k++;
    const prefix = words.slice(0, k);
    if (prefix.some((word) => ['typedef', 'friend', 'extern'].includes(word))) return;
    if (/^(?:using|namespace|concept|static_assert|template|enum|public|protected|private)$/.test(words[k])) return;
    if (['class', 'struct', 'union'].includes(words[k]) && words.length <= k + 2) return;  // a forward declaration
    const top = outside(tok, head);
    let end = top.find((p) => ['=', '{', '[', ':'].includes(words[p])) ?? words.length;
    const paren = top.find((p) => p < end && words[p] === '(' && !['decltype', 'alignas'].includes(words[p - 1]));
    const note = (at, type) => variables.push({ name: words[at], type, prefix, words, scope, first: head[0], at: head[at] });
    if (paren !== undefined && words[paren + 1] === '*') {  // Type (*name)(...)
      note(paren + 2, [...words.slice(k, paren), '(']);
      return;
    }
    if (paren !== undefined) {
      if (scope.kind !== 'block' && parameterList(tok, head) !== -1) return;
      end = paren;
    }
    const at = end - 1;
    if (at <= k - 1 || !IDENT.test(words[at] ?? '') || words[at - 1] === '::') return;  // `::`: declared in its class
    if (at > k) note(at, words.slice(k, at));
  };

  let i = 0;
  const read = (scope) => {
    let head = [];
    let bodyEnd = -1;  // the length of `head` when a class or enum body ended
    let depth = 0;
    while (i < tok.length) {
      const t = tok[i].t;
      if (t === '}') {
        if (scope.parent === null) fail(i);
        scope.close = i++;
        return;
      }
      if (t === '{') {
        const open = i++;
        const plain = withoutPrefix(tok, head);
        const isClass = depth === 0 ? classHead(tok, plain) : null;
        const words = head.map((index) => tok[index].t);
        if (isClass !== null) {
          const child = newScope(isClass.word === 'enum' ? 'enum' : 'class', isClass.name, scope, open);
          child.bases = isClass.bases;
          read(child);
          const colon = head.findIndex((index, k) => tok[index].t === ':' && k > 0);
          if (colon !== -1) head = head.slice(0, colon);
          bodyEnd = head.length;
        } else if (depth === 0 && scope.kind !== 'block' &&
                   (words.includes('namespace') || (words[0] === 'extern' && words.length === 2))) {
          read(newScope('namespace', '', scope, open));
          head = [];
        } else {
          const params = depth === 0 && scope.kind !== 'block' ? parameterList(tok, plain) : -1;
          const paramsEnd = params === -1 ? -1 : closing(tok, plain, params);
          const initList = params !== -1 &&
            outside(tok, plain).some((p) => p > paramsEnd && tok[plain[p]].t === ':');
          const last = tok[plain[plain.length - 1]]?.t ?? '';
          const isBody = params !== -1 && !(initList && (IDENT.test(last) || last === '>'));
          const child = newScope('block', isBody ? qualifiedName(tok, plain, params) : '', scope, open);
          if (isBody) child.params = plain.slice(params + 1, paramsEnd);
          read(child);
          if (isBody) head = [];
          else if (scope.kind === 'block' && depth === 0 && !words.includes('=') && !words.includes('static')) head = [];
          else head.push(open);
        }
        continue;
      }
      if (t === '(' || t === '[') depth++;
      else if (t === ')' || t === ']') depth--;
      if (depth === 0 && t === ';') {
        if (scope.kind !== 'enum') declare(scope, head, bodyEnd);
        head = [];
        bodyEnd = -1;
        i++;
        continue;
      }
      if (depth === 0 && t === ':' && scope.kind === 'class' && head.length > 0 &&  // also behind DELEGATE_REFCOUNT(X)
          ['public', 'protected', 'private'].includes(tok[head[head.length - 1]].t)) {
        head = [];
        i++;
        continue;
      }
      head.push(i++);
    }
    if (scope.parent !== null) fail(scope.open);
  };
  read(newScope('namespace', '', null, -1));

  // For each token, the bracket it is in.
  const opener = new Array(tok.length).fill(-1);
  const stack = [];
  tok.forEach(({ t }, index) => {
    if (')]}'.includes(t)) stack.pop();
    opener[index] = stack.length > 0 ? stack[stack.length - 1] : -1;
    if ('([{'.includes(t)) stack.push(index);
  });
  const byOpen = new Map(scopes.map((scope) => [scope.open, scope]));
  const scopeAt = (index) => {
    let o = opener[index];
    while (o !== -1 && tok[o].t !== '{') o = opener[o];
    return byOpen.get(o);
  };
  return { file, code, tok, scopes, variables, opener, scopeAt };
}

function lineOf(code, offset) {
  let line = 1;
  for (let i = code.indexOf('\n'); i !== -1 && i < offset; i = code.indexOf('\n', i + 1)) line++;
  return line;
}

/// "Controller::Guard": the classes and functions around and including `scope`.
function pathOf(scope) {
  const parts = [];
  for (let s = scope; s !== null; s = s.parent) if (s.name !== '') parts.unshift(s.name);
  return parts.join('::');
}

function readSource(root, file) {
  const text = fs.readFileSync(file, 'utf8').replace(/\r\n/g, '\n');
  const rel = path.relative(root, file).replace(/\\/g, '/');
  const { code, inPresentation } = preprocess(codeOnly(text));
  return { ...parse(rel, code), text, inPresentation, folder: rel.split('/')[3] };
}

// ---- What is a view, a listener, a watcher --------------------------------------------------------------------

/// The names of `seeds` and of every class of `sources` that derives from one.
function derivedFrom(classes, seeds) {
  const names = new Set(seeds);
  for (let before = -1; before !== names.size;) {
    before = names.size;
    for (const c of classes) if (c.name !== '' && c.bases.some((base) => names.has(base))) names.add(c.name);
  }
  return names;
}

/// The types that the rules ask about, as the sources of one plugin and of plugins/shared declare them.
function typesOf(sources) {
  const classes = sources.flatMap((source) => source.scopes.filter((s) => s.kind === 'class'));
  const viewClasses = derivedFrom(classes, [...VIEW_TYPES, ...EDITOR_TYPES]);
  const listeners = derivedFrom(classes, LISTENER_TYPES);
  const controllers = derivedFrom(classes, CONTROLLER_BASES);

  // An interface that a view implements: the other bases of the view classes, when they are declared here.
  const views = new Set(viewClasses);
  const declared = new Map(classes.map((c) => [c.name, c]));
  const addInterfaces = (c) => {
    for (const base of c.bases) {
      if (!declared.has(base) || views.has(base) || listeners.has(base)) continue;
      views.add(base);
      addInterfaces(declared.get(base));
    }
  };
  classes.filter((c) => viewClasses.has(c.name)).forEach(addInterfaces);

  // A watcher: an FObject that takes a Parameter or registers itself as a dependent, in its class or in a member
  // function outside of it; and whatever derives from one.
  const objects = derivedFrom(classes, ['FObject']);
  const watches = new Set();
  for (const { tok, scopes } of sources) {
    for (const s of scopes) {
      const owner = s.kind === 'class' ? s.name : s.name.split('::').slice(-2, -1)[0];
      if (!objects.has(owner)) continue;
      const words = [...(s.params ?? []).map((index) => tok[index].t), ...tok.slice(s.open, s.close).map(({ t }) => t)];
      if (words.includes('Parameter') || words.includes('addDependent')) watches.add(owner);
    }
  }
  return { views, listeners, objects, controllers, watchers: derivedFrom(classes, watches) };
}

/// The classes that the sources create for the member `name`: name = new X(...), name[i] = owned(new X(...)).
function createdFor(sources, name) {
  const found = new Set();
  for (const { tok } of sources) {
    tok.forEach(({ t }, i) => {
      if (t !== name) return;
      let j = i + 1;
      if (tok[j]?.t === '[') while (tok[j] && tok[j++].t !== ']');
      if (tok[j]?.t !== '=') return;
      for (; tok[j] && tok[j].t !== ';' && tok[j].t !== 'new'; j++);
      if (tok[j]?.t !== 'new') return;
      for (j++; IDENT.test(tok[j]?.t ?? '') && tok[j + 1]?.t === '::'; j += 2);
      found.add(tok[j].t);
    });
  }
  return found;
}

// ---- The rules ------------------------------------------------------------------------------------------------

const ASSIGNS = new Set(['=', '+=', '-=', '*=', '/=', '|=', '&=', '^=', '%=', '++', '--']);

/// Whether `type` (words) holds a `T*` with T in `names`, outside the parameter list of a function type.
function holdsPointerTo(type, names) {
  let depth = 0;
  return type.some((word, i) => {
    if (word === '(') depth++;
    else if (word === ')') depth--;
    if (depth > 0 || !names.has(word)) return false;
    let j = i + 1;
    while (type[j] === 'const') j++;
    if (type[j] !== '*') return false;
    j++;
    while (type[j] === 'const') j++;
    return type[j] !== '*' && type[j] !== '&';  // those are W3's
  });
}

/// Why a static or namespace-scope variable is no constant, or null when it is one.
function whyNotConstant({ type, prefix, words }) {
  const isConstexpr = prefix.includes('constexpr');
  let toChangeable = false;  // a `*` or `&`, also in a template argument, to something that is not const
  let depth = 0;
  let segment = [...prefix];  // the words of the type in front of the next `*`
  const outer = [];           // the segments around a template argument
  let ownConst = isConstexpr || prefix.includes('const');
  for (const word of type) {
    if (word === '(') depth++;
    else if (word === ')') depth--;
    else if (depth > 0) continue;
    else if (word === '<') outer.push(segment), (segment = []);
    else if (word === '>') segment = outer.pop() ?? [];
    else if (word === ',') segment = [];
    else if (word === '*' || word === '&') {
      // constexpr auto& names a constant or a static object that has a hit of its own.
      if (!segment.includes('const') && !(isConstexpr && word === '&' && segment.includes('auto'))) toChangeable = true;
      segment = [];
      if (outer.length === 0) ownConst = isConstexpr || word === '&';
    } else {
      segment.push(word);
      if (word === 'const' && outer.length === 0) ownConst = true;
    }
  }
  if (!ownConst) return 'a variable that can change';
  if (toChangeable) return 'a constant pointer to an object that can change';
  const handle = type.findIndex((word) => ['IPtr', 'OPtr', 'SharedPointer', 'unique_ptr', 'shared_ptr'].includes(word));
  if (handle !== -1 && type[handle + 2] !== 'const') return 'a constant handle to an object that can change';
  if (type.includes('auto') && words.slice(words.indexOf('=')).some((word) =>
    /^(?:new|owned|shared|makeOwned|make_unique|make_shared)$/.test(word))) {
    return 'a constant handle to an object that can change';
  }
  return null;
}

/// All hits of one plugin (or of plugins/shared), without the markers.
function hitsOf(plugin, own, sources) {
  const hits = [];
  const add = (rule, source, first, at, symbol, text) => {
    const line = lineOf(source.code, source.tok[at].p);
    if (hits.some((h) => h.rule === rule && h.file === source.file && h.line === line && h.symbol === symbol)) return;
    hits.push({ rule, file: source.file, line, firstLine: lineOf(source.code, source.tok[first].p), symbol, text });
  };
  const types = typesOf(sources);
  const inController = own.filter((source) => plugin !== 'shared' && source.folder === 'controller');
  const inUi = own.filter((source) => (plugin === 'shared' ? SHARED_UI_FOLDERS : UI_FOLDERS).includes(source.folder));

  // The structs of slots, by name.
  const slotStructs = new Set();
  for (const { tok } of own) {
    tok.forEach(({ t }, i) => {
      if (!SET_TEMPLATES.includes(t) || tok[i + 1]?.t !== '<') return;
      let j = i + 2;
      while (IDENT.test(tok[j]?.t ?? '') && tok[j + 1]?.t === '::') j += 2;
      if (tok[j + 1]?.t === '>') slotStructs.add(tok[j].t);
    });
  }

  // W1, W2: the members of the controller classes and of the structs of slots.
  for (const source of plugin === 'shared' ? [] : own) {
    for (const variable of source.variables) {
      if (variable.scope.kind !== 'class') continue;
      const around = [];
      for (let s = variable.scope; s !== null && s.kind === 'class'; s = s.parent) around.push(s.name);
      const isSlots = around.some((name) => slotStructs.has(name));
      const isController = source.folder === 'controller' && around.some((name) => types.controllers.has(name));
      if (!isSlots && !isController) continue;
      const symbol = `${pathOf(variable.scope)}::${variable.name}`;
      if (holdsPointerTo(variable.type, types.views)) {
        add('W1', source, variable.first, variable.at, symbol,
          'a raw pointer to a view or an editor; make it a ViewSlot in the set of the window');
        continue;
      }
      if (isSlots) continue;
      const names = variable.type.filter((word) => !types.views.has(word) && !types.controllers.has(word));
      const made = names.some((word) => types.objects.has(word)) ? [...createdFor(own, variable.name)] : [];
      const isOne = (word) => ['CVSTGUITimer', 'WatchedControl'].includes(word) || types.listeners.has(word) ||
        types.watchers.has(word);
      if (names.some(isOne) || made.some(isOne) || (names.includes('FObject') && made.length === 0)) {
        add('W2', source, variable.first, variable.at, symbol,
          'a timer, listener or watcher of the controller; use the tick, listen() or watch() of EditorWindows');
      }
    }
  }

  // W3: view** and view*& as a member or a parameter.
  for (const source of inUi) {
    const { tok, opener } = source;
    tok.forEach(({ t }, i) => {
      if (!types.views.has(t)) return;
      let j = i + 1;
      while (tok[j]?.t === 'const') j++;
      if (tok[j]?.t !== '*') return;
      j++;
      while (tok[j]?.t === 'const') j++;
      if (tok[j]?.t !== '*' && tok[j]?.t !== '&') return;
      j++;
      while (tok[j]?.t === 'const') j++;
      const name = IDENT.test(tok[j]?.t ?? '') ? tok[j].t : 'unnamed';
      let start = i;
      while (['::', 'const'].includes(tok[start - 1]?.t) ||
             (tok[start].t === '::' && IDENT.test(tok[start - 1]?.t ?? ''))) start--;
      if (tok[start - 1]?.t === '<' && /_cast$/.test(tok[start - 2]?.t ?? '')) return;
      const scope = source.scopeAt(i);
      const open = opener[i];
      const text = 'a pointer to a pointer to a view or an editor follows the window opened last; pass the window';
      if (open !== -1 && tok[open].t === '(') {
        const before = tok[open - 1]?.t ?? '';
        if (before !== ']' && (!IDENT.test(before) || /^(?:for|if|while|switch|catch|return|sizeof)$/.test(before))) return;
        const head = Array.from({ length: open }, (_, k) => k);
        const callee = before === ']' ? '' : qualifiedName(tok, head, open);
        add('W3', source, start, i, `${[pathOf(scope), callee].filter((part) => part !== '').join('::')}(${name})`, text);
      } else if (scope.kind === 'class' && tok[j + 1]?.t !== '(') {
        add('W3', source, start, i, `${pathOf(scope)}::${name}`, text);
      }
    });
  }

  // W4: didOpen and willClose of the controller classes.
  for (const source of inController) {
    const { tok } = source;
    for (const scope of source.scopes) {
      const [name, owner] = pathOf(scope).split('::').reverse();
      if (scope.params === null || !['didOpen', 'willClose'].includes(name) || !types.controllers.has(owner)) continue;
      const where = `${owner}::${name}`;
      const noArgument = (at) => add('W4', source, at, at, `${where}(the editor argument)`,
        'the function does not ask which window opens or closes');
      const lastParam = scope.params[scope.params.length - 1];
      const editor = lastParam !== undefined && IDENT.test(tok[lastParam].t) ? tok[lastParam].t : null;
      if (editor === null) noArgument(scope.open);

      const aliases = new Map();  // for (auto& alias : member_)
      for (let i = scope.open; i < scope.close; i++) {
        const t = tok[i].t;
        const next = (n) => tok[i + n]?.t;
        if (t === ':' && IDENT.test(tok[i - 1].t) && tok[i - 2].t === '&' && next(2) === ')') {
          if (/_$/.test(next(1))) aliases.set(tok[i - 1].t, next(1));
          else aliases.delete(tok[i - 1].t);
        }
        if (editor !== null && t === editor &&
            ((tok[i - 1].t === ')' && tok[i - 2].t === 'void' && tok[i - 3].t === '(') ||
             (tok[i - 1].t === '(' && tok[i - 2].t === '>' && tok[i - 3].t === 'void'))) {
          noArgument(i);
        }
        const member = /^[A-Za-z]\w*_$/.test(t) ? t : aliases.get(t);
        if (member === undefined || tok[i - 1].t === '.' || tok[i - 1].t === '::' ||
            (tok[i - 1].t === '->' && tok[i - 2].t !== 'this')) continue;
        let j = i + 1;
        for (;;) {
          if (tok[j].t === '[') {
            for (let depth = 0; j < scope.close; j++) {
              if (tok[j].t === '[') depth++;
              else if (tok[j].t === ']' && --depth === 0) break;
            }
            j++;
          } else if (tok[j].t === '.' && tok[j + 2].t !== '(') {
            j += 2;
          } else {
            break;
          }
        }
        const assigns = ASSIGNS.has(tok[j].t) || ['++', '--'].includes(tok[i - 1].t);
        const ends = ['.', '->'].includes(tok[j].t) && tok[j + 2].t === '(' &&
          /^(?:clear|stop|reset|release)|^(?:fill|store|exchange)$/.test(tok[j + 1].t);
        if (assigns || ends) {
          add('W4', source, i, i, `${where}(${member})`,
            'what happens at an open or a close belongs in the hooks of EditorWindows');
        }
      }
    }
  }

  // W5: statics.
  for (const source of inUi) {
    for (const variable of source.variables) {
      const { scope, prefix, name } = variable;
      if (scope.kind === 'class' && !prefix.includes('static')) continue;
      const why = whyNotConstant(variable);
      const symbol = [pathOf(scope), name].filter((part) => part !== '').join('::');
      if (why !== null) add('W5', source, variable.first, variable.at, symbol, `${why}, and all instances share it`);
    }
  }

  // W6: the newest window.
  for (const source of own.filter((s) => !NEWEST_HOME.includes(s.file))) {
    source.tok.forEach(({ t, p }, i) => {
      if ((t !== 'newest' && t !== 'newestEditor') || source.tok[i + 1]?.t !== '(') return;
      const scope = source.scopeAt(i);
      if (scope.kind !== 'block') return;  // a declaration
      if (source.inPresentation[lineOf(source.code, p) - 1]) return;
      const where = pathOf(scope);
      if (where.split('::').some((part) => part.endsWith('ForTest'))) return;
      add('W6', source, i, i, `${where}(${t})`, 'the window opened last is for presentation code and ...ForTest functions');
    });
  }
  return hits;
}

/// Takes out the hits that a marker excuses, and adds the markers that are wrong.
function applyMarkers(source, hits) {
  const left = [...hits];
  const wrong = [];
  source.text.split('\n').forEach((text, i) => {
    const marker = /editor-window-ok(?:\s*:\s*(\S.*))?/.exec(text);
    if (!marker) return;
    const line = i + 1;
    const excused = left.filter((hit) => line >= hit.firstLine - 1 && line <= hit.line);
    const onTheLine = excused.filter((hit) => line >= hit.firstLine);
    for (const hit of onTheLine.length > 0 ? onTheLine : excused) left.splice(left.indexOf(hit), 1);
    const add = (symbol, why) => wrong.push({ rule: 'marker', file: source.file, line, symbol, text: why });
    if (!marker[1]) add('without a reason', 'write "editor-window-ok: <reason>"');
    else if (excused.length === 0) add('not needed', 'no rule finds anything on this line or the next; delete the marker');
  });
  return [...left, ...wrong];
}

/// Every hit of the tree: [{ rule, file, line, symbol, text }]. `rule` is W1 to W6, or "marker" for a wrong marker.
function findHits(root) {
  const sources = new Map(pluginsOf(root).map((plugin) =>
    [plugin, filesUnder(path.join(root, 'plugins', plugin, 'src')).map((file) => readSource(root, file))]));
  const shared = sources.get('shared') ?? [];
  const all = [];
  for (const [plugin, own] of sources) {
    const hits = hitsOf(plugin, own, plugin === 'shared' ? own : [...own, ...shared]);
    for (const source of own) all.push(...applyMarkers(source, hits.filter((hit) => hit.file === source.file)));
  }
  return all.map(({ rule, file, line, symbol, text }) => ({ rule, file, line, symbol, text }))
    .sort((a, b) => (a.file === b.file ? a.line - b.line : a.file < b.file ? -1 : 1));
}

const keyOf = (entry) => `${entry.rule} ${entry.file} ${entry.symbol}`;

/// The hits that no entry excuses, and the entries that excuse none. One entry excuses one hit; a wrong marker is never
/// excused.
function applyBaseline(hits, baseline) {
  if (!Array.isArray(baseline?.entries)) throw new Error(`${BASELINE} does not hold { "entries": [ ... ] }`);
  const stale = [...baseline.entries];
  const unlisted = hits.filter((hit) => {
    const at = hit.rule === 'marker' ? -1 : stale.findIndex((entry) => keyOf(entry) === keyOf(hit));
    if (at !== -1) stale.splice(at, 1);
    return at === -1;
  });
  return { unlisted, stale };
}

// ---- Self-test ------------------------------------------------------------------------------------------------

// A plugin in the shared form, with the allowed shapes that look most like a defect. Each case puts code at the @marks,
// so the planted line is the only thing that differs from a clean tree.
const FIXTURE = {
  'plugins/shared/CMakeLists.txt': '',
  'plugins/shared/src/ui/per_editor_views.h': `
template <typename Views> class PerEditorViews {
public:
    const Views* newest() const { return entries_.empty() ? nullptr : &entries_.back().views; }
    VSTGUI::VST3Editor* newestEditor() const { return entries_.back().editor; }
};
`,
  'plugins/shared/src/ui/editor_windows.h': `
template <typename Views> class EditorWindows {
public:
    const Views* newest() const { return windows_.newest(); }
    PerEditorViews<Window> windows_;
};
`,
  'plugins/shared/src/ui/lanes.h': `
namespace Krate::Plugins {
class IArpLane { public: virtual ~IArpLane() = default; };
class ArpLaneEditor : public VSTGUI::CControl, public IArpLane {
    static constexpr const char* kNames[] = {"one", "two"};
};
class ArpModifierLane final : public ArpLaneEditor {};
struct ArpLaneEditorCreator : VSTGUI::ViewCreatorAdapter { ArpLaneEditorCreator(); };
inline const ArpLaneEditorCreator gArpLaneEditorCreator;
//@shared
}
`,
  'plugins/shared/src/ui/store.cpp': `
bool& inMemoryMode() {
    // editor-window-ok: test mode only
    static bool on = false;
    return on;
}
`,
  'plugins/shared/src/presentation/seams.cpp': 'static int outsideTheFoldersOfW5 = 0;\n',
  'plugins/zp/CMakeLists.txt': '',
  'plugins/zp/src/processor/processor.cpp': 'static int alsoOutside = 0;\n',
  'plugins/zp/src/controller/watchers.h': `
#pragma once
namespace Zp {
class VisibilityWatcher : public Steinberg::FObject {
public:
    VisibilityWatcher(Steinberg::Vst::Parameter* watched, int tag) : watched_(watched), tag_{tag} {
        watched_->addDependent(this);
    }
private:
    Steinberg::Vst::Parameter* watched_ = nullptr;
    int tag_;
};
class DragBridge : public Steinberg::FObject {  // stateless, one per controller
public:
    explicit DragBridge(Steinberg::Vst::EditControllerEx1* controller);
};
class ClickListener : public VSTGUI::IControlListener {
    VSTGUI::CView* outsideAController_ = nullptr;
};
//@watchers
}
`,
  'plugins/zp/src/controller/controller.h': `
#pragma once
#define ZP_MAKES_A_STATIC static int inAMacro
namespace Zp {
struct EditorViews {
    Krate::Plugins::ViewSlot<Krate::Plugins::IArpLane> lane;
    std::array<Krate::Plugins::ViewSlot<VSTGUI::CView>, 4> rows;
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> drawerAnimation;
    int page = 0;
    //@slots
};
class Controller : public Steinberg::Vst::EditControllerEx1,
                   public VSTGUI::VST3EditorDelegate
#if KRATE_PRESENTATION_API
                 , public IPresentationTransport
#endif
{
public:
    void didOpen(VSTGUI::VST3Editor* editor) override;
    void willClose(VSTGUI::VST3Editor* editor) override;
    static Steinberg::FUnknown* createInstance(void*) { return new Controller(); }
    const EditorViews* viewsForTest() const { return windows_.newest(); }
    //@public
    DEFINE_INTERFACES
        DEF_INTERFACE(Steinberg::Vst::IMidiMapping)
    END_DEFINE_INTERFACES(EditControllerEx1)
    DELEGATE_REFCOUNT(EditControllerEx1)
private:
    static constexpr const char* kPages[] = {"MAIN", "CORE"};
    static constexpr int kNumPages = 1 << 1;
    std::function<void(VSTGUI::CView*)> onView_ = [](VSTGUI::CView* view) { view->invalid(); };
    Steinberg::IPtr<Steinberg::FObject> dragBridge_;
    Steinberg::Vst::DataExchangeReceiverHandler dataExchangeReceiver_{this};
    Krate::Plugins::EditorWindows<EditorViews> windows_;
    //@member
};
}
`,
  'plugins/zp/src/controller/controller.cpp': `
#include "controller.h"
namespace Zp {
namespace {
constexpr int kLimit = 3;
const char* const kLabels[] = {"a", "b"};  // VSTGUI::CView* inAComment_ = nullptr;
const std::vector<std::string>& labels() {
    static const std::vector<std::string> kAll = [] { return std::vector<std::string>{"x"}; }();
    return kAll;
}
//@namespace
}
void Controller::didOpen(VSTGUI::VST3Editor* editor) {
    windows_.didOpen(editor);
    //@didOpen
}
void Controller::willClose(VSTGUI::VST3Editor* editor) {
    Krate::Plugins::closePresetBrowserIn(Krate::Plugins::frameOf(editor));
    windows_.willClose(editor);
    //@willClose
}
VSTGUI::CView* Controller::createCustomView() {
    dragBridge_ = Steinberg::owned(new DragBridge(this));
    VSTGUI::CView** local = findIt();
    for (auto* view : list) { log("static int inAString = 0;"); }
#if KRATE_PRESENTATION_API
    presentation_->opened(windows_.newestEditor());
#endif
    //@body
    return *local;
}
//@functions
}
`,
};

const CLOSING = 'void Controller::willClose(VSTGUI::VST3Editor* editor)';

// [name, { '@mark': code, '@@': [text of the fixture, its replacement] }, every hit as "rule symbol", sorted].
const CASES = [
  ['a plugin in the shared form is clean', {}, []],

  ['W1 a single editor', { '@member': 'VSTGUI::VST3Editor* activeEditor_ = nullptr;' }, ['W1 Controller::activeEditor_']],
  ['W1 an array of a derived view', { '@member': 'std::array<Krate::Plugins::ArpModifierLane*, 4> lanes_{};' },
    ['W1 Controller::lanes_']],
  ['W1 an interface that a view implements', { '@member': 'Krate::Plugins::IArpLane* velocityLane_ = nullptr;' },
    ['W1 Controller::velocityLane_']],
  ['W1 in a vector', { '@member': 'std::vector<VSTGUI::CView*> rows_;' }, ['W1 Controller::rows_']],
  ['W1 in a pair', { '@member': 'std::pair<int, const VSTGUI::CView*> row_;' }, ['W1 Controller::row_']],
  ['W1 in a map', { '@member': 'std::unordered_map<int, VSTGUI::CTextLabel*> labels_;' }, ['W1 Controller::labels_']],
  ['W1 in a nested struct', { '@member': 'struct Guard { VSTGUI::CFrame* frame_ = nullptr; };' },
    ['W1 Controller::Guard::frame_']],
  ['W1 in a struct of slots', { '@slots': 'VSTGUI::CControl* knob = nullptr;' }, ['W1 EditorViews::knob']],
  ['W1 after a macro without a semicolon', { '@public': 'DELEGATE_REFCOUNT(EditControllerEx1) VSTGUI::CView* view_;' },
    ['W1 Controller::view_']],
  ['W1 after a macro and an access label', { '@public': 'DELEGATE_REFCOUNT(EditController) private: VSTGUI::CView* view_; public:' },
    ['W1 Controller::view_']],

  ['W2 a timer', { '@member': 'VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> pollTimer_;' }, ['W2 Controller::pollTimer_']],
  ['W2 a listener', { '@member': 'std::unique_ptr<ClickListener> listener_;' }, ['W2 Controller::listener_']],
  ['W2 a watched control', { '@member': 'std::optional<Krate::Plugins::WatchedControl> watched_;' },
    ['W2 Controller::watched_']],
  ['W2 a watcher in an IPtr', { '@member': 'Steinberg::IPtr<VisibilityWatcher> watcher_;' }, ['W2 Controller::watcher_']],
  ['W2 watchers behind their base class', {
    '@member': 'std::array<Steinberg::IPtr<Steinberg::FObject>, 4> bands_;',
    '@body': 'bands_[0] = new VisibilityWatcher(parameter, 1);',
  }, ['W2 Controller::bands_']],
  ['W2 an FObject that nothing explains', { '@member': 'Steinberg::IPtr<Steinberg::FObject> unknown_;' },
    ['W2 Controller::unknown_']],
  ['W2 leaves a struct of slots alone', {
    '@slots': 'std::unique_ptr<ClickListener> listener; VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer;',
  }, []],

  ['W3 a member', { '@watchers': 'class Expander { VSTGUI::VST3Editor** editorPtr_ = nullptr; };' },
    ['W3 Expander::editorPtr_']],
  ['W3 a parameter', { '@watchers': 'class Expander { public: explicit Expander(VSTGUI::VST3Editor** editor, int tag); };' },
    ['W3 Expander::Expander(editor)']],
  ['W3 a parameter of a definition', { '@functions': 'Expander::Expander(VSTGUI::VST3Editor** editor) : tag_{1} {}' },
    ['W3 Expander::Expander(editor)']],
  ['W3 a reference to a pointer', { '@shared': 'void create(int tag, ArpLaneEditor*& out);' }, ['W3 create(out)']],
  ['W3 a parameter of a lambda', { '@body': 'auto set = [](VSTGUI::CView*& slot) { slot = nullptr; };' },
    ['W3 Controller::createCustomView(slot)']],
  ['W3 leaves a cast alone', { '@body': 'use(static_cast<VSTGUI::CView**>(raw));' }, []],
  ['W3 leaves a function result alone', { '@public': 'VSTGUI::CView** slotOf(int tag);' }, []],

  ['W4 an assignment', { '@willClose': 'page_ = 0;' }, ['W4 Controller::willClose(page_)']],
  ['W4 an assignment in didOpen', { '@didOpen': 'rows_[1].page = 2;' }, ['W4 Controller::didOpen(rows_)']],
  ['W4 a count', { '@didOpen': 'if (openCount_++ == 0) send();' }, ['W4 Controller::didOpen(openCount_)']],
  ['W4 an atomic', { '@willClose': 'closing_.store(true, std::memory_order_release);' },
    ['W4 Controller::willClose(closing_)']],
  ['W4 a clear', { '@willClose': 'registry_.clear();' }, ['W4 Controller::willClose(registry_)']],
  ['W4 a stop', { '@willClose': 'if (banner_) banner_->stopPolling();' }, ['W4 Controller::willClose(banner_)']],
  ['W4 a reset', { '@willClose': 'watcher_.reset();' }, ['W4 Controller::willClose(watcher_)']],
  ['W4 the elements of a member', { '@willClose': 'for (auto& watcher : bands_) { watcher = nullptr; }' },
    ['W4 Controller::willClose(bands_)']],
  ['W4 an unnamed editor', { '@@': [CLOSING, CLOSING.replace('editor)', '/*editor*/)')] },
    ['W4 Controller::willClose(the editor argument)']],
  ['W4 an editor cast to void', { '@willClose': '(void)editor;' }, ['W4 Controller::willClose(the editor argument)']],
  ['W4 an editor cast to void in the C++ way', { '@didOpen': 'static_cast<void>(editor);' },
    ['W4 Controller::didOpen(the editor argument)']],
  ['W4 leaves a comparison and a read alone', {
    '@willClose': 'if (page_ == 1 && names_.empty()) { const int local = page_; use(local, table_[1].get()); }',
  }, []],
  ['W4 leaves other functions alone', { '@body': 'page_ = 0; registry_.clear();' }, []],

  ['W5 static inline in a class', { '@shared': 'class Picker { static inline Picker* sOpenInstance_ = nullptr; };' },
    ['W5 Picker::sOpenInstance_']],
  ['W5 at namespace scope', { '@namespace': 'int openCount = 0;' }, ['W5 openCount']],
  ['W5 at namespace scope, in parentheses', { '@namespace': 'std::atomic<int> openCount(0);' }, ['W5 openCount']],
  ['W5 thread_local', { '@body': 'thread_local int depth = 0;' }, ['W5 Controller::createCustomView::depth']],
  ['W5 a static inside a lambda', { '@body': 'run([this](int id) { static int last = 0; last = id; });' },
    ['W5 Controller::createCustomView::last']],
  ['W5 a table without the second const', { '@body': 'static const char* names[] = {"A", "B"};' },
    ['W5 Controller::createCustomView::names']],
  ['W5 a constant pointer', { '@body': 'static Registry* const registry = find();' },
    ['W5 Controller::createCustomView::registry']],
  ['W5 a constant handle', { '@body': 'static const auto bridge = VSTGUI::makeOwned<Bridge>();' },
    ['W5 Controller::createCustomView::bridge']],
  ['W5 a constant list of pointers', { '@namespace': 'const std::vector<Registry*> registries = all();' },
    ['W5 registries']],
  ['W5 a constant pointer to a template class', { '@namespace': 'Table<const Row>* const table = nullptr;' }, ['W5 table']],
  ['W5 leaves constants alone', {
    '@namespace': 'const Registry* const kRegistry = nullptr; const Table<Row>* const kTable = nullptr; ' +
      'constexpr auto& kAlias = Traits::kNames; const std::array<const char*, 2> kPair{"a", "b"};',
  }, []],
  ['W5 leaves what is no variable alone', {
    '@namespace': 'static int count(int from); static_assert(kLimit == 3); extern int elsewhere; using Row = int; ' +
      'struct Later; enum class Kind : int { One = 1 }; template <typename H> concept Has = requires(H& h) { h.go(); };',
  }, []],

  ['W6 newest', { '@public': 'const EditorViews* views() const { return windows_.newest(); }' },
    ['W6 Controller::views(newest)']],
  ['W6 newestEditor', { '@body': 'show(windows_.newestEditor());' }, ['W6 Controller::createCustomView(newestEditor)']],
  ['W6 in the #else of the macro', { '@body': '\n#if KRATE_PRESENTATION_API\n#else\nshow(windows_.newest());\n#endif\n' },
    ['W6 Controller::createCustomView(newest)']],
  ['W6 allowed in the macro', { '@body': '\n#if KRATE_PRESENTATION_API\nshow(windows_.newest());\n#endif\n' }, []],
  ['W6 allowed in ...ForTest', { '@functions': 'int Controller::pageForTest() const { return windows_.newest()->page; }' }, []],

  ['a marker above', { '@member': '// editor-window-ok: a good reason\nVSTGUI::CView* view_ = nullptr;' }, []],
  ['a marker on the line', { '@member': 'VSTGUI::CView* view_ = nullptr;  // editor-window-ok: a good reason' }, []],
  ['a marker two lines above', { '@member': '// editor-window-ok: a good reason\n\nVSTGUI::CView* view_ = nullptr;' },
    ['W1 Controller::view_', 'marker not needed']],
  ['a marker without a reason', { '@member': 'VSTGUI::CView* view_ = nullptr;  // editor-window-ok:' },
    ['marker without a reason']],
  ['a marker that no rule needs', { '@member': 'int page_ = 0;  // editor-window-ok: a good reason' },
    ['marker not needed']],
];

/// Returns the number of failed cases.
function selfTest() {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'lint-editor-windows-'));
  let failed = 0;
  let count = 0;
  const expect = (name, want, got) => {
    ++count;
    if (JSON.stringify(want) === JSON.stringify(got)) return;
    ++failed;
    console.error(`self-test FAILED: ${name}:\n    want ${JSON.stringify(want)}\n    got  ${JSON.stringify(got)}`);
  };
  const write = (file, text) => {
    const full = path.join(root, file);
    fs.mkdirSync(path.dirname(full), { recursive: true });
    fs.writeFileSync(full, text);
  };
  const make = (changes) => {
    const [from, to] = changes['@@'] ?? ['', ''];
    for (const [file, text] of Object.entries(FIXTURE)) {
      write(file, text.replace(from, to).replace(/\/\/(@\w+)/g, (mark, name) => changes[name] ?? mark));
    }
  };
  const run = (...args) => spawnSync(process.execPath, [__filename, '--root', root, ...args], { encoding: 'utf8' });

  try {
    for (const [name, changes, want] of CASES) {
      make(changes);
      expect(name, want, findHits(root).map((hit) => `${hit.rule} ${hit.symbol}`).sort());
    }

    make({ '@member': 'VSTGUI::CView* view_ = nullptr;' });
    fs.rmSync(path.join(root, 'plugins/zp/CMakeLists.txt'));
    expect('a directory without a CMakeLists.txt is no plugin', [], findHits(root));

    make({ '@member': 'VSTGUI::CView* view_ = nullptr;\nVSTGUI::CView* other_ = nullptr;' });
    const file = 'plugins/zp/src/controller/controller.h';
    const lines = fs.readFileSync(path.join(root, file), 'utf8').split('\n');
    const hits = findHits(root);
    expect('the line of a hit', [`${file}:${lines.findIndex((line) => line.includes('CView* view_')) + 1}`],
      hits.slice(0, 1).map((hit) => `${hit.file}:${hit.line}`));

    const entry = (symbol) => ({ rule: 'W1', file, symbol });
    const compared = (entries) => {
      const { unlisted, stale } = applyBaseline(hits, { entries });
      return { unlisted: unlisted.map((hit) => hit.symbol), stale: stale.map((e) => e.symbol) };
    };
    const both = [entry('Controller::other_'), entry('Controller::view_')];
    expect('a full baseline', { unlisted: [], stale: [] }, compared(both));
    expect('an unlisted hit', { unlisted: ['Controller::other_'], stale: [] }, compared(both.slice(1)));
    expect('an entry without a hit', { unlisted: [], stale: ['Controller::gone_'] },
      compared([...both, entry('Controller::gone_')]));
    expect('one entry excuses one hit', { unlisted: [], stale: ['Controller::view_'] }, compared([...both, both[1]]));
    const marker = { rule: 'marker', file, line: 1, symbol: 'not needed', text: '' };
    const listed = applyBaseline([marker], { entries: [marker] });
    expect('a marker cannot be listed', [1, 1], [listed.unlisted.length, listed.stale.length]);

    expect('exit 1 on a hit without a baseline file', 1, run().status);
    write(BASELINE, run('--print-baseline').stdout);
    expect('the printed baseline holds every hit', both,
      JSON.parse(fs.readFileSync(path.join(root, BASELINE), 'utf8') || '{}').entries);
    expect('exit 0 with every hit listed', 0, run().status);
    make({});
    expect('exit 1 on stale entries', 1, run().status);
    write(BASELINE, '{ "entries": [] }\n');
    expect('exit 0 on a clean tree', 0, run().status);
    write(BASELINE, '[]\n');
    expect('exit 2 on a baseline of another shape', 2, run().status);
    fs.rmSync(path.join(root, BASELINE));
    make({ '@functions': 'void Controller::open() {' });
    expect('exit 2 on a file that cannot be read', 2, run().status);
    fs.rmSync(path.join(root, 'plugins'), { recursive: true });
    expect('exit 2 without plugins/', 2, run().status);
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
  if (failed > 0) console.error(`lint-plugin-editor-windows --self-test: ${failed} of ${count} case(s) failed`);
  else console.log(`lint-plugin-editor-windows --self-test: OK - ${count} cases`);
  return failed;
}

// ---- Main -----------------------------------------------------------------------------------------------------

function printBaseline(hits) {
  const entries = hits.filter((hit) => hit.rule !== 'marker')
    .map(({ rule, file, symbol }) => ({ rule, file, symbol }))
    .sort((a, b) => (keyOf(a) < keyOf(b) ? -1 : 1));
  console.log(entries.length === 0 ? '{ "entries": [] }'
    : `{ "entries": [\n${entries.map((entry) => `  ${JSON.stringify(entry)}`).join(',\n')}\n] }`);
}

function main() {
  if (process.argv.includes('--self-test')) return selfTest() === 0 ? 0 : 1;
  const rootArg = process.argv.indexOf('--root');
  const root = rootArg > 0 ? path.resolve(process.argv[rootArg + 1]) : path.resolve(__dirname, '..');
  const hits = findHits(root);
  if (process.argv.includes('--print-baseline')) {
    printBaseline(hits);
    return 0;
  }
  const baselineFile = path.join(root, BASELINE);
  const baseline = fs.existsSync(baselineFile) ? JSON.parse(fs.readFileSync(baselineFile, 'utf8')) : { entries: [] };
  const { unlisted, stale } = applyBaseline(hits, baseline);
  for (const hit of unlisted) console.error(`  - ${hit.file}:${hit.line}: [${hit.rule}] ${hit.symbol}: ${hit.text}`);
  for (const entry of stale) {
    console.error(`  - ${entry.file}: [${entry.rule}] ${entry.symbol}: no such hit any more; delete it from ${BASELINE}`);
  }
  if (unlisted.length > 0 || stale.length > 0) {
    console.error(`\nlint-plugin-editor-windows: ${unlisted.length} violation(s), ${stale.length} stale baseline ` +
      `entr${stale.length === 1 ? 'y' : 'ies'}. What belongs to one editor window lives in its set, in ` +
      'Krate::Plugins::EditorWindows (plugins/shared/src/ui/editor_windows.h). The header of this lint has the rules.');
    return 1;
  }
  console.log(`lint-plugin-editor-windows: OK - ${pluginsOf(root).length} directories, ` +
    `${baseline.entries.length} baseline entr${baseline.entries.length === 1 ? 'y' : 'ies'} left`);
  return 0;
}

try {
  process.exitCode = main();
} catch (err) {
  console.error(`lint-plugin-editor-windows: internal error: ${err.stack || err}`);
  process.exitCode = 2;
}
