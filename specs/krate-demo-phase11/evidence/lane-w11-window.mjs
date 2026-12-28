// lane-w11-window.mjs -- lane W11: Profundum's Presentation API in a real window, at zoom 100 % and 150 %
// (specs/krate-demo-phase11 tasks.md T045; plan §10 row W11 and "W11's profile"; SC-028). Run by the main loop only, alone,
// on the user's unlocked desktop with notifications off and nobody at the mouse, after lane B11 passed for HEAD; never by
// an agent. Builds nothing, installs nothing, reads no stdin, asks nothing, sends no input event.
//
// CLI: node specs/krate-demo-phase11/evidence/lane-w11-window.mjs        (no arguments)
//
// Preconditions, before anything is launched or written: Windows; busyMachine() null; FFmpeg with ddagrab; an unlocked
// desktop (the read-only query of lane C10); requireLaneB11ForHead(), whose spike and bundle binary this lane uses.
//
// Then one run per zoom step, each with a spike and a profile of its own:
//   - APPDATA: launchSpike's new, marked directory, seeded with update_state.json (last check now, so no update check
//     starts) and ui_state.json ({"zoom_percent":N}); USERPROFILE: a new directory under WORK_ROOT, so the preset browser
//     neither reads nor creates the user's preset folder;
//   - load, presentation_supported, editor_open {topmost}, then the window's size, which proves the seeded zoom;
//   - the 14 frames of FRAMES in order. Every operation must reach its `action_completed` event; then one ddagrab PNG,
//     cropped to the client area. The whole monitor is never captured. The first failure ends the run;
//   - the spike's own `stop`; the driver's kill only when it does not answer or does not exit. The stop reply lists the
//     profile, which must still hold both seeds byte for byte (seedEvidence).
//
// Record: records/lane-w11/ (replaced by each run that passes the preconditions): result.json, zoom-<N>/<slug>.png with
// the spike's log beside them, and judgement.md, where the main loop answers "yes / no" for each frame. SC-028 holds only
// when this lane passed and every answer is yes.
//
// Exit codes: 0 passed; 1 a check failed (the last line names it); 2 usage or a failed precondition (nothing launched,
// nothing written).

import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { performance } from 'node:perf_hooks';
import { setTimeout as delay } from 'node:timers/promises';

