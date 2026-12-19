// Read-only Windows queries: the editor window, the primary monitor, its DXGI output and the notification state
// (specs/krate-demo-phase9/plan.md section 3.6 and PD10; FR-023, FR-025, FR-026, FR-063). Every call goes through the
// injected `ToolRunner` (FR-016): one embedded Windows PowerShell 5.1 script per query, passed as `-EncodedCommand`
// (the route of `probes/capture/window-rect.mjs:13-49, 72-83`), the window title only in an environment variable.
// Read-only: the C# declares only the twelve entry points of plan 3.6 (pinned by capture-win32-imports.test.ts), and
// nothing here moves, sizes, shows, focuses or sends anything. The scripts are compiled and run only by the opt-in
// capture-win32.test.ts (T036); the gate cases answer through a fake runner.

import type { ToolRunner } from './seams.ts';
import type { NotificationState } from './types.ts';

export interface WindowMeasurement {
  readonly found: boolean;
  /** Top-level windows with exactly this title. */
  readonly matches: number;
  readonly client?: { readonly x: number; readonly y: number; readonly w: number; readonly h: number };
  readonly primary?: { readonly left: number; readonly top: number; readonly right: number; readonly bottom: number };
  readonly onPrimary?: boolean; readonly dxgiPrimaryOutput?: number | null; readonly dpi?: number;
}

const POWERSHELL = 'powershell.exe';
/** Plan section 6 item 4: PowerShell runs under a 30 s timeout. */
const QUERY_TIMEOUT_MS = 30_000;
const TITLE_VARIABLE = 'KRATE_DEMO_WINDOW_TITLE';

