// Tests for lane-w11-window.mjs (specs/krate-demo-phase11 tasks.md T045; plan §10 row W11; SC-028).
// Run: node --test specs/krate-demo-phase11/evidence/lane-w11-window.test.mjs
// Nothing here starts the spike, FFmpeg or a window.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

import { captureCommand, FRAMES, judgeLane, judgementMarkdown, runEnv, windowFailure, ZOOMS } from './lane-w11-window.mjs';

const HASH = 'a'.repeat(64);
const PERFORM = 'perform_presentation_action';
const RESET = 'reset_presentation_state';

// Where each element that the lane uses sits (spec FR-011 to FR-015); null: under no tab, always shown.
const TAB_OF = {
  'page.main': null,
  'page.advanced': null,
  'page.sections': 'page.advanced',
  'page.modulation': 'page.advanced',
  'page.settings': 'page.advanced',
  'header.preset_browser': null,
  'section.the_mass': 'page.main',
  'the_mass.core_depth': 'page.main',
  'the_mass.core_depth.tooltip': 'page.main',
  'the_mass.harmonic_display': 'page.main',
  'the_anchor.anchor_waveform': 'page.main',
  'section.core_spectrum': 'page.sections',
  'shape_character.character_type': 'page.sections',
  'settings.zoom.tooltip': 'page.settings',
};
const NESTED = ['page.sections', 'page.modulation', 'page.settings'];

const newEditor = () => ({ page: 'page.main', tab: 'page.sections', popup: null, tooltip: null, highlights: [] });
const isShown = (editor, tab) => tab === null || tab === editor.page
  || (NESTED.includes(tab) && editor.page === 'page.advanced' && editor.tab === tab);

// Applies one step to the model; throws when the plugin would refuse it, or when it would change nothing.
function apply(editor, { operation, request }) {
  if (operation === RESET) {
    assert.ok(editor.popup && editor.tooltip && editor.highlights.length > 0 && editor.page !== 'page.main',
      'the reset has something of every kind to undo');
    Object.assign(editor, newEditor());
    return;
  }
  assert.equal(operation, PERFORM);
  const { elementId, action } = request;
  assert.ok(Object.hasOwn(TAB_OF, elementId), `${elementId} is an element the test knows`);
  if (action === 'select') {
    // A nested tab is selected only while its strip is on screen.
    if (NESTED.includes(elementId)) {
      assert.equal(editor.page, 'page.advanced', `${elementId} is selected on ADVANCED`);
      editor.tab = elementId;
    } else {
      editor.page = elementId;
    }
    assert.deepEqual([editor.popup, editor.tooltip, editor.highlights], [null, null, []], 'a tab change finds nothing to clean up');
    return;
  }
  assert.ok(isShown(editor, TAB_OF[elementId]), `${elementId} is visible when ${action} comes`);
  if (action === 'open') {
    assert.equal(editor.popup, null, `no popup is open when ${elementId} opens`);
    editor.popup = elementId;
  } else if (action === 'close') {
    assert.equal(editor.popup, elementId);
    editor.popup = null;
  } else if (action === 'show_tooltip') {
    assert.equal(editor.tooltip, null);
    editor.tooltip = elementId;
  } else if (action === 'hide_tooltip') {
    assert.equal(editor.tooltip, elementId);
    editor.tooltip = null;
  } else if (action === 'highlight') {
    editor.highlights.push(elementId);
  } else if (action === 'clear_highlight') {
    assert.ok(editor.highlights.includes(elementId));
    editor.highlights = editor.highlights.filter((id) => id !== elementId);
  } else {
    assert.fail(`unexpected action ${action}`);
  }
}

// What the editor shows at each capture, by frame.
function shownPerFrame() {
  const editor = newEditor();
  const shown = {};
  for (const frame of FRAMES) {
    for (const step of frame.steps) apply(editor, step);
    shown[frame.slug] = structuredClone(editor);
    for (const step of frame.cleanup) apply(editor, step);
  }
  return shown;
}

test("the frames are exactly SC-028's 14, each showing its subject and nothing else", () => {
  const main = newEditor();
  const on = (tab) => ({ ...main, page: 'page.advanced', tab });
  assert.deepEqual(shownPerFrame(), {
    'page-main': main,
    'page-sections': on('page.sections'),
    'page-modulation': on('page.modulation'),
    'page-settings': on('page.settings'),
    'menu-anchor-waveform': { ...main, popup: 'the_anchor.anchor_waveform' },
    'menu-character-type': { ...on('page.sections'), popup: 'shape_character.character_type' },
    'preset-browser': { ...main, popup: 'header.preset_browser' },
    'tooltip-core-depth': { ...main, tooltip: 'the_mass.core_depth.tooltip' },
    'highlight-core-depth': { ...main, highlights: ['the_mass.core_depth'] },
    'highlight-core-spectrum': { ...on('page.sections'), highlights: ['section.core_spectrum'] },
    'highlight-page-modulation': { ...on('page.modulation'), highlights: ['page.modulation'] },
    'highlight-harmonic-display': { ...main, highlights: ['the_mass.harmonic_display'] },
    'highlight-behind-preset-browser': { ...main, popup: 'header.preset_browser', highlights: ['section.the_mass'] },
    'default-after-reset': main,
  });
  assert.equal(FRAMES.length, 14);
  assert.equal(new Set(FRAMES.map((f) => f.slug)).size, 14);
});

