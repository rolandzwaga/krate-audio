#!/usr/bin/env node
// splice-block.js - apply an XSLT result to ONE element of a .uidesc without reformatting the rest of the file.
//
// An XSLT pass serializes every tag on one line, so running a stylesheet over a whole editor.uidesc rewrites hundreds
// of unrelated multi-line tags. This copies the changed element (found by the opening-tag prefix `start`) from the
// XSLT output into the original file, keeping every other byte and the original line endings. The caller then checks
// that the result serializes to exactly the XSLT output (see specs/ui-zoom/plan.md, section 5 step P.3).
//
// Usage: node specs/ui-zoom/xslt/splice-block.js <original> <xslt-output> <out> '<opening-tag prefix>'
const fs = require('fs');

const [original, transformed, out, start] = process.argv.slice(2);
if (!start) {
  console.error('usage: splice-block.js <original> <xslt-output> <out> <opening-tag prefix>');
  process.exit(2);
}

/// [begin, end) of the element whose opening tag starts with `start`, matched against nested <view> / </view>.
function block(text) {
  const begin = text.indexOf(start);
  if (begin < 0 || text.indexOf(start, begin + 1) >= 0) throw new Error(`"${start}" not found exactly once`);
  const tag = /<view\b[^>]*?(\/?)>|<\/view>/g;
  tag.lastIndex = begin;
  let depth = 0;
  for (let m = tag.exec(text); m; m = tag.exec(text)) {
    if (m[0] === '</view>') depth--;
    else if (m[1] !== '/') depth++;
    if (depth === 0) return { begin, end: m.index + m[0].length };
  }
  throw new Error(`end of "${start}" not found`);
}

const orig = fs.readFileSync(original, 'utf8');
const xslt = fs.readFileSync(transformed, 'utf8').replace(/\r\n/g, '\n');
const eol = orig.includes('\r\n') ? '\r\n' : '\n';
const o = block(orig);
const x = block(xslt);
const replacement = xslt.slice(x.begin, x.end).replace(/\n/g, eol);
fs.writeFileSync(out, orig.slice(0, o.begin) + replacement + orig.slice(o.end));
console.log(`spliced: ${o.end - o.begin} -> ${replacement.length} bytes`);