// C# 5 only (plan 3.6): no interpolated strings, no null-conditional access, no `=>`, no `nameof`.
// Win32: user32 (https://learn.microsoft.com/en-us/windows/win32/api/winuser/), MONITOR_DEFAULTTOPRIMARY 1 and
// MONITOR_DEFAULTTONEAREST 2, DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 (-4, as window-rect.mjs:32);
// shell32 SHQueryUserNotificationState (values 1 to 7, plan 3.6). DXGI (PD10): the COM interfaces in vtable order from
// Windows Kits 10.0.26100.0 shared/dxgi.h: IDXGIObject :324-346 (inherited, redeclared in each interface, as COM interop
// needs), IDXGIFactory :2101-2126, IDXGIFactory1 :2553-2562, IDXGIAdapter :1325-1338, IDXGIOutput :1503-1507;
// DXGI_OUTPUT_DESC :226-233; DXGI_ERROR_NOT_FOUND 0x887A0002 (winerror.h:59432). A slot declared and never called
// keeps the vtable order only.
const CSHARP_SOURCE = String.raw`
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;

public static class KrateDemoWin32Query {
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
  [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
  [StructLayout(LayoutKind.Sequential)] public struct MONITORINFO { public int cbSize; public RECT rcMonitor; public RECT rcWork; public uint dwFlags; }
  [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)] public struct DXGI_OUTPUT_DESC {
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string DeviceName;
    public RECT DesktopCoordinates; public int AttachedToDesktop; public int Rotation; public IntPtr Monitor;
  }
  public delegate bool EnumWindowsProc(IntPtr hwnd, IntPtr lParam);

  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumWindowsProc callback, IntPtr lParam);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr hwnd, StringBuilder text, int maxCount);
  // the class is IntPtr so a null class reaches FindWindowW as NULL (window-rect.mjs:22-23)
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindowW(IntPtr cls, string title);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr hwnd, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr hwnd, ref POINT p);
  [DllImport("user32.dll")] public static extern IntPtr MonitorFromWindow(IntPtr hwnd, uint flags);
  [DllImport("user32.dll")] public static extern IntPtr MonitorFromPoint(POINT pt, uint flags);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern bool GetMonitorInfoW(IntPtr monitor, ref MONITORINFO mi);
  [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr hwnd);
  [DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr context);
  [DllImport("dxgi.dll")] public static extern int CreateDXGIFactory1(ref Guid riid, [MarshalAs(UnmanagedType.Interface)] out IDXGIFactory1 factory);
  [DllImport("shell32.dll")] public static extern int SHQueryUserNotificationState(out int state);

  [ComImport, Guid("770aae78-f26f-4dba-a829-253c83d1b387"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  public interface IDXGIFactory1 {
    [PreserveSig] int SetPrivateData(ref Guid name, uint size, IntPtr data);
    [PreserveSig] int SetPrivateDataInterface(ref Guid name, IntPtr unknown);
    [PreserveSig] int GetPrivateData(ref Guid name, ref uint size, IntPtr data);
    [PreserveSig] int GetParent(ref Guid riid, out IntPtr parent);
    [PreserveSig] int EnumAdapters(uint index, out IDXGIAdapter adapter);
    [PreserveSig] int MakeWindowAssociation(IntPtr hwnd, uint flags);
    [PreserveSig] int GetWindowAssociation(out IntPtr hwnd);
    [PreserveSig] int CreateSwapChain(IntPtr device, IntPtr desc, out IntPtr swapChain);
    [PreserveSig] int CreateSoftwareAdapter(IntPtr module, out IntPtr adapter);
    [PreserveSig] int EnumAdapters1(uint index, out IntPtr adapter);
    [PreserveSig] int IsCurrent();
  }

  [ComImport, Guid("2411e7e1-12ac-4ccf-bd14-9798e8534dc0"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  public interface IDXGIAdapter {
    [PreserveSig] int SetPrivateData(ref Guid name, uint size, IntPtr data);
    [PreserveSig] int SetPrivateDataInterface(ref Guid name, IntPtr unknown);
    [PreserveSig] int GetPrivateData(ref Guid name, ref uint size, IntPtr data);
    [PreserveSig] int GetParent(ref Guid riid, out IntPtr parent);
    [PreserveSig] int EnumOutputs(uint index, out IDXGIOutput output);
    [PreserveSig] int GetDesc(IntPtr desc);
    [PreserveSig] int CheckInterfaceSupport(ref Guid name, out long umdVersion);
  }

  [ComImport, Guid("ae02eedb-c735-4690-8d52-5a8dc20213aa"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  public interface IDXGIOutput {
    [PreserveSig] int SetPrivateData(ref Guid name, uint size, IntPtr data);
    [PreserveSig] int SetPrivateDataInterface(ref Guid name, IntPtr unknown);
    [PreserveSig] int GetPrivateData(ref Guid name, ref uint size, IntPtr data);
    [PreserveSig] int GetParent(ref Guid riid, out IntPtr parent);
    [PreserveSig] int GetDesc(out DXGI_OUTPUT_DESC desc);
  }

  public sealed class WindowFacts {
    public bool Found; public int Matches;
    public int ClientX, ClientY, ClientW, ClientH;
    public int PrimaryLeft, PrimaryTop, PrimaryRight, PrimaryBottom;
    public bool WindowOnPrimaryMonitor; public uint Dpi;
  }

  public sealed class OutputFacts { public int Index; public string DeviceName; public int Width, Height; public bool Primary; }

  const uint MONITOR_DEFAULTTOPRIMARY = 1;
  const uint MONITOR_DEFAULTTONEAREST = 2;
  const int DXGI_ERROR_NOT_FOUND = unchecked((int)0x887A0002);

  static void Check(bool ok, string what) { if (!ok) throw new InvalidOperationException(what + " failed"); }
  static void CheckHr(int hr, string what) { if (hr < 0) throw new InvalidOperationException(what + " failed: 0x" + hr.ToString("X8")); }

  // Every rectangle in physical pixels (window-rect.mjs:7-8, 32).
  static void UsePhysicalPixels() { Check(SetThreadDpiAwarenessContext(new IntPtr(-4)) != IntPtr.Zero, "SetThreadDpiAwarenessContext"); }

  static IntPtr PrimaryMonitor() {
    IntPtr monitor = MonitorFromPoint(new POINT(), MONITOR_DEFAULTTOPRIMARY);
    Check(monitor != IntPtr.Zero, "MonitorFromPoint");
    return monitor;
  }

  static bool TitleIs(IntPtr hwnd, string title) {
    StringBuilder text = new StringBuilder(title.Length + 2);
    int length = GetWindowTextW(hwnd, text, text.Capacity);
    return length == title.Length && string.Equals(text.ToString(), title, StringComparison.Ordinal);
  }

  public static WindowFacts MeasureWindow(string title) {
    UsePhysicalPixels();
    WindowFacts facts = new WindowFacts();
    int count = 0;
    IntPtr first = IntPtr.Zero;
    EnumWindowsProc callback = delegate (IntPtr hwnd, IntPtr lParam) {
      if (TitleIs(hwnd, title)) { if (count == 0) first = hwnd; count++; }
      return true;
    };
    Check(EnumWindows(callback, IntPtr.Zero), "EnumWindows");
    GC.KeepAlive(callback);
    facts.Matches = count;
    IntPtr window = FindWindowW(IntPtr.Zero, title);
    if (window == IntPtr.Zero || !TitleIs(window, title)) window = first;  // FindWindowW ignores letter case
    if (window == IntPtr.Zero) return facts;
    RECT client;
    Check(GetClientRect(window, out client), "GetClientRect");
    POINT origin = new POINT();
    Check(ClientToScreen(window, ref origin), "ClientToScreen");
    IntPtr primary = PrimaryMonitor();
    MONITORINFO info = new MONITORINFO();
    info.cbSize = Marshal.SizeOf(typeof(MONITORINFO));
    Check(GetMonitorInfoW(primary, ref info), "GetMonitorInfoW");
    facts.Found = true;
    facts.ClientX = origin.X; facts.ClientY = origin.Y;
    facts.ClientW = client.Right - client.Left; facts.ClientH = client.Bottom - client.Top;
    facts.PrimaryLeft = info.rcMonitor.Left; facts.PrimaryTop = info.rcMonitor.Top;
    facts.PrimaryRight = info.rcMonitor.Right; facts.PrimaryBottom = info.rcMonitor.Bottom;
    facts.WindowOnPrimaryMonitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) == primary;
    facts.Dpi = GetDpiForWindow(window);
    return facts;
  }

  // Adapter 0, the default adapter ddagrab's NULL-device path uses (PD10), and its outputs in EnumOutputs order.
  public static OutputFacts[] Outputs() {
    UsePhysicalPixels();
    IntPtr primary = PrimaryMonitor();
    Guid iid = typeof(IDXGIFactory1).GUID;
    IDXGIFactory1 factory;
    CheckHr(CreateDXGIFactory1(ref iid, out factory), "CreateDXGIFactory1");
    List<OutputFacts> list = new List<OutputFacts>();
    IDXGIAdapter adapter = null;
    try {
      CheckHr(factory.EnumAdapters(0, out adapter), "IDXGIFactory::EnumAdapters(0)");
      for (uint i = 0; ; i++) {
        IDXGIOutput output;
        int hr = adapter.EnumOutputs(i, out output);
        if (hr == DXGI_ERROR_NOT_FOUND) break;
        CheckHr(hr, "IDXGIAdapter::EnumOutputs");
        try {
          DXGI_OUTPUT_DESC desc;
          CheckHr(output.GetDesc(out desc), "IDXGIOutput::GetDesc");
          OutputFacts facts = new OutputFacts();
          facts.Index = (int)i;
          facts.DeviceName = desc.DeviceName;
          facts.Width = desc.DesktopCoordinates.Right - desc.DesktopCoordinates.Left;
          facts.Height = desc.DesktopCoordinates.Bottom - desc.DesktopCoordinates.Top;
          facts.Primary = desc.Monitor == primary;
          list.Add(facts);
        } finally {
          Marshal.ReleaseComObject(output);
        }
      }
    } finally {
      if (adapter != null) Marshal.ReleaseComObject(adapter);
      Marshal.ReleaseComObject(factory);
    }
    return list.ToArray();
  }

  // The index of adapter 0's output whose monitor is MonitorFromPoint((0, 0), MONITOR_DEFAULTTOPRIMARY), else -1 (PD10).
  public static int PrimaryOutputIndex() {
    foreach (OutputFacts output in Outputs()) { if (output.Primary) return output.Index; }
    return -1;
  }

  public static int NotificationState() {
    int state;
    CheckHr(SHQueryUserNotificationState(out state), "SHQueryUserNotificationState");
    return state;
  }
}
`;