test('the reset is the last frame', () => {
  const last = FRAMES.at(-1);
  assert.equal(last.slug, 'default-after-reset');
  assert.equal(last.steps.at(-1).operation, RESET);
});

// ---- the verdict ----------------------------------------------------------------------------------------------------

function goodRun(zoom) {
  const client = { w: 9.6 * zoom, h: 6 * zoom };
  return {
    zoom, client, error: null, seed: { equal: true }, profileRemoved: true,
    frames: FRAMES.map((f) => ({ slug: f.slug, file: `zoom-${zoom}/${f.slug}.png`, sha256: HASH, width: client.w, height: client.h })),
  };
}
const goodRuns = () => ZOOMS.map(goodRun);

function assertFails(runs, pattern) {
  const verdict = judgeLane(runs);
  assert.equal(verdict.passed, false);
  assert.equal(verdict.failures.length, 1, verdict.failures.join('; '));
  assert.match(verdict.failures[0], pattern);
}

test('two runs of 14 frames pass', () => {
  assert.deepEqual(ZOOMS, [100, 150]);
  assert.deepEqual(judgeLane(goodRuns()), { passed: true, failures: [] });
});

test('one missing frame fails and is named', () => {
  for (const { slug } of FRAMES) {
    const runs = goodRuns();
    runs[1].frames = runs[1].frames.filter((f) => f.slug !== slug);
    assertFails(runs, new RegExp(`zoom 150: .*missing.* ${slug}$`));
  }
});

test('a frame without a hash, or of another size than the client area, fails', () => {
  const unhashed = goodRuns();
  unhashed[0].frames[3].sha256 = null;
  assertFails(unhashed, new RegExp(`zoom 100: .*${FRAMES[3].slug}`));
  const small = goodRuns();
  small[0].frames[2].width = 958;
  assertFails(small, new RegExp(`zoom 100: ${FRAMES[2].slug} is 958 x 600`));
});

test('a window size that does not match the seeded zoom fails', () => {
  assert.equal(windowFailure(100, { w: 960, h: 600 }), null);
  assert.equal(windowFailure(150, { w: 1440, h: 900 }), null);
  assert.match(windowFailure(150, { w: 960, h: 600 }), /960 x 600.*1440 x 900/);
  assert.match(windowFailure(100, null), /not measured/);

  const runs = goodRuns();
  runs[1] = { ...goodRun(100), zoom: 150 };
  assertFails(runs, /zoom 150: .*960 x 600.*1440 x 900/);
});

test('an unequal or missing seed fails', () => {
  for (const seed of [{ equal: false }, null, undefined]) {
    const runs = goodRuns();
    runs[0].seed = seed;
    assertFails(runs, /zoom 100: .*seed/);
  }
});

test('a missing run, an error and a profile left behind fail', () => {
  assertFails(goodRuns().slice(0, 1), /zoom 150: did not run/);
  assert.equal(judgeLane([]).passed, false);
  const broken = goodRuns();
  broken[0].error = 'the spike did not start';
  assertFails(broken, /zoom 100: the spike did not start/);
  const left = goodRuns();
  left[1].profileRemoved = false;
  assertFails(left, /zoom 150: .*profile/);
});

// ---- judgement.md, capture, environment ------------------------------------------------------------------------------

test('judgement.md has one open "yes / no" line per frame', () => {
  const text = judgementMarkdown(goodRuns());
  const open = text.split('\n').filter((l) => l.includes('| yes / no |'));
  assert.equal(open.length, 28);
  for (const zoom of ZOOMS) {
    for (const { slug } of FRAMES) {
      assert.equal(open.filter((l) => l.includes(`zoom-${zoom}/${slug}.png`)).length, 1, `${zoom} ${slug}`);
    }
  }
});

test('judgement.md keeps the line of a frame that was not captured', () => {
  const runs = goodRuns();
  runs[0].frames = [];
  const lines = judgementMarkdown(runs).split('\n').filter((l) => l.includes('| yes / no |'));
  assert.equal(lines.length, 28);
  assert.equal(lines.filter((l) => l.includes('(not captured)')).length, 14);
});

test('a capture is always cropped to the client area and writes one PNG', () => {
  const args = captureCommand('T', 'F:/x/a.png', { x: 8, y: 31, w: 960, h: 600 });
  assert.ok(args.some((a) => a.startsWith('ddagrab=') && a.endsWith(':video_size=960x600:offset_x=8:offset_y=31')));
  assert.ok(!args.includes('-c:v'));
  assert.equal(args.at(-1), 'F:/x/a.png');
  for (const region of [null, undefined]) assert.throws(() => captureCommand('T', 'F:/x/a.png', region), /whole monitor/);
});

test('runEnv replaces USERPROFILE under every spelling and leaves the source as it is', () => {
  const base = { Path: 'p', UserProfile: 'C:/Users/real', TEMP: 't' };
  assert.deepEqual(runEnv(base, 'F:/new'), { Path: 'p', TEMP: 't', USERPROFILE: 'F:/new' });
  assert.equal(base.UserProfile, 'C:/Users/real');
});

test('the lane script refuses an argument: usage, exit 2, nothing started', () => {
  const script = fileURLToPath(new URL('./lane-w11-window.mjs', import.meta.url));
  const run = spawnSync(process.execPath, [script, '--unexpected'], { encoding: 'utf8', cwd: path.dirname(script) });
  assert.equal(run.status, 2);
  assert.equal(run.stdout, '');
  assert.match(run.stderr, /usage: .*lane-w11-window\.mjs/);
});
