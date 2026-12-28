#!/usr/bin/env node
//
// lint-plugin-editor-baseline.js
// =============================================================================
// Every Krate plugin editor carries the same three shared views: the update
// banner, the Check for Updates button and the version label. All three are
// built by Krate::Plugins::createSharedEditorView
// (plugins/shared/src/ui/update_banner_view.h) from the controller's
// UpdateChecker and VERSION_STR.
//
// Why a lint: it is easy to miss on a new plugin and nothing else notices.
// Gradus and Membrum shipped without the update check. Profundum compiled
// the config but never created the checker. Disrumpo and Membrum showed no
// version at all, and Innexus's "VersionLabel" was a hand-made text label.
// Every one was found by a person looking, months later.
//
// The lint walks every directory under plugins/ (except shared), so a new
// plugin is checked from its first push. For each plugin it requires:
//   1. src/update/<plugin>_update_config.h pointing at versions.json;
//   2. a controller that creates the UpdateChecker, calls
//      createSharedEditorView, starts the check on editor open, and keeps its
//      windows in Krate::Plugins::EditorWindows (plugins/shared/src/ui/editor_windows.h),
//      to whose .banner() it gives the banner: that class polls it from open to close;
//   3. an editor.uidesc with exactly one UpdateBanner, CheckForUpdatesButton
//      and VersionLabel; the banner is its template's last view (it paints
//      over everything); no legacy tag-9999 version label;
//   4. a test calling Krate::TestSupport::openEditorAndCountSharedViews
//      (tests/test_helpers/shared_editor_views_probe.h), which proves the
//      built editor really holds the three views.
//
// Editor zoom (specs/ui-zoom/plan.md section 3.6; rolled out to every plugin
// 2026-11-29, so a new plugin ships it from its scaffold onward):
//   5. the controller calls enableZoom( (createView) and createZoomControlView(
//      (createCustomView), and no src/ file sizes anything from the zoomed frame
//      (frame->getViewSize() / getFrame()->getViewSize(); use frameDesignRect);
//   6. editor.uidesc places at least one ZoomSegments or ZoomMenu view, and none
//      carries segment-names, control-tag or session-tag (the entries come from
//      the code; the control is bound to no parameter);
//   7. a test calls Krate::TestSupport::exerciseEditorZoom
//      (tests/test_helpers/editor_zoom_probe.h).
//
// Preset browser (all nine plugins opened it in the window opened last, and
// lost it when either window closed, 2026-12-27):
//   8. a test calls Krate::TestSupport::checkPresetBrowserPerEditor
//      (tests/test_helpers/preset_browser_probe.h): each editor window's preset
//      buttons open the overlay in that window.
//
// Editor windows (seven of nine plugins kept the views of one window for all of
// them, 2026-12-27; specs/krate-demo-phase27):
//   9. a test case calls Krate::TestSupport::checkEditorWindows
//      (tests/test_helpers/editor_windows_probe.h) in code, not in a comment. Its
//      file is listed in a CMakeLists.txt of the plugin, and the case is not
//      hidden ([.]), so it runs. tools/lint-plugin-editor-windows.js checks the
//      source for the same defects.
//
// Usage:
//   node tools/lint-plugin-editor-baseline.js               # report, exit 1 on violations
//   node tools/lint-plugin-editor-baseline.js --root <dir>  # lint another tree
//   node tools/lint-plugin-editor-baseline.js --self-test   # check rules 2 and 5-9 on generated fixtures
//
// Exit codes: 0 = clean, 1 = violations found, 2 = internal error.
// =============================================================================

const fs = require('fs');
const os = require('os');
const path = require('path');

const rootArg = process.argv.indexOf('--root');
const REPO_ROOT = rootArg > 0 ? path.resolve(process.argv[rootArg + 1]) : path.resolve(__dirname, '..');
const PLUGINS_DIR = path.join(REPO_ROOT, 'plugins');
const SHARED_VIEWS = ['UpdateBanner', 'CheckForUpdatesButton', 'VersionLabel'];

