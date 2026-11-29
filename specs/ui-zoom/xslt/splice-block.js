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
//
// Usage: node specs/ui-zoom/xslt/splice-block.js <original> <xslt-output> <out> '<first prefix>' ['<last prefix>']
const fs = require('fs');

const [original, transformed, out, first, last] = process.argv.slice(2);
if (!first) {
  console.error('usage: splice-block.js <original> <xslt-output> <out> <first prefix> [<last prefix>]');
  process.exit(2);
}

function findOnce(text, prefix) {
  const at = text.indexOf(prefix);
  if (at < 0 || text.indexOf(prefix, at + 1) >= 0) throw new Error(`"${prefix}" not found exactly once`);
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
  const begin = findOnce(text, first);
  const lastBegin = !last || (lastMayBeMissing && !text.includes(last)) ? begin : findOnce(text, last);
  if (lastBegin < begin) throw new Error('the last element comes before the first');
  return { begin, end: elementEnd(text, lastBegin) };
}

const orig = fs.readFileSync(original, 'utf8');
const xslt = fs.readFileSync(transformed, 'utf8').replace(/\r\n/g, '\n');
const eol = orig.includes('\r\n') ? '\r\n' : '\n';
const o = block(orig, true);
const x = block(xslt, false);
const replacement = xslt.slice(x.begin, x.end).replace(/\n/g, eol);
fs.writeFileSync(out, orig.slice(0, o.begin) + replacement + orig.slice(o.end));
console.log(`spliced: ${o.end - o.begin} -> ${replacement.length} bytes`);
