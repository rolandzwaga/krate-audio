// The tests of line-count.mjs (specs/krate-demo-phase17 tasks.md T003): FR-018, SC-009.
// Run: node --test specs/krate-demo-phase17/evidence/line-count.test.mjs
//
// Every rule runs on a small git repository planted in an fs.mkdtemp folder. The last test reads this repository's own
// history at 65f795865, the state before the move.
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import { functionBodies, machineryIn, run, TARGETS } from './line-count.mjs';

const TEXTS = 'src/controller/presentation_parameter_texts.h';
const SCHEMA = 'src/controller/presentation_schema.cpp';
const SCHEMA_HEADER = 'src/controller/presentation_schema.h';
const ADAPTER = 'src/ui/presentation_adapter.h';
const CONTROLLER = 'src/controller/controller.cpp';
const HELPER = 'plugins/shared/src/presentation/helper/presentation_service.h';

const text = (...lines) => `${lines.join('\n')}\n`;

// 6 lines, all declarations.
const TEXTS_TEXT = text(
  '#pragma once',
  '',
  '// The timer, the queue and the mutex of a comment are no machinery.',
  'inline constexpr std::array<ParameterText, 1> kTexts{{',
  '    {.parameter = 1, .description = "A queue, a mutex; and a {"},',
  '}};',
);

// 14 lines of declarations up to the end of the table, then 7 of the rest.
const SCHEMA_TEXT = text(
  '#include "controller/presentation_schema.h"',
  '#if KRATE_PRESENTATION_API',
  'namespace Planted {',
  'namespace {',
  'constexpr EnclosingPlace kHeader{.label = "header"};',
  '',
  '// A row builder with a braced default argument.',
  '[[nodiscard]] constexpr ElementRow controlRow(std::string_view id, const EnclosingPlace& place = {}) noexcept {',
  '    return {.id = id, .key = {.inside = place}};',
  '}',
  'constexpr ViewKey tagKey(std::int32_t tag) { return {.controlTag = tag}; }',
  'constexpr auto kRows = std::to_array<ElementRow>({',
  '    controlRow("header.gain", kHeader),',
  '});',
  '',
  '}  // namespace',
  'bool isDrawer(const VSTGUI::CView& view) {',
  '    return dynamic_cast<const DrawerContainer*>(&view) != nullptr;',
  '}',
  '}  // namespace Planted',
  '#endif',
);
const DECLARED = 20;

// The product's own timer, outside the guard, and one guarded block.
const CONTROLLER_TEXT = text(
  '#include "controller/controller.h"',
  'VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> syncTimer;',
  '#if KRATE_PRESENTATION_API',
  'void Controller::startApi() { presentation_->startService(); }',
  '#endif',
  'void Controller::other() {}',
);

const FILES = Object.fromEntries(['profundum', 'seraphis'].flatMap((plugin) => [
  [`plugins/${plugin}/${TEXTS}`, TEXTS_TEXT],
  [`plugins/${plugin}/${SCHEMA}`, SCHEMA_TEXT],
  [`plugins/${plugin}/${SCHEMA_HEADER}`, text('#pragma once', 'const ElementTable& presentationTable() noexcept;')],
  [`plugins/${plugin}/${ADAPTER}`, text('#pragma once', 'class PresentationAdapter final : public EditorAdapter {', '};')],
  [`plugins/${plugin}/${CONTROLLER}`, CONTROLLER_TEXT],
]).concat([[HELPER, text('#pragma once', 'std::shared_mutex lifetime_;')]]));
const REST = 7 + 2 + 3;

// A planted repository with FILES committed. `plant` writes a file, `commit` returns the new commit, `count` runs the
// script and returns { code, output, json }.
function plantedRepo(t) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-line-count-'));
  t.after(() => fs.rmSync(root, { recursive: true, force: true }));
  const git = (...args) => execFileSync('git', ['-c', 'user.name=planted', '-c', 'user.email=planted@example.invalid',
    '-c', 'commit.gpgsign=false', '-c', 'core.autocrlf=false', '-c', 'core.hooksPath=', ...args],
  { cwd: root, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] });
  const plant = (file, content) => {
    fs.mkdirSync(path.dirname(path.join(root, file)), { recursive: true });
    fs.writeFileSync(path.join(root, file), content);
  };
  const commit = () => {
    git('add', '-A');
    git('commit', '-q', '-m', 'planted');
    return git('rev-parse', 'HEAD').trim();
  };
  git('init', '-q');
  for (const [file, content] of Object.entries(FILES)) plant(file, content);
  const base = commit();
  const count = async (...argv) => {
    let output = '';
    const code = await run(argv, { root, write: (part) => { output += part; } });
    return { code, output, json: output.startsWith('{') ? JSON.parse(output.slice(0, output.indexOf('\n}\n') + 2)) : null };
  };
  return { plant, commit, count, base };
}

