// The read-only allow-list of `src/capture/win32-query.ts` (specs/krate-demo-phase9/plan.md section 3.6; tasks.md
// T017, correction 8: moved here from source-scan.test.ts). Every Win32 function the file imports through a
// `DllImport` attribute is named; the set must equal the twelve read-only entry points exactly, so an import that
// moves, sizes, shows, focuses or sends (FR-063) fails this case. The embedded C# also stays within C# 5 syntax,
// because Windows PowerShell 5.1's `Add-Type` compiles it with the .NET Framework compiler (plan 3.6).

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { describe, expect, it } from 'vitest';

const QUERY_FILE = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../src/capture/win32-query.ts');

/** Plan 3.6's allow-list, binding. */
const ALLOWED = [
  'EnumWindows',
  'GetWindowTextW',
  'FindWindowW',
  'GetClientRect',
  'ClientToScreen',
  'MonitorFromWindow',
  'MonitorFromPoint',
  'GetMonitorInfoW',
  'GetDpiForWindow',
  'SetThreadDpiAwarenessContext',
  'CreateDXGIFactory1',
  'SHQueryUserNotificationState',
].sort();

// The attribute in any spelling C# accepts: `DllImport` or `DllImportAttribute`, bare or namespace-qualified, alone in
// its brackets or first of several attributes.
const ATTRIBUTE = /\[\s*(?:[\w.]+\.)?DllImport(?:Attribute)?\s*\(/g;
const ENTRY_POINT = /\bEntryPoint\s*=\s*"([^"]*)"/;
// The declaration the attribute applies to: the first `extern` method after it (`extern <type> <name>(`).
const EXTERN_METHOD = /\bextern\s+[\w.<>[\]]+\s+(\w+)\s*\(/;

/** The attribute's argument text, from its opening parenthesis to the matching closing one. */
function attributeArguments(text: string, open: number): string {
  let depth = 0;
  for (let i = open; i < text.length; i += 1) {
    if (text[i] === '(') depth += 1;
    else if (text[i] === ')') {
      depth -= 1;
      if (depth === 0) return text.slice(open + 1, i);
    }
  }
  return text.slice(open + 1);
}

/** Every function a `DllImport` attribute in `text` declares: its `EntryPoint` when given, else the `extern` method
 *  name; an attribute with no `extern` method after it is reported as `<unresolved>`, which no allow-list holds. */
function declaredImports(text: string): string[] {
  const names: string[] = [];
  for (const match of text.matchAll(ATTRIBUTE)) {
    const open = match.index + match[0].length - 1;
    const args = attributeArguments(text, open);
    const entry = ENTRY_POINT.exec(args);
    const rest = text.slice(open + args.length + 2);
    const method = EXTERN_METHOD.exec(rest);
    names.push(entry?.[1] ?? method?.[1] ?? '<unresolved>');
  }
  return names;
}

/** The embedded C# source: the one `String.raw` constant every query script passes to `Add-Type`. */
function embeddedCSharp(text: string): string {
  const match = /const CSHARP_SOURCE = String\.raw`([\s\S]*?)`;/.exec(text);
  if (match?.[1] === undefined) throw new Error('win32-query.ts: no CSHARP_SOURCE constant');
  return match[1];
}

/** Constructs newer than C# 5 (plan 3.6): interpolated strings, null-conditional access, `=>` (expression-bodied
 *  members; lambdas are refused too, the C# uses `delegate` anonymous methods) and `nameof`. */
function newerThanCSharp5(source: string): string[] {
  const found: string[] = [];
  if (source.includes('$"')) found.push('$"');
  if (source.includes('?.')) found.push('?.');
  if (source.includes('=>')) found.push('=>');
  if (/\bnameof\s*\(/.test(source)) found.push('nameof(');
  return found;
}

const fileText = fs.readFileSync(QUERY_FILE, 'utf8');

describe('win32-query.ts DllImport allow-list (plan 3.6, FR-063)', () => {
  it('the declared imports are exactly the twelve read-only entry points', () => {
    const declared = declaredImports(fileText);
    expect([...declared].sort()).toEqual(ALLOWED);
    expect(new Set(declared).size).toBe(declared.length);
  });

  it('a planted copy with one more import is caught by the same collector', () => {
    const planted = fileText.replace(
      'public static extern',
      '[DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr a, int x, int y, int w, int c, uint f);\n  public static extern',
    );
    expect(planted).not.toBe(fileText);
    const declared = declaredImports(planted);
    expect(declared).toContain('SetWindowPos');
    expect([...declared].sort()).not.toEqual(ALLOWED);
  });

  it('the collector reads an EntryPoint, a qualified attribute and a second attribute in the brackets', () => {
    const entry = `[DllImport("user32.dll", EntryPoint = "ShowWindow")] public static extern bool Harmless(IntPtr h, int c);`;
    expect(declaredImports(entry)).toEqual(['ShowWindow']);
    const qualified = `[System.Runtime.InteropServices.DllImportAttribute("user32.dll")]\n static extern IntPtr SetFocus(IntPtr h);`;
    expect(declaredImports(qualified)).toEqual(['SetFocus']);
    const nested = `[DllImport("user32.dll", CharSet = CharSet.Unicode), PreserveSig] public static extern int MoveWindow(IntPtr h);`;
    expect(declaredImports(nested)).toEqual(['MoveWindow']);
    expect(declaredImports('[DllImport("user32.dll")] public int field;')).toEqual(['<unresolved>']);
  });

  it('the file passes one C# source to Add-Type', () => {
    expect(fileText.match(/Add-Type\b/g)?.length).toBe(1);
    expect(declaredImports(embeddedCSharp(fileText))).toHaveLength(ALLOWED.length);
  });

  it('the embedded C# holds no construct newer than C# 5', () => {
    expect(newerThanCSharp5(embeddedCSharp(fileText))).toEqual([]);
  });

  it("the C# 5 rule's own cases", () => {
    expect(newerThanCSharp5('string s = $"{x}";')).toEqual(['$"']);
    expect(newerThanCSharp5('int? n = o?.Length;')).toEqual(['?.']);
    expect(newerThanCSharp5('public int Width => 1;')).toEqual(['=>']);
    expect(newerThanCSharp5('string n = nameof(Width);')).toEqual(['nameof(']);
    expect(newerThanCSharp5('public int Width { get { return 1; } }')).toEqual([]);
  });
});
