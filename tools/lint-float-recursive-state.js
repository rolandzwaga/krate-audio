#!/usr/bin/env node
//
// lint-float-recursive-state.js
// =============================================================================
// Recursive per-sample state is double (dsp/CLAUDE.md, "Recursive per-sample state is double"; user ruling
// 2026-12-08). State that moves by a small step every sample (a smoother, a phase accumulator, a slow envelope, a
// one-pole or biquad state at a low cutoff) loses precision as the rate rises: the step shrinks about 4x from 44.1 to
// 192 kHz and drops below float's resolution (OnePoleSmoother, T5.27). Samples, buffers, delay lines and SIMD lanes
// stay float.
//
// Scope: dsp/include/krate/dsp/**. Flagged, in a function reachable per sample:
//   - a float member (`float x_`, `float a_, b_`, `std::array<float, N> x_`, `float x_[N]`) assigned from its own
//     value: `x_ += step`, `x_ -= / *= / /=`, `x_ = x_ * c + ...`, `x_ = a * x_ + b * in`, `x_[k] += inc_[k]`,
//     `x_[k] = c * x_[k] + ...`, and the same through an object (`s.z1 = a * s.z1 + in`) when the member's struct is
//     declared in the same file. A plain buffer write (`buf_[i] = in[i]`) is not recursive. A wrapper of only the old
//     value (`x_ = std::clamp(x_, lo, hi)`, `x_ = flushDenormal(x_)`) is not an accumulation and is not flagged.
//   - a float local declared before a per-sample loop and assigned from its own value inside it (`float p = phase_;
//     for (i < numSamples) p += inc;`). A per-sample loop's condition names samples, frames, a block, a chunk or a
//     slice (`i < numSamples`, `s < kControlChunkSamples`, `while (framesLeft > 0)`); a loop over partials, taps,
//     stages or channels inside one sample is not one. Blind spot: a loop bounded by a bare `n` is not recognised.
//   Buffers are not state: an array sized by the block (`std::array<float, kControlChunkSamples> carry_`) is not a
//   member this lint tracks, and `bus_[s] += x` inside `for (s = 0; s < numSamples; ++s)` is a buffer write.
// Per sample = reachable by name-based calls from a function named process*, tick*, next*, advance*, render* or
// step (every definition of a called name counts: unsure = per sample). Never per sample, whatever calls them:
// constructors, prepare*, reset*, init*, set* (parameter setters), setup*, configure*, allocate*, clear*, resize, load*,
// save*, trigger*, noteOn*, noteOff* (per event, not per sample).
// Lines are attributed to functions by tools/affected-tests.js' cxxScopes (comments and string contents removed).
//
// A line that is fine carries "float-state-ok: <reason>" on itself or on the line above (e.g. "SIMD lane, error
// bounded by the per-block reset"); a bare marker does not count.
//
// Ratchet: tools/lint-float-recursive-state-baseline.json lists today's sites as "<file> | <Class>::<member> |
// <function>" (a local: "<file> | local <name> | <Class>::<function>"), one entry per site however many lines update
// it. An unlisted site fails; a listed site that no longer hits is stale and fails too (delete it), so the baseline
// only shrinks.
//
// Usage:
//   node tools/lint-float-recursive-state.js                  # lint against the baseline
//   node tools/lint-float-recursive-state.js --report         # every site: file, member, function, lines, why per sample
//   node tools/lint-float-recursive-state.js --print-baseline # today's sites as a baseline (review it)
//   node tools/lint-float-recursive-state.js --root <dir>     # scan another checkout (e.g. a worktree at an older commit)
//   node tools/lint-float-recursive-state.js --self-test      # check every rule on generated fixtures
// Exit codes: 0 = clean, 1 = unlisted sites or stale baseline entries, 2 = internal error.
// =============================================================================
'use strict';

const fs = require('fs');
const path = require('path');
const { cxxScopes } = require('./affected-tests.js');