/** Every script starts here: terminating errors exit non-zero, then the one C# type is compiled. */
const PRELUDE = `$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
${CSHARP_SOURCE}
'@
`;

// The DXGI part of measureWindow: a failure leaves the output null (no such output, PD10: window_off_output).
const MEASURE_SCRIPT = `${PRELUDE}$m = [KrateDemoWin32Query]::MeasureWindow($env:${TITLE_VARIABLE})
if (-not $m.Found) { [ordered]@{ found = $false; matches = $m.Matches } | ConvertTo-Json -Compress; exit 0 }
$dxgi = $null
try { $i = [KrateDemoWin32Query]::PrimaryOutputIndex(); if ($i -ge 0) { $dxgi = $i } } catch { $dxgi = $null }
[ordered]@{
  found = $true
  matches = $m.Matches
  client = [ordered]@{ x = $m.ClientX; y = $m.ClientY; w = $m.ClientW; h = $m.ClientH }
  primary = [ordered]@{ left = $m.PrimaryLeft; top = $m.PrimaryTop; right = $m.PrimaryRight; bottom = $m.PrimaryBottom }
  windowOnPrimaryMonitor = $m.WindowOnPrimaryMonitor
  dpi = $m.Dpi
  dxgiPrimaryOutput = $dxgi
} | ConvertTo-Json -Compress -Depth 4
`;

