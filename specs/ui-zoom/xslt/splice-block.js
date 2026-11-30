#!/usr/bin/env node
// splice-block.js - apply an XSLT result to ONE element, or to one run of sibling elements, of a .uidesc without
// reformatting the rest of the file.
//
// An XSLT pass serializes every tag on one line, so running a stylesheet over a whole editor.uidesc rewrites hundreds
// of unrelated multi-line tags. This copies the changed part from the XSLT output into the original file, keeping
// every other byte and the original line endings:
//   - one element: the element whose opening tag starts with <first prefix>;
//   - a run: from the element starting with <first prefix> to the end of the element starting with <last prefix>
//     (for a header made of loose root children, as in Seraphis);
//   - an insertion: when <last prefix> names an element the XSLT added, the original has none, so the original's
//     part is just the first element and the run from the XSLT output replaces it (Ruinae: Save, then the zoom).
// The caller then checks that the result serializes to exactly the XSLT output (specs/ui-zoom/plan.md step P.1).
// `--from=<prefix>` starts every search at the (unique) tag starting with <prefix>, for an element that repeats
// verbatim in several templates (Membrum's ModeToggleButton); the elements are then the first ones after it.
// `--out-first=<prefix>` / `--out-last=<prefix>` find the run in the XSLT output by other prefixes, for a run whose
// first or last element the stylesheet moved, so its opening tag no longer starts the same way (Gradus's footer).
//
// Usage: node specs/ui-zoom/xslt/splice-block.js [--from=<anchor prefix>] [--out-first=<prefix>] [--out-last=<prefix>]
//          <original> <xslt-output> <out> '<first prefix>' ['<last prefix>']
const fs = require('fs');

const args = process.argv.slice(2);
const option = (name) => {
  const arg = args.find((a) => a.startsWith(`--${name}=`));
  return arg ? arg.slice(name.length + 3) : null;
};
const anchor = option('from');
const outFirst = option('out-first');
const outLast = option('out-last');
const [original, transformed, out, origFirst, origLast] = args.filter((a) => !a.startsWith('--'));
let first = origFirst;
let last = origLast;
if (!first) {
  console.error(
    'usage: splice-block.js [--from=<anchor prefix>] <original> <xslt-output> <out> <first prefix> [<last prefix>]');
  process.exit(2);
}

/// Where the searches start: 0, or the anchor tag, which must occur exactly once.
function searchStart(text) {
  if (!anchor) return 0;
  const at = text.indexOf(anchor);
  if (at < 0 || text.indexOf(anchor, at + 1) >= 0) throw new Error(`anchor "${anchor}" not found exactly once`);
  return at;
}

/// The prefix's position: the only one in the file, or (with an anchor) the first one after the anchor.
function findOnce(text, prefix, start) {
  const at = text.indexOf(prefix, start);
  if (at < 0 || (!anchor && text.indexOf(prefix, at + 1) >= 0)) {
    throw new Error(`"${prefix}" not found exactly once`);
  }
  return at;
}

/// The end of the element whose opening tag starts at `begin`, matched against nested <view> / </view>.
function elementEnd(text, begin) {
  const tag = /<view\b[^>]*?(\/?)>|<\/view>/g;
  tag.lastIndex = begin;
  let depth = 0;
  for (let m = tag.exec(text); m; m = tag.exec(text)) {
    if (m[0] === '</view>') depth--;
    else if (m[1] !== '/') depth++;
    if (depth === 0) return m.index + m[0].length;
  }
  throw new Error('element end not found');
}

function block(text, lastMayBeMissing) {
  const start = searchStart(text);
  const begin = findOnce(text, first, start);
  // With an anchor, the last element belongs to this run only when it follows the first one directly: the
  // element after the first (whitespace and comments skipped) must be it.
  const next = /<view\b/g;
  next.lastIndex = elementEnd(text, begin);
  const following = next.exec(text);
  const lastHere = last && (anchor ? following !== null && text.startsWith(last, following.index) : text.includes(last));
  const lastBegin = !last || (lastMayBeMissing && !lastHere) ? begin : findOnce(text, last, begin);
  if (lastBegin < begin) throw new Error('the last element comes before the first');
  return { begin, end: elementEnd(text, lastBegin) };
}

const orig = fs.readFileSync(original, 'utf8');
const xslt = fs.readFileSync(transformed, 'utf8').replace(/\r\n/g, '\n');
const eol = orig.includes('\r\n') ? '\r\n' : '\n';
const o = block(orig, true);
first = outFirst ?? origFirst;
last = outLast ?? origLast;
const x = block(xslt, false);
const replacement = xslt.slice(x.begin, x.end).replace(/\n/g, eol);
fs.writeFileSync(out, orig.slice(0, o.begin) + replacement + orig.slice(o.end));
console.log(`spliced: ${o.end - o.begin} -> ${replacement.length} bytes`);