const ROOT = path.resolve(__dirname, '..');
const BASELINE = path.join(__dirname, 'lint-float-recursive-state-baseline.json');
const SCOPE = 'dsp/include/krate/dsp';
const SRC = /\.(?:h|hpp|inl|cpp)$/i;

const PER_SAMPLE_ROOT = /^(?:process\w*|tick\w*|next\w*|advance\w*|render\w*|step)$/;
const NOT_PER_SAMPLE = /^(?:prepare\w*|reset\w*|init\w*|set\w*|configure\w*|allocate\w*|clear\w*|resize|load\w*|save\w*|trigger\w*|noteO(?:n|ff)\w*)$/;
const KEYWORDS = /^(?:if|for|while|switch|catch|return|sizeof|alignof|decltype|static_assert|new|delete|throw|noexcept|alignas|defined|static_cast|reinterpret_cast|const_cast|dynamic_cast)$/;
const LOOP_HEAD = /^\s*(?:for|while|do)\b/;
const SAMPLE_WORD = /sample|frame|block|chunk|slice/i;
const BUFFER_DIM = /sample|frame|block|chunk|slice|interval/i;
const MARKER = /float-state-ok:\s*\w/;
const ASSIGN = /(?:\b([A-Za-z_]\w*)\s*(?:\[[^\]]*\])?\s*(?:\.|->)\s*)?\b([A-Za-z_]\w*)\s*(\[[^\]]*\])?\s*(\+=|-=|\*=|\/=|=(?!=))/g;

const esc = (s) => s.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');

function walk(root, dir, out) {
    let entries;
    try { entries = fs.readdirSync(path.join(root, dir), { withFileTypes: true }); } catch { return out; }
    for (const e of entries) {
        const rel = `${dir}/${e.name}`;
        if (e.isDirectory()) walk(root, rel, out);
        else if (SRC.test(e.name)) out.push(rel);
    }
    return out;
}

/// The scanned files: { path: text } under dsp/include/krate/dsp of `root`.
function repoFiles(root) {
    const files = {};
    for (const f of walk(root, SCOPE, [])) files[f] = fs.readFileSync(path.join(root, f), 'utf8');
    return files;
}

/// Split at top-level commas (outside (), [], {}, <>).
function splitTop(s) {
    const out = [];
    let depth = 0;
    let cur = '';
    for (const c of s) {
        if ('([{<'.includes(c)) ++depth;
        else if (')]}>'.includes(c)) --depth;
        if (c === ',' && depth === 0) { out.push(cur); cur = ''; } else cur += c;
    }
    out.push(cur);
    return out;
}

/// The float members a class-scope line declares: [name] (not static / constexpr / const, not a function). An array
/// sized by the block (`std::array<float, kControlChunkSamples> bus_`, `float scratch_[kMaxBlockSize]`) is a buffer,
/// not state, and is left out.
function floatMembersOf(code) {
    const names = [];
    for (let s of code.split(';')) {
        s = s.replace(/^\s*(?:public|private|protected)\s*:/, '').trim();
        const m = s.match(/^(?:alignas\s*\([^)]*\)\s*)?(?:(?:mutable|volatile)\s+)*(std::array\s*<\s*float\s*,[^>]*>|float)\s+(.*)$/);
        if (!m || BUFFER_DIM.test(m[1])) continue;
        for (const d of splitTop(m[2])) {
            const n = d.trim().match(/^([A-Za-z_]\w*)\s*((?:\[[^\]]*\]\s*)*)(?:=|\{|$)/);
            if (n && !BUFFER_DIM.test(n[2])) names.push(n[1]);
        }
    }
    return names;
}