test('the split: texts and the schema up to the end of the table are declarations, all else is the rest', async (t) => {
  const { count, base } = plantedRepo(t);
  const fromTree = await count('--base', base);
  assert.equal(fromTree.code, 0, fromTree.output);
  for (const plugin of ['profundum', 'seraphis']) {
    const figures = fromTree.json.plugins[plugin];
    assert.deepEqual([figures.texts, figures.table, figures.declarations, figures.rest, figures.total],
      [6, 14, DECLARED, REST, DECLARED + REST]);
    assert.equal(figures.restFiles[`plugins/${plugin}/${SCHEMA}`], 7);
    assert.equal(figures.restFiles[`plugins/${plugin}/${CONTROLLER}`], undefined);
  }
  assert.equal(fromTree.json.helper.total, 2);
  assert.equal(fromTree.json.total, 2 * (DECLARED + REST) + 2);
  assert.match(fromTree.output, /^\| Profundum \| 20 \| 12 \| 32 \|/m);
  assert.match(fromTree.output, /9,441/);

  const fromRef = await count('--ref', base);
  assert.equal(fromRef.code, 0, fromRef.output);
  assert.deepEqual(fromRef.json.plugins, fromTree.json.plugins);
});

test('blank and comment lines count, on both sides of the end of the table', async (t) => {
  const { plant, count, base } = plantedRepo(t);
  plant(`plugins/seraphis/${TEXTS}`, `${TEXTS_TEXT}\n// a comment\n`);
  plant(`plugins/seraphis/${SCHEMA}`, `// a comment\n\n${SCHEMA_TEXT}\n// a comment\n\n`);
  const { json } = await count('--base', base);
  assert.equal(json.plugins.seraphis.texts, 6 + 2);
  assert.equal(json.plugins.seraphis.table, 14 + 2);
  assert.equal(json.plugins.seraphis.restFiles[`plugins/seraphis/${SCHEMA}`], 7 + 3);
});

test('a function body among the declarations fails unless it is constexpr and returns a row, a key or a place', async (t) => {
  const { plant, commit, count, base } = plantedRepo(t);
  const refused = [
    'std::string labelOf(int row) { return names[row]; }',
    'constexpr bool rowsAreUnique() { return true; }',
    'ViewKey runtimeKey(int tag) { return {.controlTag = tag}; }',
    'constexpr const ElementRow* rowAt(int row) { return &kAll[row]; }',
    'constexpr ViewClassTest kTest = [](const VSTGUI::CView&) { return true; };',
    'constexpr int kCount = [] { return 3; }();',
    'struct Area { constexpr bool empty() const noexcept { return true; } };',
    'struct Made { Made() : a{1} {} int a; };',
  ];
  for (const line of refused) {
    assert.deepEqual(functionBodies(text('constexpr int kOne = 1;', line)).map((body) => body.line), [2], line);
    plant(`plugins/profundum/${SCHEMA}`, SCHEMA_TEXT.replace('namespace {\n', `namespace {\n${line}\n`));
    const { code, output } = await count('--base', base);
    assert.equal(code, 1, line);
    assert.match(output, /plugins\/profundum\/src\/controller\/presentation_schema\.cpp:5: /, line);
  }
  // --ref forgives machinery only.
  assert.equal((await count('--ref', commit())).code, 1);

  plant(`plugins/profundum/${SCHEMA}`, SCHEMA_TEXT);
  plant(`plugins/seraphis/${TEXTS}`, `${TEXTS_TEXT}constexpr int three() { return 3; }\n`);
  const inTexts = await count('--base', base);
  assert.equal(inTexts.code, 1);
  assert.match(inTexts.output, /presentation_parameter_texts\.h:7: /);

  for (const line of [
    'constexpr ViewKey sessionKey(std::int32_t tag) noexcept { return {.controlTag = tag}; }',
    'inline constexpr Presentation::EnclosingPlace page(int child) { return {.childOfContainer = child}; }',
    'constexpr PresentationArea area(std::string_view parent) { if (true) { return {parent}; } return {}; }',
    'constexpr int kNumbers[2] = {1, 2};',
    'struct Area { std::string_view parent; };',
  ]) assert.deepEqual(functionBodies(text(line)), [], line);
});

