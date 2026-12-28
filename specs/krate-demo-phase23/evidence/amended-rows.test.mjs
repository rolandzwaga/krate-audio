// The spec texts R1 to R12 and the earlier rules that Phase 23 changes (tasks.md T001; spec FR-066, FR-068, FR-069;
// plan 0.1). Rows are found by their number or their words, never by line.
// Run: node --test specs/krate-demo-phase23/evidence/amended-rows.test.mjs
import assert from 'node:assert/strict';
import fs from 'node:fs';
import test from 'node:test';

const REPOSITORY = new URL('../../../', import.meta.url);
const ROADMAP = 'specs/Krate-demo-roadmap.md';
const P10 = 'specs/krate-demo-phase10/spec.md';
const P15 = 'specs/krate-demo-phase15/spec.md';
const P22 = 'specs/krate-demo-phase22/spec.md';
const SPEC = 'specs/krate-demo-phase23/spec.md';
const START = 'specs/krate-demo-phase23/evidence/records/start.md';

const read = (file) => fs.readFileSync(new URL(file, REPOSITORY), 'utf8').replaceAll('\r\n', '\n');
const oneLine = (text) => text.replace(/\s+/g, ' ').trim();

/** The one block that `isStart` finds, up to the line for which `isEnd` holds, as one line of text. */
function blockOf(text, what, isStart, isEnd) {
  const lines = text.split('\n');
  const starts = lines.flatMap((line, index) => (isStart(line) ? [index] : []));
  assert.equal(starts.length, 1, `${what}: found ${starts.length} times`);
  const end = lines.findIndex((line, index) => index > starts[0] && isEnd(line));
  return oneLine(lines.slice(starts[0], end === -1 ? undefined : end).join('\n'));
}

/** A numbered row (`- **FR-055.** ...`, `- **FR-023** ...`) with everything that is indented below it. */
const numberedRow = (text, id) =>
  blockOf(text, id, (line) => new RegExp(`^- \\*\\*${id}\\b`).test(line), (line) => /^\S/.test(line));
/** The paragraph that begins with these words. */
const paragraph = (text, words) => blockOf(text, words, (line) => line.startsWith(words), (line) => line.trim() === '');
/** The table row that begins with these words. */
const tableRow = (text, words) => blockOf(text, words, (line) => line.startsWith(`| ${words}`), () => true);

/** What is missing in an amended row, or null. */
function amendmentProblem(row, requirement) {
  return row.includes(`Phase 23 ${requirement}`) ? null : `the row does not name "Phase 23 ${requirement}": ${row.slice(0, 80)}`;
}

const AMENDED = [
  [ROADMAP, 'Does NOT: add control highlights drawn by the compositor', paragraph, 'FR-069'],
  [ROADMAP, 'Animated control highlights by the compositor', tableRow, 'FR-069'],
  [P10, 'FR-055', numberedRow, 'FR-067'],
  [P15, 'FR-023', numberedRow, 'FR-033'],
  [P15, 'FR-029', numberedRow, 'FR-034'],
  [P15, 'FR-066', numberedRow, 'FR-041'],
  [P22, 'FR-058', numberedRow, 'FR-041'],
  [P22, 'FR-059', numberedRow, 'FR-034'],
  [P22, 'FR-064', numberedRow, 'FR-053'],
  [P22, 'SC-036', numberedRow, 'FR-053'],
];

test('each amended row names Phase 23', async (t) => {
  for (const [file, name, find, requirement] of AMENDED) {
    await t.test(`${file}: ${name}`, () => assert.equal(amendmentProblem(find(read(file), name), requirement), null));
  }
});