const ZOOM_VIEWS = ['ZoomSegments', 'ZoomMenu'];

// --self-test points lintPlugin at its generated fixture tree.
const PLUGINS_DIR_OVERRIDE = { dir: null };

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
  return out;
}

function count(text, needle) {
  let n = 0;
  for (let i = text.indexOf(needle); i !== -1; i = text.indexOf(needle, i + 1)) n++;
  return n;
}

/// The zoom rules (5-7) for one plugin; every plugin carries the editor zoom.
function lintZoom(dir, controller, uidesc, tests) {
  const placed = uidesc === null ? 0 : ZOOM_VIEWS.reduce((n, v) => n + count(uidesc, `custom-view-name="${v}"`), 0);
  const problems = [];

  // 5. The controller, and no sizing from the zoomed frame anywhere in src/.
  if (!controller.includes('enableZoom(')) {
    problems.push('controller does not call enableZoom("<PluginName>") on the editor in createView');
  }
  if (!controller.includes('createZoomControlView(')) {
    problems.push('controller does not build the zoom controls with Krate::Plugins::createZoomControlView in createCustomView');
  }
  for (const file of filesUnder(path.join(dir, 'src'), ['.cpp', '.h'])) {
    const lines = read(file).split('\n');
    lines.forEach((line, i) => {
      const code = line.replace(/\/\/.*$/, '');  // a comment may name the call it replaced
      if (/(\bframe\s*->|getFrame\s*\(\s*\)\s*->)\s*getViewSize\s*\(/.test(code)) {
        problems.push(`${path.relative(dir, file).replace(/\\/g, '/')}:${i + 1} sizes from the zoomed frame ` +
          '(getViewSize); use Krate::Plugins::frameDesignRect(*frame)');
      }
    });
  }

  // 6. The layout.
  if (uidesc === null) {
    problems.push('missing resources/editor.uidesc');
  } else {
    if (placed === 0) problems.push('editor.uidesc places no ZoomSegments or ZoomMenu view');
    const zoomTag = /<view\b[^>]*custom-view-name="(?:ZoomSegments|ZoomMenu)"[^>]*>/g;
    for (const match of uidesc.matchAll(zoomTag)) {
      for (const attr of ['segment-names', 'control-tag', 'session-tag']) {
        if (match[0].includes(`${attr}=`)) {
          problems.push(`a zoom view in editor.uidesc carries ${attr} (the steps come from the code; zoom is no parameter)`);
        }
      }
    }
  }

  // 7. The runtime test.
  if (!tests.some((text) => text.includes('exerciseEditorZoom('))) {
    problems.push('no test calls Krate::TestSupport::exerciseEditorZoom (add <Plugin>_EditorZoom to the editor test)');
  }
  return problems;
}

/// Rule 2, the half that the plugins share: EditorWindows polls the banner of every window.
function lintSharedPolling() {
  const file = path.join(PLUGINS_DIR_OVERRIDE.dir || PLUGINS_DIR, 'shared', 'src', 'ui', 'editor_windows.h');
  const text = fs.existsSync(file) ? read(file) : '';
  return ['startPolling(', 'stopPolling('].filter((call) => !text.includes(call))
    .map((call) => `src/ui/editor_windows.h does not call ${call}) on the update banner of a window`);
}

const STRING = /"(?:\\.|[^"\\\n])*"/g;