/// The right-hand side of an assignment starting at `from`: up to the statement's `;` (or the `)` / `,` that closes
/// an enclosing for-header clause).
function rhsFrom(code, from) {
    let depth = 0;
    let j = from;
    for (; j < code.length; ++j) {
        const c = code[j];
        if ('([{'.includes(c)) ++depth;
        else if (')]}'.includes(c)) { if (depth === 0) break; --depth; } else if ((c === ';' || c === ',') && depth === 0) break;
    }
    return code.slice(from, j);
}

/// Does `s` never close more brackets than it opened (so "(" + s + ")" is one group)?
const balanced = (s) => { let d = 0; for (const c of s) { if ('([{'.includes(c)) ++d; else if (')]}'.includes(c) && --d < 0) return false; } return d === 0; };

/// Is `rhs` built from the target's own value? Keeping or wrapping the old value is not an accumulation: a call with
/// the old value as a whole argument (`std::clamp(x_, lo, hi)`, `sanitize(v, lo, hi, x_)`, `flushDenormal(x_)`) or a
/// conditional that keeps it (`ok ? v : x_`). A local initialised from the old value carries it one step
/// (`const float d = x_ - t_; x_ = t_ + d * c;`): `inits` maps the function's locals to their initialisers.
function readsItself(rhs, target, inits = new Map()) {
    const re = new RegExp(`(?<![\\w.>])${esc(target).replace(/\\\[/g, '\\s*\\[')}(?![\\w(])`);
    const s = rhs.trim();
    if (!re.test(s)) {
        return [...inits].some(([n, init]) => re.test(init) && new RegExp(`(?<![\\w.>])${n}(?![\\w(])`).test(s));
    }
    const call = s.match(/^[\w:]+\s*\(([\s\S]*)\)$/);
    if (call && balanced(call[1])) {
        const args = splitTop(call[1].replace(/[<>]/g, ' ')).map((a) => a.trim());
        if (args.every((a) => a === target || !re.test(a))) return false;
    }
    let d = 0;
    for (let j = 0; j < s.length; ++j) {
        const c = s[j];
        if ('([{'.includes(c)) ++d; else if (')]}'.includes(c)) --d;
        if (c !== '?' || d !== 0) continue;
        const rest = s.slice(j + 1);
        const colon = [...rest.matchAll(/(?<!:):(?!:)/g)].map((x) => x.index).find((k) => balanced(rest.slice(0, k)));
        if (colon === undefined) break;
        const [cond, a, b] = [s.slice(0, j), rest.slice(0, colon).trim(), rest.slice(colon + 1).trim()];
        if (!re.test(cond) && ((a === target && !re.test(b)) || (b === target && !re.test(a)))) return false;
        break;
    }
    return true;
}