import { captureArgs } from '../../../apps/krate-demo/probes/capture/ffmpeg-probe.mjs';
import { measureWindow, regionOnMonitor } from '../../../apps/krate-demo/probes/capture/window-rect.mjs';
import { checkRemoved, seedEvidence } from '../../../apps/krate-demo/probes/driver/launch-env.mjs';
import { launchSpike } from '../../../apps/krate-demo/probes/driver/probe-driver.mjs';
import {
  busyMachine, phaseBase, PHASE_TREE, RECORDS_DIR, REPO_ROOT, requireLaneB11ForHead, requireTool, sha256File, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase11/evidence/lane-w11-window.mjs';
const PLUGIN = 'Profundum';
const BUNDLE = `${PHASE_TREE}/VST3/Release/${PLUGIN}.vst3`; // the build tree, never a system folder
const OUT = `${RECORDS_DIR}/lane-w11`;
const WORK_ROOT = 'F:/tmp/krate-demo-phase11';

const DESIGN = Object.freeze({ w: 960, h: 600 }); // plugins/profundum/resources/editor.uidesc, template "editor"
export const ZOOMS = Object.freeze([100, 150]);

const SETTLE_MS = 300;       // after `completed`, before the capture: the window is painted
const CAPTURE_FRAMES = 6;    // the PNG holds the 6th frame, 100 ms in at 60 fps
const EVENT_POLL_MS = 25;
// Hang guards, not timing bars.
const TERMINAL_GUARD_MS = 5000;
const STOP_GUARD_MS = 15_000;
const EXIT_GUARD_MS = 10_000;
const CAPTURE_GUARD_MS = 20_000;

const abs = (p) => path.resolve(REPO_ROOT, p);

// ---- the frames (SC-028) --------------------------------------------------------------------------------------------

const act = (action, elementId) => ({ operation: 'perform_presentation_action', request: { elementId, action } });
const RESET = { operation: 'reset_presentation_state', request: {} };
const OWN_LOOK = "in the editor's own colours (panel, text, accent) and font";

/**
 * In the order of the run. `steps` lead to the frame; `cleanup` follows its capture, so that each frame starts from its
 * page with nothing else shown. `shows` is what the main loop must see to answer yes.
 */
export const FRAMES = Object.freeze([
  { slug: 'page-main', shows: 'the MAIN page', steps: [act('select', 'page.main')], cleanup: [] },
  {
    slug: 'menu-anchor-waveform', shows: `the Anchor Waveform menu, open and fully drawn, ${OWN_LOOK}`,
    steps: [act('open', 'the_anchor.anchor_waveform')], cleanup: [act('close', 'the_anchor.anchor_waveform')],
  },
  {
    slug: 'preset-browser', shows: 'the preset browser, open, with no preset of the user',
    steps: [act('open', 'header.preset_browser')], cleanup: [act('close', 'header.preset_browser')],
  },
  {
    slug: 'tooltip-core-depth', shows: `the tooltip of the Depth knob beside it, not covering it, ${OWN_LOOK}`,
    steps: [act('show_tooltip', 'the_mass.core_depth.tooltip')], cleanup: [act('hide_tooltip', 'the_mass.core_depth.tooltip')],
  },
  {
    slug: 'highlight-core-depth', shows: 'a bright cyan outline around the Depth knob',
    steps: [act('highlight', 'the_mass.core_depth')], cleanup: [act('clear_highlight', 'the_mass.core_depth')],
  },
  {
    slug: 'highlight-harmonic-display', shows: 'a bright cyan outline around the harmonic display of THE MASS',
    steps: [act('highlight', 'the_mass.harmonic_display')], cleanup: [act('clear_highlight', 'the_mass.harmonic_display')],
  },
  {
    // The section reaches into the margin around the browser's panel, so the frame shows both that the outline exists and
    // that it lies behind.
    slug: 'highlight-behind-preset-browser',
    shows: "the preset browser over the outline of THE MASS: dimmed in the margin, hidden behind the browser's panel",
    steps: [act('highlight', 'section.the_mass'), act('open', 'header.preset_browser')],
    cleanup: [act('close', 'header.preset_browser'), act('clear_highlight', 'section.the_mass')],
  },
  {
    slug: 'page-sections', shows: 'the ADVANCED page with the SECTIONS tab',
    steps: [act('select', 'page.advanced'), act('select', 'page.sections')], cleanup: [],
  },
  {
    slug: 'menu-character-type', shows: `the Character Type menu, open and fully drawn, ${OWN_LOOK}`,
    steps: [act('open', 'shape_character.character_type')], cleanup: [act('close', 'shape_character.character_type')],
  },
  {
    slug: 'highlight-core-spectrum', shows: 'a bright cyan outline around the CORE SPECTRUM section',
    steps: [act('highlight', 'section.core_spectrum')], cleanup: [act('clear_highlight', 'section.core_spectrum')],
  },
  {
    slug: 'page-modulation', shows: 'the ADVANCED page with the MODULATION tab',
    steps: [act('select', 'page.modulation')], cleanup: [],
  },
  {
    slug: 'highlight-page-modulation', shows: 'a bright cyan outline around the MODULATION segment of the tab strip only',
    steps: [act('highlight', 'page.modulation')], cleanup: [act('clear_highlight', 'page.modulation')],
  },
  {
    slug: 'page-settings', shows: 'the ADVANCED page with the SETTINGS tab',
    steps: [act('select', 'page.settings')], cleanup: [],
  },
  {
    // One thing of every kind is left for the reset to undo.
    slug: 'default-after-reset', shows: 'the MAIN page as in page-main: no popup, no tooltip, no highlight',
    steps: [
      act('highlight', 'page.settings'), act('show_tooltip', 'settings.zoom.tooltip'), act('open', 'header.preset_browser'),
      RESET,
    ],
    cleanup: [],
  },
]);

// ---- pure rules (lane-w11-window.test.mjs) --------------------------------------------------------------------------

/** Why the client area ({ w, h } in physical pixels, or null) is not that of the seeded zoom, or null when it is. */
export function windowFailure(zoom, client) {
  const w = (DESIGN.w * zoom) / 100;
  const h = (DESIGN.h * zoom) / 100;
  if (!client) return 'the window was not measured';
  return client.w === w && client.h === h ? null : `the window is ${client.w} x ${client.h}, zoom ${zoom} % is ${w} x ${h}`;
}

/**
 * The verdict on the runs, one expected per zoom step:
 * { zoom, client, error, seed: { equal }, profileRemoved, frames: [{ slug, sha256, width, height }] }.
 */
export function judgeLane(runs) {
  const failures = [];
  for (const zoom of ZOOMS) {
    const run = runs.find((r) => r.zoom === zoom);
    if (!run) {
      failures.push(`zoom ${zoom}: did not run`);
      continue;
    }
    const fail = (what) => failures.push(`zoom ${zoom}: ${what}`);
    if (run.error) fail(run.error);
    const size = windowFailure(zoom, run.client);
    if (size) fail(size);
    const captured = (slug) => run.frames.find((f) => f.slug === slug && /^[0-9a-f]{64}$/.test(f.sha256 ?? ''));
    const missing = FRAMES.filter((f) => !captured(f.slug)).map((f) => f.slug);
    if (missing.length > 0) fail(`missing frames: ${missing.join(', ')}`);
    for (const f of run.frames) {
      if (run.client && f.sha256 && (f.width !== run.client.w || f.height !== run.client.h)) {
        fail(`${f.slug} is ${f.width} x ${f.height}, not the client area`);
      }
    }
    if (run.seed?.equal !== true) fail('settings: a seeded file changed, or the spike gave no listing at its stop');
    if (run.profileRemoved !== true) fail('the spike left its profile behind');
  }
  return { passed: failures.length === 0, failures };
}

/** The form the main loop fills in: one line per frame of every run, captured or not. */
export function judgementMarkdown(runs) {
  const lines = [
    '# Lane W11: frame judgement (SC-028)',
    '',
    `Written by \`${SCRIPT}\`. The main loop views each PNG and replaces \`yes / no\` with its answer: does the frame show`,
    'what its line says? A menu or tooltip frame is a yes only when it is drawn in the editor\'s own colours and font (FR-059).',
    'SC-028 holds only when every answer is yes.',
    '',
    '| Frame | Must show | SHA-256 | Answer | Note |',
    '|---|---|---|---|---|',
  ];
  for (const zoom of ZOOMS) {
    const frames = runs.find((r) => r.zoom === zoom)?.frames ?? [];
    for (const { slug, shows } of FRAMES) {
      const sha256 = frames.find((f) => f.slug === slug)?.sha256 ?? '(not captured)';
      lines.push(`| \`zoom-${zoom}/${slug}.png\` | ${shows} | ${sha256} | yes / no |  |`);
    }
  }
  return `${lines.join('\n')}\n`;
}

/** FFmpeg arguments for one PNG of `region`: captureArgs' ddagrab source, its encoder replaced by a single image file. */
export function captureCommand(title, file, region) {
  if (!region) throw new Error('no region: this lane never captures the whole monitor');
  // Output 0 is the primary monitor, and regionOnMonitor refuses a window anywhere else.
  const args = captureArgs(title, file, { grabber: 'ddagrab', outputIdx: 0, region });
  const encoder = args.indexOf('-c:v');
  if (encoder < 0) throw new Error('captureArgs no longer ends with its encoder arguments');
  return ['-nostdin', ...args.slice(0, encoder), '-frames:v', String(CAPTURE_FRAMES), '-update', '1', '-y', file];
}

/** `base` with USERPROFILE, under any letter case, replaced by `userProfile`. */
export function runEnv(base, userProfile) {
  const kept = Object.entries(base).filter(([key]) => key.toUpperCase() !== 'USERPROFILE');
  return { ...Object.fromEntries(kept), USERPROFILE: userProfile };
}

// ---- one run --------------------------------------------------------------------------------------------------------

function capturePng(title, file, region) {
  const r = spawnSync('ffmpeg', captureCommand(title, file, region), {
    stdio: ['ignore', 'ignore', 'pipe'], encoding: 'utf8', windowsHide: true, timeout: CAPTURE_GUARD_MS,
  });
  if (r.error || r.status !== 0 || !fs.existsSync(file)) {
    throw new Error(`ddagrab wrote no frame (exit ${r.status}): ${r.error?.message ?? r.stderr.trim().split(/\r?\n/).at(-1)}`);
  }
  const header = fs.readFileSync(file).subarray(0, 24); // PNG: the IHDR chunk holds the size at bytes 16 and 20
  return { sha256: sha256File(file), width: header.readUInt32BE(16), height: header.readUInt32BE(20) };
}

// Sends one operation and waits for its terminal event, which must be action_completed. The event can arrive before the
// response does, so all events are kept and searched.
async function perform(session, { operation, request }) {
  const name = [request.action ?? operation, request.elementId].filter(Boolean).join(' ');
  const sentMs = performance.now();
  const { response, transportResult } = await session.client.call('presentation_call', { operation, request });
  if (!Number.isInteger(response?.operationId) || response.status === 'failed') {
    throw new Error(`${name}: refused: ${JSON.stringify(response?.error ?? { transportResult })}`);
  }
  const { operationId } = response;
  const terminal = () => session.events.find((e) => e.operationId === operationId
    && (e.type === 'action_completed' || e.type === 'action_failed'));
  while (!terminal() && session.exit === null && performance.now() - sentMs < TERMINAL_GUARD_MS) await delay(EVENT_POLL_MS);
  const event = terminal();
  session.operations.push({ name, operationId, terminal: event?.type ?? null, afterMs: Math.round(performance.now() - sentMs) });
  if (!event) throw new Error(`${name}: no terminal event ${session.exit ? '(the spike exited)' : `within ${TERMINAL_GUARD_MS} ms`}`);
  if (event.type !== 'action_completed') throw new Error(`${name}: ${event.status}: ${JSON.stringify(event.error)}`);
}

// The spike's own stop sequence, then the driver's kill when it does not exit. -> the profile's listing, or undefined.
async function stopSpike(session) {
  const { client, kill } = session.spawned;
  let listing;
  if (session.exit === null) {
    try {
      listing = (await client.call('stop', {}, { timeoutMs: STOP_GUARD_MS })).appDataListing;
    } catch (err) {
      console.log(`stop: ${err.message}`); // the missing listing fails the run
    }
  }
  await Promise.race([session.exited, delay(EXIT_GUARD_MS)]);
  if (session.exit === null) {
    kill('lane W11: no exit after stop');
    await Promise.race([session.exited, delay(EXIT_GUARD_MS)]);
  }
  client.close();
  return listing;
}

async function showFrames(session, run, dir) {
  const { client, launch } = session.spawned;
  await client.call('load', { modulePath: launch.modulePath });
  if ((await client.call('presentation_supported')).supported !== true) throw new Error('the bundle offers no Presentation API');
  const { title, topmost } = await client.call('editor_open', { topmost: true });
  if (topmost !== true) throw new Error('the window was not placed on top');

  const info = measureWindow(title);
  run.client = info.found ? { w: info.client.w, h: info.client.h } : null;
  run.dpi = info.dpi ?? null;
  if (windowFailure(run.zoom, run.client)) return; // judgeLane names it
  const region = regionOnMonitor(info);

  for (const frame of FRAMES) {
    for (const step of frame.steps) await perform(session, step);
    await delay(SETTLE_MS);
    const file = path.join(dir, `${frame.slug}.png`);
    run.frames.push({ slug: frame.slug, file: `${path.basename(dir)}/${frame.slug}.png`, ...capturePng(title, file, region) });
    console.log(`zoom ${run.zoom}: ${frame.slug}`);
    for (const step of frame.cleanup) await perform(session, step);
  }
}

async function runZoom(zoom, spikeExe) {
  const run = {
    zoom, client: null, dpi: null, frames: [], operations: [], error: null, exit: null, kills: [], seed: null, profileRemoved: null,
  };
  const dir = abs(`${OUT}/zoom-${zoom}`);
  const userProfile = fs.mkdtempSync(path.join(WORK_ROOT, 'w11-user-'));
  try {
    const spawned = await launchSpike({
      exe: spikeExe,
      steps: { probe: 1, module: BUNDLE, plugin: PLUGIN, mode: 'window' },
      recordDir: dir,
      seed: true,
      seedFiles: [{ relativePath: `Krate Audio/${PLUGIN}/ui_state.json`, content: `{"zoom_percent":${zoom}}` }],
      baseEnv: runEnv(process.env, userProfile),
    });
    const session = { spawned, client: spawned.client, events: [], operations: run.operations, exit: null };
    session.exited = new Promise((resolve) => {
      spawned.child.once('exit', (code, signal) => { session.exit = { code, signal }; resolve(); });
    });
    spawned.client.onNotification = ({ method, params }) => {
      if (method === 'presentation_events') session.events.push(params.event);
    };
    try {
      await showFrames(session, run, dir);
    } catch (err) {
      run.error = err.message;
    }
    run.seed = seedEvidence(spawned.launch, await stopSpike(session), PLUGIN);
    run.exit = session.exit;
    run.kills = spawned.kills;
    run.profileRemoved = checkRemoved(spawned.launch.probeRoot);
  } catch (err) {
    run.error = `the spike did not start: ${err.message}`;
  } finally {
    fs.rmSync(userProfile, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
  }
  return run;
}

// ---- main -----------------------------------------------------------------------------------------------------------

// SHQueryUserNotificationState, by the capture controller's own read-only query; throws on a locked or unreadable desktop.
async function unlockedDesktopState() {
  const { notificationState } = await import('../../../apps/krate-demo/src/capture/win32-query.ts');
  const { productionSeams } = await import('../../../apps/krate-demo/src/capture/seams.ts');
  const state = await notificationState(productionSeams.runTool, { ...process.env });
  if (state === 'QUNS_NOT_PRESENT' || state === 'unknown') throw new Error(`the desktop is not known to be unlocked (${state})`);
  return state;
}

async function main(argv) {
  if (argv.length !== 0) {
    console.error(`lane-w11: unexpected argument "${argv[0]}"\nusage: node ${SCRIPT} (no arguments)`);
    return 2;
  }

  // ---- preconditions: nothing is launched or written before these hold ----------------------------------------------
  let laneB11;
  let base;
  let ffmpeg;
  let desktop;
  try {
    if (process.platform !== 'win32') throw new Error('this lane runs on the Windows desktop only');
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    requireTool('ffmpeg/ddagrab', ['ffmpeg', '-hide_banner', '-h', 'filter=ddagrab'], 'Filter ddagrab');
    [ffmpeg] = requireTool('ffmpeg', ['ffmpeg', '-hide_banner', '-version'], 'ffmpeg version').split(/\r?\n/);
    desktop = await unlockedDesktopState();
    base = phaseBase();
    laneB11 = requireLaneB11ForHead();
    const binary = laneB11.binaries.profundum.path.replaceAll('\\', '/');
    if (!binary.startsWith(`${BUNDLE}/`)) throw new Error(`lane B11 recorded ${binary}, which is not inside ${BUNDLE}`);
  } catch (err) {
    console.log(`lane-w11: refused: ${err.message}`);
    return 2;
  }

  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.mkdirSync(WORK_ROOT, { recursive: true });
  const { profundum, krateDemoHostSpike } = laneB11.binaries;
  const record = {
    script: SCRIPT,
    startedAt: new Date().toISOString(),
    head: laneB11.head,
    phaseBase: base,
    binaries: { profundum, krateDemoHostSpike },
    ffmpeg,
    notificationState: desktop,
    runs: [],
  };
  for (const zoom of ZOOMS) record.runs.push(await runZoom(zoom, abs(krateDemoHostSpike.path)));

  const verdict = judgeLane(record.runs);
  record.finishedAt = new Date().toISOString();
  record.failures = verdict.failures;
  record.passed = verdict.passed;
  record.lastLine = verdict.passed
    ? `lane-w11: PASS ${ZOOMS.length} runs of ${FRAMES.length} frames; now fill in ${OUT}/judgement.md`
    : `lane-w11: FAIL ${verdict.failures.join('; ')}`;
  writeJson(abs(`${OUT}/result.json`), record);
  fs.writeFileSync(abs(`${OUT}/judgement.md`), judgementMarkdown(record.runs));
  console.log(`record ${OUT}/result.json`);
  console.log(record.lastLine);
  return verdict.passed ? 0 : 1;
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
