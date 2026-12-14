// The capture rectangle for ddagrab's region (user ruling 2026-12-14, spec FR-052 "Ruling 2026-12-14"): the screen
// rectangle of a window's client area, found by its title the way OBS and gdigrab find a window, in physical pixels
// relative to the top-left corner of the monitor it is on. Probe-side only: the spike's window_info stays free of
// screen coordinates (plan.md §3 "window_info"; roadmap "Never screen coordinates" is about the host protocol, the
// demo file and the catalog). Windows only; reads window state, sends no input.
//
// Win32 calls (user32), made from Windows PowerShell 5.1 through Add-Type, on a thread set to
// DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 (-4) so every rectangle is in physical pixels:
//   FindWindowW, GetClientRect, ClientToScreen, MonitorFromWindow (MONITOR_DEFAULTTONEAREST = 2), GetMonitorInfoW,
//   GetDpiForWindow.
import { spawnSync } from 'node:child_process';

const PS_SCRIPT = String.raw`
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class KrateDemoWindowRect {
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
  [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
  [StructLayout(LayoutKind.Sequential)] public struct MONITORINFO { public int cbSize; public RECT rcMonitor; public RECT rcWork; public uint dwFlags; }
  // the class is IntPtr so PowerShell cannot turn a $null class into "" (which matches no window)
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindowW(IntPtr cls, string title);
  [DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr ctx);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr hwnd, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr hwnd, ref POINT p);
  [DllImport("user32.dll")] public static extern IntPtr MonitorFromWindow(IntPtr hwnd, uint flags);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern bool GetMonitorInfoW(IntPtr mon, ref MONITORINFO mi);
  [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr hwnd);
}
'@
[void][KrateDemoWindowRect]::SetThreadDpiAwarenessContext([IntPtr]::new(-4))
$hwnd = [KrateDemoWindowRect]::FindWindowW([IntPtr]::Zero, $env:KRATE_DEMO_WINDOW_TITLE)
if ($hwnd -eq [IntPtr]::Zero) { '{"found":false}'; exit 0 }
$r = New-Object KrateDemoWindowRect+RECT
[void][KrateDemoWindowRect]::GetClientRect($hwnd, [ref]$r)
$p = New-Object KrateDemoWindowRect+POINT
[void][KrateDemoWindowRect]::ClientToScreen($hwnd, [ref]$p)
$mon = [KrateDemoWindowRect]::MonitorFromWindow($hwnd, 2)
$mi = New-Object KrateDemoWindowRect+MONITORINFO
$mi.cbSize = [System.Runtime.InteropServices.Marshal]::SizeOf($mi)
[void][KrateDemoWindowRect]::GetMonitorInfoW($mon, [ref]$mi)
[ordered]@{
  found = $true
  client = [ordered]@{ x = $p.X; y = $p.Y; w = $r.Right - $r.Left; h = $r.Bottom - $r.Top }
  monitor = [ordered]@{ left = $mi.rcMonitor.Left; top = $mi.rcMonitor.Top; right = $mi.rcMonitor.Right; bottom = $mi.rcMonitor.Bottom; primary = (($mi.dwFlags -band 1) -eq 1) }
  dpi = [KrateDemoWindowRect]::GetDpiForWindow($hwnd)
} | ConvertTo-Json -Compress
`;

/**
 * The ddagrab region for a window measurement (pure). The window's client area must lie wholly on the primary monitor,
 * which ddagrab output 0 records in the lane.
 * @param {{found: boolean, client?: {x,y,w,h}, monitor?: {left,top,right,bottom,primary}, dpi?: number}} info
 * @returns {{x: number, y: number, w: number, h: number}} relative to the monitor's top-left corner
 */
export function regionOnMonitor(info) {
  if (!info || info.found !== true) throw new Error('window-rect: no window with that title');
  const { client: c, monitor: m } = info;
  if (!m.primary) throw new Error('window-rect: the window is not on the primary monitor (ddagrab output 0)');
  const x = c.x - m.left;
  const y = c.y - m.top;
  const inside = c.w > 0 && c.h > 0 && x >= 0 && y >= 0 && c.x + c.w <= m.right && c.y + c.h <= m.bottom;
  if (!inside) throw new Error(`window-rect: the client area ${JSON.stringify(c)} is not wholly on its monitor ${JSON.stringify(m)}`);
  return { x, y, w: c.w, h: c.h };
}

/**
 * Measures the window titled `title` (Windows only).
 * @returns {{found: boolean, client?: object, monitor?: object, dpi?: number}} the raw measurement
 */
export function measureWindow(title) {
  if (process.platform !== 'win32') throw new Error('window-rect: Windows only');
  const encoded = Buffer.from(PS_SCRIPT, 'utf16le').toString('base64');
  const r = spawnSync('powershell.exe', ['-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-EncodedCommand', encoded], {
    env: { ...process.env, KRATE_DEMO_WINDOW_TITLE: title },
    encoding: 'utf8',
    timeout: 30_000,
    windowsHide: true,
  });
  if (r.error) throw new Error(`window-rect: powershell failed to start: ${r.error.message}`);
  if (r.status !== 0) throw new Error(`window-rect: powershell exit ${r.status}: ${(r.stderr || '').trim()}`);
  return JSON.parse(r.stdout.trim());
}