/// Rule 9 for one plugin.
function lintWindowsProbe(dir) {
  // Every test case whose code calls the probe: its file, and whether its tags hide it.
  const probeCases = [];
  for (const file of filesUnder(path.join(dir, 'tests'), ['.cpp'])) {
    const code = read(file).replace(/"(?:\\.|[^"\\\n])*"|\/\/[^\n]*|\/\*[\s\S]*?\*\//g, (m) => (m[0] === '"' ? m : ' '));
    for (const testCase of code.split(/(?=\bTEST_CASE\w*\s*\()/)) {
      if (!testCase.startsWith('TEST_CASE') || !/\bcheckEditorWindows\s*\(/.test(testCase.replace(STRING, '""'))) continue;
      const [head] = /^(?:[\w\s(:,]|"(?:\\.|[^"\\\n])*")*/.exec(testCase);
      probeCases.push({ file, hidden: (head.match(STRING) || []).some((text) => text.includes('[.')) });
    }
  }
  if (probeCases.length === 0) {
    return ['no test case calls Krate::TestSupport::checkEditorWindows (add <Plugin>_EditorWindows, tests/test_helpers/editor_windows_probe.h)'];
  }
  const lists = [path.join(dir, 'CMakeLists.txt'), ...filesUnder(path.join(dir, 'tests'), ['.txt'])]
    .filter((file) => path.basename(file) === 'CMakeLists.txt' && fs.existsSync(file));
  const listed = new Set(lists.flatMap((file) => read(file).replace(/#.*$/gm, '').split(/[\s()"]+/)).map((word) => word.split('/').pop()));
  const running = probeCases.filter(({ file }) => listed.has(path.basename(file)));
  if (running.length === 0) return ['no CMakeLists.txt lists the test that calls checkEditorWindows, so it never runs'];
  if (running.every(({ hidden }) => hidden)) return ['the test case that calls checkEditorWindows is hidden ([.]), so no gate runs it'];
  return [];
}

function lintPlugin(plugin) {
  const dir = path.join(PLUGINS_DIR_OVERRIDE.dir || PLUGINS_DIR, plugin);
  const problems = [];

  // 1. The update config.
  const config = path.join(dir, 'src', 'update', `${plugin}_update_config.h`);
  if (!fs.existsSync(config)) {
    problems.push(`missing src/update/${plugin}_update_config.h (copy plugins/vorago/src/update/vorago_update_config.h)`);
  } else if (!read(config).includes('versions.json')) {
    problems.push(`src/update/${plugin}_update_config.h does not point at the versions.json endpoint`);
  }

  // 2. The controller.
  const controller = filesUnder(path.join(dir, 'src', 'controller'), ['.cpp', '.h']).map(read).join('\n');
  const controllerNeeds = [
    ['std::make_unique<Krate::Plugins::UpdateChecker>(', 'create the UpdateChecker in initialize()'],
    ['Krate::Plugins::createSharedEditorView(', 'build the shared views with Krate::Plugins::createSharedEditorView in createCustomView'],
    ['checkForUpdate(', 'start the update check in didOpen (updateChecker_->checkForUpdate(false))'],
    ['Krate::Plugins::EditorWindows<', 'keep its windows in Krate::Plugins::EditorWindows (plugins/shared/src/ui/editor_windows.h)'],
    ['.banner(', 'give createSharedEditorView the banner slot of the window (windows_.banner(editor))'],
  ];
  for (const [needle, what] of controllerNeeds) {
    if (!controller.includes(needle)) problems.push(`controller does not ${what}`);
  }

  // 3. The editor layout.
  const uidescPath = path.join(dir, 'resources', 'editor.uidesc');
  if (!fs.existsSync(uidescPath)) {
    problems.push('missing resources/editor.uidesc');
  } else {
    const uidesc = read(uidescPath);
    for (const view of SHARED_VIEWS) {
      const n = count(uidesc, `custom-view-name="${view}"`);
      if (n !== 1) problems.push(`editor.uidesc has ${n} custom-view-name="${view}" (needs exactly 1)`);
    }
    const banner = uidesc.indexOf('custom-view-name="UpdateBanner"');
    if (banner !== -1) {
      const templateEnd = uidesc.indexOf('</template>', banner);
      const nextView = uidesc.indexOf('<view', banner);
      if (templateEnd === -1 || (nextView !== -1 && nextView < templateEnd)) {
        problems.push('the UpdateBanner is not the last view of its template (it must paint over everything)');
      }
    }
    if (/control-tag="9999"|<control-tag name="VersionLabel"/.test(uidesc)) {
      problems.push('editor.uidesc still has a legacy tag-9999 version label; use custom-view-name="VersionLabel"');
    }
  }

  // 4. The runtime test.
  const tests = filesUnder(path.join(dir, 'tests'), ['.cpp']).map(read);
  if (!tests.some((text) => text.includes('openEditorAndCountSharedViews('))) {
    problems.push('no test calls Krate::TestSupport::openEditorAndCountSharedViews (add the case to the editor lifecycle test)');
  }

  // 5-7. Editor zoom.
  const uidesc = fs.existsSync(uidescPath) ? read(uidescPath) : null;
  problems.push(...lintZoom(dir, controller, uidesc, tests));

  // 8. The preset browser, per editor window.
  if (!tests.some((text) => text.includes('checkPresetBrowserPerEditor('))) {
    problems.push('no test calls Krate::TestSupport::checkPresetBrowserPerEditor (add <Plugin>_PresetBrowserPerEditor to the editor test)');
  }

  // 9. The editor windows, each on its own.
  problems.push(...lintWindowsProbe(dir));

  return problems;
}

// --self-test: a generated plugin with the full baseline, then one defect of rules 2 and 5-9 at a time.
function selfTest() {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'lint-editor-baseline-'));
  const write = (rel, text) => {
    const file = path.join(root, rel);
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file, text);
  };
  const controllerOk = [
    'std::make_unique<Krate::Plugins::UpdateChecker>(); Krate::Plugins::createSharedEditorView(',
    'checkForUpdate(false); windows_.banner(editor); Krate::Plugins::EditorWindows<EditorViews> windows_;',
    'editor->enableZoom("Zp"); Krate::Plugins::createZoomControlView(name, attributes, editor);',
    'auto r = Krate::Plugins::frameDesignRect(*frame);',
  ].join('\n');
  const windowsTestOk = 'TEST_CASE("Zp_EditorWindows", "[zp][editor-windows]") {\n' +
    '    requireNoFindings(checkEditorWindows(hooks()));\n}\n';
  const cmakeOk = 'add_executable(zp_tests\n    editor_test.cpp\n    unit/editor_windows_test.cpp   # two windows\n)\n';
  const pollingOk = 'banner->startPolling(); banner->stopPolling();';
  const zoomView = '<view custom-view-name="ZoomMenu" class="COptionMenu" origin="200, 4" size="54, 18"/>';
  const uidescWith = (zoom) => `<template name="editor">\n${zoom}\n` +
    '<view custom-view-name="CheckForUpdatesButton"/>\n<view custom-view-name="VersionLabel"/>\n' +
    '<view custom-view-name="UpdateBanner"/>\n</template>\n';
  const make = ({ controller = controllerOk, uidesc = uidescWith(zoomView), test = 'exerciseEditorZoom(', browserTest = 'checkPresetBrowserPerEditor(',
    windowsTest = windowsTestOk, cmake = cmakeOk, polling = pollingOk } = {}) => {
    fs.rmSync(path.join(root, 'plugins'), { recursive: true, force: true });
    write('plugins/zp/CMakeLists.txt', '');
    write('plugins/zp/src/update/zp_update_config.h', 'versions.json');
    write('plugins/zp/src/controller/controller.cpp', controller);
    write('plugins/zp/resources/editor.uidesc', uidesc);
    write('plugins/zp/tests/editor_test.cpp', `openEditorAndCountSharedViews(); ${test} ${browserTest}`);
    write('plugins/zp/tests/unit/editor_windows_test.cpp', windowsTest);
    write('plugins/zp/tests/CMakeLists.txt', cmake);
    write('plugins/shared/src/ui/editor_windows.h', polling);
  };
  const run = () => {
    const saved = PLUGINS_DIR_OVERRIDE.dir;
    PLUGINS_DIR_OVERRIDE.dir = path.join(root, 'plugins');
    try {
      return [...lintSharedPolling(), ...lintPlugin('zp')];
    } finally {
      PLUGINS_DIR_OVERRIDE.dir = saved;
    }
  };

  const cases = [
    ['fully wired zoom plugin is clean', {}, 0, null],
    // Rule 2: EditorWindows polls the banner of each window.
    ['a controller without EditorWindows', { controller: controllerOk.replace('Krate::Plugins::EditorWindows<EditorViews> windows_;', '') }, 1, 'keep its windows'],
    ['a controller that polls the banner itself', { controller: controllerOk.replace('windows_.banner(editor); Krate::Plugins::EditorWindows<EditorViews> windows_;', 'startPolling(); stopPolling();') }, 2, 'keep its windows'],
    ['EditorWindows without its banner', { controller: controllerOk.replace('windows_.banner(editor); ', '') }, 1, 'windows_.banner(editor)'],
    ['EditorWindows that never starts the polling', { polling: 'banner->stopPolling();' }, 1, 'startPolling'],
    ['EditorWindows that never stops the polling', { polling: 'banner->startPolling();' }, 1, 'stopPolling'],
    // A new plugin with the update baseline but no zoom: every zoom rule fires.
    ['a plugin without zoom fails every zoom rule', { uidesc: uidescWith(''), controller: 'std::make_unique<Krate::Plugins::UpdateChecker>(); Krate::Plugins::createSharedEditorView( checkForUpdate( windows_.banner( Krate::Plugins::EditorWindows<EditorViews>', test: '' }, 4, 'enableZoom'],
    ['a plugin without a zoom view', { uidesc: uidescWith('') }, 1, 'places no ZoomSegments'],
    ['a plugin without the zoom test', { test: '' }, 1, 'exerciseEditorZoom'],
    ['a plugin without the preset browser test', { browserTest: '' }, 1, 'checkPresetBrowserPerEditor'],
    ['missing enableZoom', { controller: controllerOk.replace('editor->enableZoom("Zp"); ', '') }, 1, 'enableZoom'],
    ['missing createZoomControlView', { controller: controllerOk.replace('Krate::Plugins::createZoomControlView(name, attributes, editor);', '') }, 1, 'createZoomControlView'],
    ['sizing from the zoomed frame', { controller: `${controllerOk}\nauto s = frame->getViewSize();` }, 1, 'controller.cpp:5'],
    ['sizing from getFrame()', { controller: `${controllerOk}\nauto s = getFrame ()->getViewSize ();` }, 1, 'getViewSize'],
    ['a comment naming the old call is fine', { controller: `${controllerOk}\n// frame->getViewSize() is the zoomed window` }, 0, null],
    ['a zoom view with segment-names', { uidesc: uidescWith(zoomView.replace('/>', ' segment-names="a,b"/>')) }, 1, 'segment-names'],
    ['a zoom view with a control-tag', { uidesc: uidescWith(zoomView.replace('/>', ' control-tag="Gain"/>')) }, 1, 'control-tag'],
    ['a zoom view with a session-tag', { uidesc: uidescWith(zoomView.replace('/>', ' session-tag="9300"/>')) }, 1, 'session-tag'],
    // Rule 9: a listed, visible case runs the editor windows probe.
    ['no call of the editor windows probe', { windowsTest: windowsTestOk.replace('checkEditorWindows(', 'checkEditorWindowsShort(') }, 1, 'no test case calls'],
    ['a probe call only in a line comment', { windowsTest: windowsTestOk.replace('    requireNoFindings', '    // requireNoFindings') }, 1, 'no test case calls'],
    ['a probe call only in a block comment', { windowsTest: windowsTestOk.replace('requireNoFindings(checkEditorWindows(hooks()));', '/* requireNoFindings(\ncheckEditorWindows(hooks())); */') }, 1, 'no test case calls'],
    ['a probe call only in a string', { windowsTest: windowsTestOk.replace('requireNoFindings(checkEditorWindows(hooks()));', 'INFO("checkEditorWindows(hooks())");') }, 1, 'no test case calls'],
    ['a probe call outside every test case', { windowsTest: 'void helper() { checkEditorWindows(hooks()); }\n' }, 1, 'no test case calls'],
    ['a probe test that no CMakeLists.txt lists', { cmake: cmakeOk.replace('    unit/editor_windows_test.cpp   # two windows\n', '') }, 1, 'never runs'],
    ['a probe test listed only in a comment', { cmake: cmakeOk.replace('    unit/', '    # unit/') }, 1, 'never runs'],
    ['a listed file whose name only ends the same', { cmake: cmakeOk.replace('unit/editor_windows_test', 'unit/my_editor_windows_test') }, 1, 'never runs'],
    ['a hidden probe case', { windowsTest: windowsTestOk.replace('[zp]', '[.][zp]') }, 1, 'hidden'],
    ['a probe case hidden with a named tag', { windowsTest: windowsTestOk.replace('[zp]', '[.red][zp]') }, 1, 'hidden'],
    ['a hidden probe case beside a visible one', { windowsTest: `${windowsTestOk.replace('[zp]', '[.][zp]')}${windowsTestOk}` }, 0, null],
    ['a hidden probe case beside a visible case without the call', { windowsTest: `${windowsTestOk.replace('[zp]', '[.][zp]')}TEST_CASE("Zp_Other", "[zp]") {}\n` }, 1, 'hidden'],
  ];

  let failed = 0;
  try {
    for (const [name, fixture, expected, needle] of cases) {
      make(fixture);
      const problems = run();
      const ok = problems.length === expected && (needle === null || problems.some((p) => p.includes(needle)));
      if (!ok) {
        failed++;
        console.error(`self-test FAILED: ${name}: expected ${expected} problem(s)${needle ? ` naming "${needle}"` : ''}, got:`);
        for (const p of problems) console.error(`    ${p}`);
      }
    }
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
  if (failed > 0) {
    console.error(`lint-plugin-editor-baseline --self-test: ${failed} of ${cases.length} case(s) failed`);
    process.exit(1);
  }
  console.log(`lint-plugin-editor-baseline --self-test: OK - ${cases.length} cases`);
}

function main() {
  if (!fs.existsSync(PLUGINS_DIR)) {
    console.error(`lint-plugin-editor-baseline: no plugins/ under ${REPO_ROOT}`);
    process.exit(2);
  }
  const plugins = fs
    .readdirSync(PLUGINS_DIR, { withFileTypes: true })
    .filter((e) => e.isDirectory() && e.name !== 'shared')
    .filter((e) => fs.existsSync(path.join(PLUGINS_DIR, e.name, 'CMakeLists.txt')))
    .map((e) => e.name)
    .sort();

  let failures = 0;
  for (const plugin of ['shared', ...plugins]) {
    const problems = plugin === 'shared' ? lintSharedPolling() : lintPlugin(plugin);
    if (problems.length === 0) continue;
    failures += problems.length;
    console.error(`${plugin}:`);
    for (const p of problems) console.error(`  - ${p}`);
  }

  if (failures > 0) {
    console.error(`\nlint-plugin-editor-baseline: ${failures} problem(s). Every plugin editor carries the update banner, ` +
      'the Check for Updates button and the version label (createSharedEditorView), and the editor zoom ' +
      '(specs/ui-zoom/plan.md section 3.6), and tests its preset browser and all its views with two editor windows.');
    process.exit(1);
  }
  console.log(`lint-plugin-editor-baseline: OK - ${plugins.length} plugins carry the update check, the version label ` +
    'and the editor zoom, and test the preset browser and every view per window');
}

try {
  if (process.argv.includes('--self-test')) selfTest();
  else main();
} catch (err) {
  console.error(`lint-plugin-editor-baseline: internal error: ${err.stack || err}`);
  process.exit(2);
}