// [text, row, what the row says now, what it no longer says]
const SPEC_TEXTS = [
  ['R1', 'FR-040', ['A text of 60 characters always fits: two lines of at most 32 characters, and a longer word is cut.'],
    ['existing text error']],
  ['R3', 'FR-025', ['The closing slate comes at least the settle time after the last clearing.'], []],
  ['R4', 'FR-036', ['The assembly states the view in effect, whose edges may lie up to half a video pixel from the one of FR-034; '
    + 'the 2 px are measured against FR-034.'], []],
  ['R5', 'FR-045', ['For `waveform` the loudest moment is the largest absolute sample, for `spectrum` the highest column.'], []],
  ['R6', 'FR-044', ['The strip lies at its final place for the whole shot. While the picture changes size, it shows only its rows '
    + "that are at least 20 design pixels below the picture's lower edge: none in the first frames, then more, and all 140 when "
    + 'the picture has its reduced size. The same backwards at the end.'], []],
  ['R7', 'FR-005', ['The darkening is there only while at least one highlighted element of look A shows.'], []],
  ['R8', 'FR-039', ['for the length of the shot, except as FR-043 says,'], []],
  ['R8', 'FR-043', ['While the view moves, or the picture changes size for a strip (FR-044), no callout is drawn.'],
    ['While the view moves, no callout is drawn.']],
  ['R9', 'FR-044', ['On an upright canvas with at least 160 design pixels free below the subtitle band, the strip lies 20 design '
    + 'pixels below that band, the picture keeps its size, and all rows show for the whole shot. On every other canvas, the square '
    + 'one included, the picture gets smaller inside the place that it has without the strip.'],
  ['On an upright canvas with free space the picture keeps its size.']],
  ['R10', 'FR-048', ['Before is left and after is right on every canvas. Both lie in the picture\'s area, 32 design pixels apart. '
    + 'On an upright canvas that area is as wide as the canvas and as high as the picture is without the shot.'],
  ['before is above']],
  ['R11', 'FR-041', ['On an upright canvas box and line lie in that same area, between the two bands.'], []],
  ['R12', 'FR-055', ['The thumbnail of P22 FR-061 shows no shot and no template.'], []],
];

test('the spec has R1 to R12', async (t) => {
  const spec = read(SPEC);
  for (const [name, id, present, gone] of SPEC_TEXTS) {
    await t.test(`${name}: ${id}`, () => {
      const row = numberedRow(spec, id);
      for (const sentence of present) assert.ok(row.includes(sentence), `${id} lacks: ${sentence}`);
      for (const words of gone) assert.ok(!row.includes(words), `${id} still says: ${words}`);
    });
  }
  await t.test('R2: the contracts', () => {
    const contracts = paragraph(spec, 'The host protocol, the capture record and the run configuration do not change.');
    assert.equal(contracts, 'The host protocol, the capture record and the run configuration do not change. The execution log gets '
      + 'the optional member `measuring` (FR-030) and the reason `element_not_measured` (FR-028); it gets no place.');
    const expected = {
      'execution-log': ['`measuring`', '`element_not_measured`'],
      'run-record': ['`element_not_measured`', '`element-areas`'],
      'run-event': ['`element-areas`'],
    };
    for (const [schema, members] of Object.entries(expected)) {
      const row = tableRow(spec, `\`contracts/execution/${schema}.schema.json\``);
      for (const words of ['| 1, stays |', ...members]) assert.ok(row.includes(words), `${schema} lacks: ${words}`);
    }
  });
});

test('the case of FR-066: the code of Phase 22 was there at the phase base', () => {
  const start = read(START);
  assert.equal(start.match(/^## Phase base: [0-9a-f]{40}$/gm)?.length, 1);
  assert.equal(start.match(/^## Phase base/gm)?.length, 1);
  assert.match(start, /^\| `apps\/krate-demo\/src\/assembly\/layout\.ts` \| exists \|$/m);
  assert.match(start, /^\| `apps\/krate-demo\/publishing\/` \| exists \|$/m);
});

test('a planted row without the name is reported', () => {
  const planted = (end) => `- **FR-001.** Another row. Changed by Phase 23 FR-067.\n- **FR-055.** A rule.\n  - One case.\n\n  ${end}\n- **FR-056** x\n`;
  assert.match(amendmentProblem(numberedRow(planted('The end.'), 'FR-055'), 'FR-067') ?? '', /does not name "Phase 23 FR-067"/);
  assert.match(amendmentProblem(numberedRow(planted('Changed by Phase 23 FR-041.'), 'FR-055'), 'FR-067') ?? '', /does not name/);
  assert.equal(amendmentProblem(numberedRow(planted('Changed by Phase 23 FR-067: new.'), 'FR-055'), 'FR-067'), null);
  assert.throws(() => numberedRow(planted('The end.'), 'FR-099'), /FR-099: found 0 times/);
});