test('a schema without an element table, or with two, fails', async (t) => {
  const { plant, count, base } = plantedRepo(t);
  const table = 'constexpr std::array<ElementRow, 1> kMore{{\n    controlRow("header.more"),\n}};\n';
  for (const [content, problem] of [
    [SCHEMA_TEXT.replace('to_array<ElementRow>', 'to_array<int>'), /0 element tables/],
    [SCHEMA_TEXT.replace('}  // namespace\n', `${table}}  // namespace\n`), /2 element tables/],
  ]) {
    plant(`plugins/profundum/${SCHEMA}`, content);
    const { code, output } = await count('--base', base);
    assert.equal(code, 1);
    assert.match(output, problem);
  }
});

test('a line added inside a guarded block counts, also when it moved to a file with another name', async (t) => {
  const { plant, commit, count, base } = plantedRepo(t);
  const controller = `plugins/profundum/${CONTROLLER}`;
  const moved = 'plugins/profundum/src/ui/editor_helpers.cpp';

  plant(controller, CONTROLLER_TEXT.replace('#endif\n', 'void Controller::a() {}\n\n#endif\nvoid outside() {}\n'));
  const added = await count('--base', base);
  assert.equal(added.json.plugins.profundum.rest, REST + 2);
  assert.equal(added.json.plugins.profundum.restFiles[controller], 2);
  assert.equal(added.json.plugins.seraphis.rest, REST);

  // Untracked, staged and committed files count alike. The nested #if does not end the block.
  plant(moved, text('// outside', '#if KRATE_PRESENTATION_API', 'void moved() {}', '#if _WIN32', '#endif',
    '// inside', '#endif', '// outside'));
  const untracked = await count('--base', base);
  assert.equal(untracked.json.plugins.profundum.restFiles[moved], 4);
  assert.equal(untracked.json.plugins.profundum.rest, REST + 2 + 4);
  const committed = commit();
  assert.deepEqual((await count('--base', base)).json.plugins, untracked.json.plugins);
  assert.deepEqual((await count('--ref', committed, '--base', base)).json.plugins, untracked.json.plugins);

  // A new block around old lines: only the added lines count.
  plant(controller, CONTROLLER_TEXT.replace('void Controller::other() {}\n',
    '#if KRATE_PRESENTATION_API\nvoid Controller::b() {}\n#else\nvoid Controller::other() {}\n#endif\n'));
  assert.equal((await count('--base', base)).json.plugins.profundum.restFiles[controller], 2);
});

const MACHINERY = {
  mutex: 'std::mutex guard_;',
  timer: 'VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> tick_;',
  queue: 'std::vector<PendingOperation> pending_;',
  provider: 'class OwnProvider final : public Krate::Plugins::Presentation::IPresentationProvider {};',
  'view class': 'class OwnHighlight final : public VSTGUI::CView {};',
};

test('machinery in a presentation file fails and names file and line, one case of each kind', async (t) => {
  const { plant, commit, count, base } = plantedRepo(t);
  for (const [kind, line] of Object.entries(MACHINERY)) {
    plant(`plugins/seraphis/${ADAPTER}`, `${FILES[`plugins/seraphis/${ADAPTER}`]}${line}\n`);
    const { code, output, json } = await count('--base', base);
    assert.equal(code, 1, kind);
    assert.deepEqual(json.machinery.map((hit) => [hit.kind, hit.file, hit.line]),
      [[kind, `plugins/seraphis/${ADAPTER}`, 4]]);
    assert.ok(output.includes(`plugins/seraphis/${ADAPTER}:4: ${kind}`), output);

    const atRef = await count('--ref', commit());
    assert.equal(atRef.code, 0, `${kind}: reported and not fatal with --ref`);
    assert.equal(atRef.json.machinery.length, 1);
  }
});

test('machinery added inside a guarded block of another file fails', async (t) => {
  const { plant, count, base } = plantedRepo(t);
  const controller = `plugins/profundum/${CONTROLLER}`;
  for (const [kind, line] of Object.entries(MACHINERY)) {
    plant(controller, CONTROLLER_TEXT.replace('#endif\n', `${line}\n#endif\n`));
    const { code, json } = await count('--base', base);
    assert.equal(code, 1, kind);
    assert.deepEqual(json.machinery.map((hit) => [hit.kind, hit.file, hit.line]), [[kind, controller, 5]]);
  }
  // The published product's own code is not this phase's machinery.
  plant(controller, CONTROLLER_TEXT.replace('void Controller::other() {}\n', `${MACHINERY.mutex}\n`));
  assert.equal((await count('--base', base)).code, 0);
});