/// Every recursive float update in `files`: [{ file, line, fn, owner, kind, code, why }] (line 1-based), unmarked.
function scan(files) {
    const parsed = {};
    for (const [f, text] of Object.entries(files)) parsed[f] = { raw: text.split(/\r?\n/), ...cxxScopes(text) };
    // Function bodies by name (constructors and destructors left out), and float members by class (and by file).
    const bodies = new Map();
    const floatByClass = new Map();
    const floatInFile = new Map();  // file -> Map(member name -> class)
    for (const [f, p] of Object.entries(parsed)) {
        floatInFile.set(f, new Map());
        p.lines.forEach((l, i) => {
            if (l.fn) {
                if (l.fn === l.cls) return;
                if (!bodies.has(l.fn)) bodies.set(l.fn, []);
                bodies.get(l.fn).push({ f, i });
            } else if (l.type && l.code) {
                for (const n of floatMembersOf(l.code)) {
                    if (!floatByClass.has(l.type)) floatByClass.set(l.type, new Set());
                    floatByClass.get(l.type).add(n);
                    if (!floatInFile.get(f).has(n)) floatInFile.get(f).set(n, l.type);
                }
            }
        });
    }
    // The per-sample reach: name -> the call that first reached it ({ from, at }, or null for a root).
    const why = new Map();
    const queue = [...bodies.keys()].filter((n) => PER_SAMPLE_ROOT.test(n) && !NOT_PER_SAMPLE.test(n)).map((n) => [n, null]);
    while (queue.length) {
        const [name, from] = queue.shift();
        if (why.has(name)) continue;
        why.set(name, from);
        for (const { f, i } of bodies.get(name)) {
            for (const m of parsed[f].lines[i].code.matchAll(/\b([A-Za-z_]\w*)\s*(?:<[^;()<>]*>)?\s*\(/g)) {
                const c = m[1];
                if (KEYWORDS.test(c) || NOT_PER_SAMPLE.test(c) || !bodies.has(c) || why.has(c)) continue;
                queue.push([c, { from: name, at: `${f}:${i + 1}` }]);
            }
        }
    }
    const hits = [];
    for (const [f, p] of Object.entries(parsed)) {
        if (!p.ok) continue;  // braces that do not balance: nothing attributed
        // One pass per function definition: its loop structure and its float locals.
        let cur = null;  // { fn, cls, stack: [loop heads | null], head, paren, locals: Map(name -> loops at decl) }
        p.lines.forEach((l, i) => {
            if (!l.fn || l.fn === l.cls) { cur = null; return; }
            if (!cur || cur.fn !== l.fn || cur.cls !== l.cls) cur = { fn: l.fn, cls: l.cls, stack: [], head: '', paren: 0, locals: new Map(), inits: new Map(), started: false };
            const code = l.code;
            if (!why.has(l.fn) || !code) { advance(cur, code, code.length); return; }
            const marked = MARKER.test(p.raw[i]) || (i > 0 && MARKER.test(p.raw[i - 1]));
            // Float locals declared on this line, with the loops open at the declaration.
            const decls = [...code.matchAll(/(?<![\w:<])float\s+([A-Za-z_]\w*)\s*(?==|\{|;|,)/g)].map((m) => [m[1], m.index]);
            const refs = [...code.matchAll(/(?<![\w:<])float\s*&\s*([A-Za-z_]\w*)\s*=\s*(?:([A-Za-z_]\w*)\s*(?:\[[^\]]*\])?\s*(?:\.|->)\s*)?([A-Za-z_]\w*)\s*;/g)];
            const events = [...code.matchAll(ASSIGN)].map((m) => ({ m, at: m.index + m[0].length - m[4].length }));
            const points = [...decls.map(([, at]) => at), ...events.map((e) => e.at)].sort((a, b) => a - b);
            const snaps = new Map();
            let pos = 0;
            for (const at of points) { advance(cur, code.slice(pos, at), at - pos); pos = at; snaps.set(at, loopsAt(cur)); }
            advance(cur, code.slice(pos), code.length - pos);
            for (const [n, at] of decls) cur.locals.set(n, { loops: snaps.get(at).open });
            for (const r of refs) {
                // float& z = z1_; (or = s.z1;) aliases a member: an update of z is an update of that member.
                const owner = r[2] ? floatInFile.get(f).get(r[3]) : (floatByClass.get(l.cls)?.has(r[3]) ? l.cls : null);
                if (owner) cur.locals.set(r[1], { alias: `${owner}::${r[3]}` });
            }
            const inits = [...code.matchAll(/(?<![\w:<])(?:const\s+)?(?:float|double|auto)\s+([A-Za-z_]\w*)\s*=\s*([^;]*)/g)];
            for (const d of inits) cur.inits.set(d[1], d[2]);
            if (marked) return;
            for (const { m, at } of events) {
                const [, obj, name, index, op] = m;
                if (/^(?:float|double|auto|int|const)$/.test(obj || '')) continue;
                const self = !obj || obj === 'this';
                const target = m[0].slice(0, m[0].length - op.length).replace(/^this\s*->\s*/, '').trim();  // the lvalue as written
                if (op === '=' && !readsItself(rhsFrom(code, at + op.length), target, cur.inits)) continue;
                const loops = snaps.get(at).all;
                // An element of a buffer indexed by its sample loop's own counter (bus_[s] += x) is a buffer write.
                if (index && sampleIndexed(index, loops)) continue;
                const local = self ? cur.locals.get(name) : null;
                let owner = null;
                let kind = 'member';
                let loop = null;
                if (local && local.alias) owner = local.alias;
                else if (local) {
                    loop = loops.slice(local.loops.length).find(sampleLoop);
                    if (!loop || index) continue;
                    loop = loop.trim().replace(/\s+/g, ' ');
                    owner = `local ${name}`;
                    kind = 'local';
                } else if (self) {
                    if (floatByClass.get(l.cls)?.has(name)) owner = `${l.cls}::${name}`;
                } else if (floatInFile.get(f).has(name)) {
                    owner = `${floatInFile.get(f).get(name)}::${name}`;
                }
                if (!owner) continue;
                hits.push({ file: f, line: i + 1, fn: kind === 'local' ? `${l.cls || ''}${l.cls ? '::' : ''}${l.fn}` : l.fn,
                    owner, kind, code: code.trim().replace(/\s+/g, ' '), reach: l.fn, loop });
            }
        });
    }
    return { hits, why, unparsed: Object.entries(parsed).filter(([, p]) => !p.ok).map(([f]) => f) };
}

/// Walk `n` characters of `text` through a function's brace / loop structure.
function advance(cur, text, n) {
    for (let j = 0; j < n; ++j) {
        const c = text[j];
        if (c === '(') ++cur.paren;
        else if (c === ')') --cur.paren;
        if (c === '{' && cur.paren <= 0) {
            // The function's own opening brace is not a block of its body.
            if (!cur.started) { cur.started = true; cur.head = ''; continue; }
            cur.stack.push(LOOP_HEAD.test(cur.head) ? cur.head : null);
            cur.head = '';
        } else if (c === '}' && cur.paren <= 0) {
            cur.stack.pop();
            cur.head = '';
        } else if (c === ';' && cur.paren <= 0) {
            cur.head = '';
        } else {
            cur.head += c;
        }
    }
}

/// Is `head` a per-sample loop: does its condition (a for's middle clause, a while's condition) name the block?
function sampleLoop(head) {
    const h = head.trim();
    if (/^do\b/.test(h)) return false;  // a do-while's condition follows its body: not known here
    const open = h.indexOf('(');
    if (open < 0) return false;
    const clauses = h.slice(open + 1).split(';');
    return SAMPLE_WORD.test(clauses.length > 1 ? clauses[1] : clauses[0]);
}

/// Is `index` ("[s]") the counter a per-sample loop among `loops` declares (for (size_t s = 0; s < numSamples; ++s))?
function sampleIndexed(index, loops) {
    const v = index.slice(1, -1).trim();
    if (!/^[A-Za-z_]\w*$/.test(v)) return false;
    const decl = new RegExp(`^\\s*for\\s*\\([^;]*\\b${v}\\s*[={]`);
    return loops.some((h) => sampleLoop(h) && decl.test(h));
}

/// The loops open at the current position: `open` (braced loop blocks) and `all` (plus a pending loop head: a for /
/// while header being read, or a single-statement loop body).
function loopsAt(cur) {
    const open = cur.stack.filter((h) => h !== null);
    return { open, all: LOOP_HEAD.test(cur.head) ? [...open, cur.head] : open };
}

const keyOf = (h) => `${h.file} | ${h.owner} | ${h.fn}`;

/// Sites not in the baseline, and baseline entries no longer hit. Several lines of one site are one entry.
function compare(hits, baseline) {
    const sites = new Set(hits.map(keyOf));
    const listed = new Set(baseline);
    const unlisted = [...sites].filter((k) => !listed.has(k)).map((k) => hits.find((h) => keyOf(h) === k));
    const stale = [...listed].filter((k) => !sites.has(k));
    return { unlisted, stale };
}

function selfTest() {
    const F = 'dsp/include/krate/dsp/primitives/thing.h';
    const cls = (...body) => ({ [F]: ['class Thing {', 'public:', ...body, '};'].join('\n') });
    const keys = (files) => [...new Set(scan(files).hits.map(keyOf))].sort();
    const cases = [
        ['a float x_ += step in process() is flagged',
            cls('    float process(float in) noexcept { x_ += step_; return x_ + in; }', '    float x_ = 0.0f;', '    float step_ = 0.0f;'),
            [`${F} | Thing::x_ | process`]],
        ['the same in double is clean',
            cls('    float process(float in) noexcept { x_ += step_; return static_cast<float>(x_) + in; }', '    double x_ = 0.0;', '    double step_ = 0.0;'),
            []],
        ['a float with a reasoned float-state-ok marker is clean',
            cls('    float process(float in) noexcept {', '        // float-state-ok: SIMD lane, error bounded by the 1e-3 reset every block',
                '        x_ += step_;', '        return x_ + in;', '    }', '    float x_ = 0.0f;', '    float step_ = 0.0f;'),
            []],
        ['a bare float-state-ok marker is flagged',
            cls('    float process(float in) noexcept {', '        x_ += step_;  // float-state-ok:', '        return x_ + in;', '    }',
                '    float x_ = 0.0f;', '    float step_ = 0.0f;'),
            [`${F} | Thing::x_ | process`]],
        ['a float buffer write buf_[i] = ... is clean (not recursive)',
            cls('    void process(const float* in, int n) noexcept {', '        for (int i = 0; i < n; ++i) {', '            buf_[i] = in[i] * gain_;', '        }', '    }',
                '    float buf_[64] = {};', '    float gain_ = 1.0f;'),
            []],
        ['a one-pole x_ = c * x_ + ... and x_ = t + c * (x_ - t) are flagged',
            cls('    float processSample(float in) noexcept {', '        y_ = a_ * y_ + b_ * in;', '        current_ = target_ + coeff_ * (current_ - target_);',
                '        return y_ + current_;', '    }', '    float y_ = 0.0f, a_ = 0.5f, b_ = 0.5f;', '    float current_ = 0.0f;', '    float target_ = 0.0f;', '    float coeff_ = 0.0f;'),
            [`${F} | Thing::current_ | processSample`, `${F} | Thing::y_ | processSample`]],
        ['the value carried through a local (const float d = cur - tgt; cur = tgt + d * c) in a lane struct is flagged',
            { [F]: ['struct Lanes {', '    alignas(32) std::array<float, kMaxPartials> smoothCur{};', '    std::array<float, kMaxPartials> smoothTgt{};', '};',
                'class Thing {', 'public:', '    void advanceLanes(Lanes& bank, float coeffN) noexcept {', '        for (int i = 0; i < kMaxPartials; ++i) {',
                '            const float diff0 = bank.smoothCur[i] - bank.smoothTgt[i];', '            bank.smoothCur[i] = bank.smoothTgt[i] + diff0 * coeffN;',
                '            bank.smoothCur[i] = detail::flushDenormal(bank.smoothCur[i]);', '        }', '    }', '};'].join('\n') },
            [`${F} | Lanes::smoothCur | advanceLanes`]],
        ['a recursive float update only in prepare() / reset() is clean (not per sample)',
            cls('    void prepare(double sr) noexcept { x_ *= 0.5f; }', '    void reset() noexcept { x_ = x_ * 0.0f; }',
                '    float process(float in) noexcept { return x_ * in; }', '    float x_ = 0.0f;'),
            []],
        ['a helper reached from process() is flagged; an unreached one is clean',
            cls('    float process(float in) noexcept { advancePhase(); return phase_ * in; }', '    void advancePhase() noexcept { phase_ += inc_; }',
                '    void offline() noexcept { other_ += inc_; }', '    float phase_ = 0.0f, inc_ = 0.0f, other_ = 0.0f;'),
            [`${F} | Thing::phase_ | advancePhase`]],
        ['a float local carried across a per-sample loop is flagged; one declared inside the loop is clean',
            cls('    void process(float* out, int numSamples) noexcept {', '        float phase = phase_;', '        for (int i = 0; i < numSamples; ++i) {',
                '            float t = 0.0f;', '            t += 1.0f;', '            phase += inc_;', '            out[i] = phase + t;', '        }', '        phase_ = phase;', '    }',
                '    double phase_ = 0.0;', '    double inc_ = 0.0;'),
            [`${F} | local phase | Thing::process`]],
        ['a per-partial sum inside one sample is clean (the loop is not over samples)',
            cls('    float processSample() noexcept {', '        float sum = 0.0f;', '        for (int k = 0; k < numPartials_; ++k) {', '            sum += amp_[k];', '        }',
                '        return sum;', '    }', '    float amp_[8] = {};', '    int numPartials_ = 0;'),
            []],
        ['a nested state struct updated through an object (s.z1 = a * s.z1 + ...) is flagged',
            { [F]: ['struct State {', '    float z1 = 0.0f;', '};', 'class Thing {', 'public:', '    float process(float in) noexcept {',
                '        for (auto& s : states_) s.z1 = a_ * s.z1 + in;', '        return states_[0].z1;', '    }', '    State states_[2];', '    float a_ = 0.5f;', '};'].join('\n') },
            [`${F} | State::z1 | process`]],
        ['keeping or wrapping the old value (clamp, sanitize, ok ? v : x_) is not an accumulation',
            cls('    float process(float v) noexcept {', '        a_ = std::clamp(a_, 0.0f, 1.0f);', '        b_ = sanitize(v, 0.0f, 1.0f, b_);',
                '        c_ = isFinite(v) ? std::clamp(v, 0.0f, 1.0f) : c_;', '        return a_ + b_ + c_;', '    }', '    float a_ = 0.0f, b_ = 0.0f, c_ = 0.0f;'),
            []],
        ['a bus indexed by its sample loop counter is a buffer; a per-partial state array is state',
            cls('    void process(const float* in, int numSamples) noexcept {', '        for (int s = 0; s < numSamples; ++s) {', '            bus_[s] += in[s];',
                '            for (int k = 0; k < numPartials_; ++k) amp_[k] += coeff_ * (target_[k] - amp_[k]);', '        }', '    }',
                '    float bus_[64] = {};', '    std::array<float, 8> amp_{};', '    float target_[8] = {};', '    float coeff_ = 0.0f;', '    int numPartials_ = 0;'),
            [`${F} | Thing::amp_ | process`]],
        ['an array sized by the block is a buffer, whatever bounds its loop',
            cls('    void renderOneChunk(const float* in, std::size_t n) noexcept {', '        for (std::size_t s = 0; s < n; ++s) carry_[s] += in[s];', '    }',
                '    std::array<float, kControlChunkSamples> carry_{};'),
            []],
        ['a parameter setter reached from process() is per event, not per sample',
            cls('    float process(float in) noexcept { setSpread(in); return spread_; }', '    void setSpread(float s) noexcept { spread_ = s; if (spread_ < 0.0f) spread_ += 360.0f; }',
                '    float spread_ = 0.0f;'),
            []],
    ];
    let failed = 0;
    for (const [name, files, want] of cases) {
        const got = keys(files);
        if (JSON.stringify(got) !== JSON.stringify(want)) {
            ++failed;
            console.error(`self-test FAILED: ${name}: got ${JSON.stringify(got)}, want ${JSON.stringify(want)}`);
        }
    }
    const h = (owner) => ({ file: 'f', owner, fn: 'process', line: 1 });
    const ratchet = [
        ['a listed hit passes', [h('A::x_')], ['f | A::x_ | process'], 0, 0],
        ['an unlisted hit fails', [h('A::x_')], [], 1, 0],
        ['a stale baseline entry fails', [], ['f | A::x_ | process'], 0, 1],
        ['two lines of one site need one entry', [h('A::x_'), h('A::x_')], ['f | A::x_ | process'], 0, 0],
    ];
    for (const [name, hits, baseline, unlisted, stale] of ratchet) {
        const r = compare(hits, baseline);
        if (r.unlisted.length !== unlisted || r.stale.length !== stale) {
            ++failed;
            console.error(`self-test FAILED: ${name}: ${r.unlisted.length} unlisted / ${r.stale.length} stale`);
        }
    }
    const total = cases.length + ratchet.length;
    if (failed) { console.error(`lint-float-recursive-state --self-test: ${failed} of ${total} case(s) failed`); return 1; }
    console.log(`lint-float-recursive-state --self-test: OK - ${total} cases`);
    return 0;
}

/// Why a function is reached per sample: its call chain down to a per-sample root.
function chainOf(why, fn) {
    const chain = [];
    for (let k = fn, guard = 0; k && guard < 20; ++guard) {
        const from = why.get(k);
        chain.push(from ? `${k} <- ${from.from} (${from.at})` : `${k} (per-sample root)`);
        k = from && from.from;
    }
    return chain.join(' ; ');
}

function main() {
    const argv = process.argv.slice(2);
    if (argv.includes('--self-test')) return selfTest();
    const r = argv.indexOf('--root');
    const root = r >= 0 ? path.resolve(argv[r + 1]) : ROOT;
    const { hits, why, unparsed } = scan(repoFiles(root));
    const sites = new Map();
    for (const h of hits) {
        if (!sites.has(keyOf(h))) sites.set(keyOf(h), []);
        sites.get(keyOf(h)).push(h);
    }
    if (argv.includes('--report')) {
        for (const [k, hs] of [...sites].sort()) {
            console.log(`${k}\n    lines: ${hs.map((h) => `${h.line}: ${h.code.slice(0, 100)}`).join('\n           ')}` +
                `\n    per sample: ${chainOf(why, hs[0].reach)}${hs[0].loop ? `\n    carried across: ${hs[0].loop.slice(0, 100)}` : ''}`);
        }
        console.log(`${sites.size} site(s), ${hits.length} line(s); ${why.size} function names reached per sample; ` +
            `${unparsed.length} file(s) not parsed (braces do not balance): ${unparsed.join(', ')}`);
        return 0;
    }
    if (argv.includes('--print-baseline')) {
        console.log(JSON.stringify([...sites.keys()].sort(), null, 2));
        return 0;
    }
    let baseline = [];
    try { baseline = JSON.parse(fs.readFileSync(BASELINE, 'utf8')); } catch { baseline = []; }
    const { unlisted, stale } = compare(hits, baseline);
    for (const x of unlisted) {
        console.error(`${x.file}:${x.line}: float recursive state ${x.owner} updated in per-sample function ${x.fn}: ${x.code.slice(0, 120)}`);
    }
    for (const k of stale) console.error(`stale baseline entry (no longer hit; delete it): ${k}`);
    if (unlisted.length || stale.length) {
        console.error(`lint-float-recursive-state: ${unlisted.length} unlisted site(s), ${stale.length} stale baseline entr(y/ies). ` +
            'Make the state double (dsp/CLAUDE.md), or mark a line that is fine with "float-state-ok: <reason>".');
        return 1;
    }
    console.log(`lint-float-recursive-state: OK - ${sites.size} site(s), all in the baseline`);
    return 0;
}

module.exports = { scan, compare };

if (require.main === module) {
    try { process.exit(main()); } catch (e) { console.error(`lint-float-recursive-state: internal error: ${e.stack}`); process.exit(2); }
}
