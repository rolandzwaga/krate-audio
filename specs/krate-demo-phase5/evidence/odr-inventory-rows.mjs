// Krate Demo Phase 5, FR-140: the rows of odr.md's "Addendum: every other new type name" from the two inventory
// passes (odr-inventory-names.mjs, then odr-inventory-scope.mjs). Read-only; prints Markdown table rows.
// Usage: node odr-inventory-rows.mjs <scope.json>
import fs from 'node:fs';

const rows = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
const short = (loc) => loc.replace(/^apps\/krate-demo\//, '');
const enclosing = (decl) => {
  // `struct ProcessLoop::Impl {` (process_loop.cpp:181-1659) reads as ProcessLoop in the scope pass.
  const [file, line] = [decl.loc.slice(0, decl.loc.lastIndexOf(':')), Number(decl.loc.slice(decl.loc.lastIndexOf(':') + 1))];
  if (file.endsWith('host/src/process_loop.cpp') && line > 181 && line < 1659)
    return decl.scope.replace('Krate::DemoHost::ProcessLoop', 'Krate::DemoHost::ProcessLoop::Impl');
  return decl.scope;
};
const verdictOf = (name, scope) => {
  if (scope.startsWith('function-local')) return 'Function-local: no linkage. Clear.';
  if (scope.startsWith('anonymous namespace')) return 'Internal linkage (anonymous namespace): no other TU can collide. Clear.';
  if (scope.startsWith('nested: ')) return `Class-nested: \`${scope.slice(8)}::${name}\`; its enclosing class is recorded clear. Clear.`;
  return null;
};
const special = {
  AudioLogKind: 'Namespace scope, `enum AudioLogKind` in `Krate::DemoHost`; no other declaration of the name in the scanned trees. Clear.',
  Origin: 'Namespace scope, `enum class Origin` in `Krate::DemoHost`; no other declaration of the name in the scanned trees. Clear.',
  FixtureProcessor: "A forward declaration of Phase 3's `Krate::DemoFixture::FixtureProcessor` (`fixture-plugin/src/fixture_processor.h:16`), no new type. Clear.",
  Window: "A forward declaration of the SDK editorhost's `Steinberg::Vst::EditorHost::Window` (platform/win32/window.h), no new type. Clear.",
};

const out = [];
for (const { name, decls, others } of rows) {
  const fresh = decls.filter((d) => !d.existedAtHead);
  if (fresh.length === 0) continue; // declared before Phase 5 (Phase 3's fixture test support)
  const where = fresh.map((d) => `\`${short(d.loc)}\` ${enclosing(d)}`).join('<br>');
  const elsewhere = others.length === 0 ? 'none' : `${others.length}: ${others.slice(0, 3).map((o) => `\`${short(o.split(' ')[0])}\``).join(', ')}${others.length > 3 ? ', ...' : ''}`;
  const verdicts = [...new Set(fresh.map((d) => verdictOf(name, enclosing(d))).filter(Boolean))];
  const verdict = special[name] ?? verdicts.join(' ');
  out.push(`| \`${name}\` | ${where} | ${elsewhere} | ${verdict} |`);
}
console.log(out.join('\n'));