test('other spellings of machinery are found, and what only looks like it is not', () => {
  const kinds = (code) => [...new Set(machineryIn(code).map((hit) => hit.kind))];
  for (const [code, kind] of [
    ['std::shared_mutex lock_;', 'mutex'],
    ['PresentationTrackedMutex lifetime_;', 'mutex'],
    ['const std::scoped_lock hold(other);', 'mutex'],
    ['auto* t = Steinberg::Timer::create(this, 10);', 'timer'],
    ['class Tick : public Steinberg::ITimerCallback {};', 'timer'],
    ['std::deque<int> waiting_;', 'queue'],
    ['std::vector<QueuedOperation> taken;', 'queue'],
    ['std::map<int, std::pair<int, OpenRequest>> open_;', 'queue'],
    ['std::vector<std::function<void()>> later_;', 'queue'],
    ['struct Own\n    : Presentation::IPresentationProvider {\n};', 'provider'],
    ['class Tip : public Base, public VSTGUI::CViewContainer {};', 'view class'],
    ['class Strip final : public Krate::Plugins::IconSegmentButton {};', 'view class'],
  ]) assert.deepEqual(kinds(code), [kind], code);
  for (const code of [
    '// std::mutex, a timer and a queue',
    'constexpr auto kText = "std::mutex, CVSTGUITimer, queue";',
    'class PresentationService;',
    'class PresentationAdapter final : public Krate::Plugins::Presentation::EditorAdapter {};',
    'class Controller : public EditControllerEx1, public Presentation::IPresentationTransport {};',
    'enum class Page : std::uint8_t { Main };',
    'std::unique_ptr<Presentation::PresentationService> presentation_;',
    'void move(std::vector<int> pages, const PanelOperation& operation);',
    'bool isDrawer(const VSTGUI::CView& view) { return dynamic_cast<const DrawerContainer*>(&view) != nullptr; }',
    'syncTimer_->stop();',
  ]) assert.deepEqual(kinds(code), [], code);
});

test('a figure above its target needs a reason and never changes the exit code', async (t) => {
  const { plant, count, base } = plantedRepo(t);
  assert.deepEqual(TARGETS, { profundum: 842, seraphis: 917, total: 9441 });
  const adapterOf = (plugin, rest) => FILES[`plugins/${plugin}/${ADAPTER}`] + '\n'.repeat(rest - REST);
  plant(`plugins/profundum/${ADAPTER}`, adapterOf('profundum', 842));
  plant(`plugins/seraphis/${ADAPTER}`, adapterOf('seraphis', 917));
  const atTarget = await count('--base', base);
  assert.equal(atTarget.code, 0);
  assert.deepEqual(atTarget.json.needsReason, []);
  assert.doesNotMatch(atTarget.output, /needs a reason/);

  plant(`plugins/profundum/${ADAPTER}`, adapterOf('profundum', 843));
  plant(`plugins/seraphis/${ADAPTER}`, adapterOf('seraphis', 918));
  const used = 843 + 918 + 2 * DECLARED;
  plant(HELPER, '\n'.repeat(9441 - used));
  const rests = await count('--base', base);
  assert.equal(rests.code, 0);
  assert.equal(rests.json.total, 9441);
  assert.deepEqual(rests.json.needsReason, ['profundum', 'seraphis']);

  plant(HELPER, '\n'.repeat(9442 - used));
  const all = await count('--base', base);
  assert.equal(all.code, 0);
  assert.deepEqual(all.json.needsReason, ['profundum', 'seraphis', 'total']);
  assert.match(all.output, /843.*needs a reason/);
  assert.match(all.output, /918.*needs a reason/);
  assert.match(all.output, /9,442.*needs a reason/);
});

test('an unknown commit or argument starts nothing: exit 2', async (t) => {
  const { count } = plantedRepo(t);
  for (const argv of [['--ref', 'nowhere'], ['--base', 'nowhere'], ['--ref'], ['--reff', 'HEAD']]) {
    const { code, json } = await count(...argv);
    assert.equal(code, 2, argv.join(' '));
    assert.equal(json, null);
  }
});

test("FR-018's table at 65f795865, with the machinery of today reported and not fatal", async () => {
  let output = '';
  const code = await run(['--ref', '65f795865'], { write: (part) => { output += part; } });
  assert.equal(code, 0, output);
  const json = JSON.parse(output.slice(0, output.indexOf('\n}\n') + 2));
  const row = ({ texts, table, declarations, rest, total }) => [texts, table, declarations, rest, total];
  assert.deepEqual(row(json.plugins.profundum), [477, 478, 955, 3656, 4611]);
  assert.deepEqual(row(json.plugins.seraphis), [514, 332, 846, 3984, 4830]);
  assert.equal(json.helper.total, 0);
  assert.equal(json.total, 9441);
  for (const plugin of ['profundum', 'seraphis']) {
    const kinds = new Set(json.machinery.filter((hit) => hit.file.startsWith(`plugins/${plugin}/`)).map((hit) => hit.kind));
    assert.deepEqual([...kinds].sort(), Object.keys(MACHINERY).sort());
  }
});