const PRIMARY_OUTPUT_SCRIPT = `${PRELUDE}$i = [KrateDemoWin32Query]::PrimaryOutputIndex()
if ($i -ge 0) { [ordered]@{ index = $i } | ConvertTo-Json -Compress } else { '{"index":null}' }
`;

const NOTIFICATION_SCRIPT = `${PRELUDE}[ordered]@{ state = [KrateDemoWin32Query]::NotificationState() } | ConvertTo-Json -Compress
`;

// Each entry is serialised on its own and joined, so Windows PowerShell 5.1 never wraps a one-element or empty array.
const OUTPUTS_SCRIPT = `${PRELUDE}$items = @(foreach ($o in [KrateDemoWin32Query]::Outputs()) {
  [ordered]@{ index = $o.Index; deviceName = $o.DeviceName; width = $o.Width; height = $o.Height; primary = $o.Primary } | ConvertTo-Json -Compress
})
'{"outputs":[' + ($items -join ',') + ']}'
`;

/** One query: the script's single JSON object, or undefined for a failure, a timeout or unparsable output. */
async function runQuery(run: ToolRunner, env: NodeJS.ProcessEnv, script: string): Promise<unknown> {
  const encoded = Buffer.from(script, 'utf16le').toString('base64');
  const args = ['-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-EncodedCommand', encoded];
  try {
    const result = await run(POWERSHELL, args, { env, timeoutMs: QUERY_TIMEOUT_MS });
    if (result.status !== 0 || result.error !== undefined) return undefined;
    return JSON.parse(result.stdout.trim()) as unknown;
  } catch {
    return undefined;
  }
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function isInt(value: unknown): value is number {
  return Number.isInteger(value);
}

function ints<K extends string>(value: unknown, keys: readonly K[]): Record<K, number> | undefined {
  if (!isRecord(value)) return undefined;
  const out: Partial<Record<K, number>> = {};
  for (const key of keys) {
    const v = value[key];
    if (!isInt(v)) return undefined;
    out[key] = v;
  }
  return out as Record<K, number>;
}

const NOT_FOUND: WindowMeasurement = { found: false, matches: 0 };

export async function measureWindow(run: ToolRunner, env: NodeJS.ProcessEnv, title: string): Promise<WindowMeasurement> {
  const answer = await runQuery(run, { ...env, [TITLE_VARIABLE]: title }, MEASURE_SCRIPT);
  if (!isRecord(answer) || !isInt(answer.matches) || answer.matches < 0) return NOT_FOUND;
  if (answer.found === false) return { found: false, matches: answer.matches };
  const client = ints(answer.client, ['x', 'y', 'w', 'h'] as const);
  const primary = ints(answer.primary, ['left', 'top', 'right', 'bottom'] as const);
  const output = answer.dxgiPrimaryOutput;
  if (answer.found !== true || client === undefined || primary === undefined || !isInt(answer.dpi)
    || typeof answer.windowOnPrimaryMonitor !== 'boolean' || !(output === null || (isInt(output) && output >= 0))) {
    return NOT_FOUND;
  }
  // The rule of window-rect.mjs:57-66: the window's monitor is the primary one and its client area lies wholly on it.
  const onPrimary = answer.windowOnPrimaryMonitor && client.w > 0 && client.h > 0 && client.x >= primary.left
    && client.y >= primary.top && client.x + client.w <= primary.right && client.y + client.h <= primary.bottom;
  return { found: true, matches: answer.matches, client, primary, onPrimary, dxgiPrimaryOutput: output, dpi: answer.dpi };
}

/** PD10 alone: the index of adapter 0's output whose monitor is the primary one, or null. */
export async function primaryOutputIndex(run: ToolRunner, env: NodeJS.ProcessEnv): Promise<number | null> {
  const answer = await runQuery(run, env, PRIMARY_OUTPUT_SCRIPT);
  return isRecord(answer) && isInt(answer.index) && answer.index >= 0 ? answer.index : null;
}

/** `QUERY_USER_NOTIFICATION_STATE` 1 to 7 (plan 3.6). */
const NOTIFICATION_STATES: readonly NotificationState[] = [
  'QUNS_NOT_PRESENT',
  'QUNS_BUSY',
  'QUNS_RUNNING_D3D_FULL_SCREEN',
  'QUNS_PRESENTATION_MODE',
  'QUNS_ACCEPTS_NOTIFICATIONS',
  'QUNS_QUIET_TIME',
  'QUNS_APP',
];

/** A failure, a timeout or a value outside 1 to 7 is `unknown` (amendment A-10). */
export async function notificationState(run: ToolRunner, env: NodeJS.ProcessEnv): Promise<NotificationState> {
  const answer = await runQuery(run, env, NOTIFICATION_SCRIPT);
  if (!isRecord(answer) || !isInt(answer.state)) return 'unknown';
  return NOTIFICATION_STATES[answer.state - 1] ?? 'unknown';
}

/** The take log's form of a measurement: no x / y / monitor edges (DS9). */
export function measurementForLog(m: WindowMeasurement): Record<string, unknown> {
  const logged: Record<string, unknown> = { found: m.found, matches: m.matches };
  if (m.client !== undefined) {
    logged.width = m.client.w;
    logged.height = m.client.h;
  }
  if (m.dpi !== undefined) logged.dpi = m.dpi;
  if (m.onPrimary !== undefined) logged.onPrimary = m.onPrimary;
  if (m.dxgiPrimaryOutput !== undefined) logged.dxgiPrimaryOutput = m.dxgiPrimaryOutput;
  return logged;
}

/** Adapter 0's outputs, for the `outputs` take-log line of a failed region check (correction 9; no position). A failed
 *  query, or any malformed entry, gives an empty list. */
export async function listOutputs(
  run: ToolRunner,
  env: NodeJS.ProcessEnv,
): Promise<readonly { index: number; deviceName: string; width: number; height: number; primary: boolean }[]> {
  const answer = await runQuery(run, env, OUTPUTS_SCRIPT);
  if (!isRecord(answer) || !Array.isArray(answer.outputs)) return [];
  const outputs: { index: number; deviceName: string; width: number; height: number; primary: boolean }[] = [];
  for (const entry of answer.outputs as unknown[]) {
    const size = ints(entry, ['index', 'width', 'height'] as const);
    if (size === undefined || !isRecord(entry) || typeof entry.deviceName !== 'string'
      || typeof entry.primary !== 'boolean') {
      return [];
    }
    outputs.push({ index: size.index, deviceName: entry.deviceName, width: size.width, height: size.height,
      primary: entry.primary });
  }
  return outputs;
}
