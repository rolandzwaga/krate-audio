// Shared helpers of the Krate Demo Phase 5 lane scripts (specs/krate-demo-phase5 tasks.md T019, plan §10 "Shared
// helpers in lane-common.mjs"). Exports only, no CLI; the exports are frozen for T020 (lane W5) and T021 (lane T5).
// Node built-ins plus the named repo modules only: specs/krate-demo-phase3/evidence/lane-common.mjs (busyMachine,
// requireTool) and specs/krate-demo-phase3/evidence/system-listing.mjs (spawned). Reads no stdin, asks nothing, opens
// no socket (tasks.md G5 rule 4); the socket sampler only reads the OS connection tables through PowerShell.
import { spawn, spawnSync } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

// Phase 3's machine-busy check and tool check (specs/krate-demo-phase3/evidence/lane-common.mjs:32, :67).
export { busyMachine, requireTool } from '../../krate-demo-phase3/evidence/lane-common.mjs';

export const REPO_ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..', '..');
export const PHASE_TREE = 'build/krate-demo-probes';
export const RECORDS_DIR = 'specs/krate-demo-phase5/evidence/records';

const SYSTEM_LISTING = 'specs/krate-demo-phase3/evidence/system-listing.mjs';
const START_RECORD = `${RECORDS_DIR}/start.md`;
// The two cache entries that make the phase tree install nothing (cmake/KratePlugin.cmake; plan §10 row P5 "cache
// lines 988 / 991 checked first").
const INSTALL_LINES = ['VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF', 'VSTWORK_INSTALL_PRESETS:BOOL=OFF'];

const abs = (p) => path.resolve(REPO_ROOT, p);

// SHA-256 (hex) of the bytes on disk.
export function sha256File(file) {
  return crypto.createHash('sha256').update(fs.readFileSync(abs(file))).digest('hex');
}

// Pretty JSON with a trailing newline; creates the parent directory.
export function writeJson(file, obj) {
  const target = abs(file);
  fs.mkdirSync(path.dirname(target), { recursive: true });
  fs.writeFileSync(target, `${JSON.stringify(obj, null, 2)}\n`);
}

// The HEAD commit (full hash); throws when git cannot answer.
export function headCommit() {
  const r = spawnSync('git', ['rev-parse', 'HEAD'], { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true });
  const hash = (r.stdout ?? '').trim();
  if (r.error || r.status !== 0 || !/^[0-9a-f]{40}$/.test(hash)) throw new Error('git rev-parse HEAD failed');
  return hash;
}

// The phase base written by T001 into records/start.md (`## Phase base: <hash>`); throws when absent.
export function phaseBase() {
  const text = fs.readFileSync(abs(START_RECORD), 'utf8');
  const m = /Phase base:\s*`?([0-9a-f]{7,40})`?/.exec(text);
  if (!m) throw new Error(`${START_RECORD}: no "Phase base:" line`);
  return m[1];
}

function systemListing(args) {
  const r = spawnSync(process.execPath, [abs(SYSTEM_LISTING), ...args], {
    cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true, timeout: 600_000, maxBuffer: 64 << 20,
  });
  return { code: r.status, error: r.error ? r.error.message : null, stdout: r.stdout ?? '', stderr: r.stderr ?? '' };
}

// The SC-027 listing (path, size, mtime, SHA-256 of the system VST3 folders, %PROGRAMDATA%\Krate Audio, the real
// %APPDATA%\Krate Audio and Documents\Krate Audio) written to outFile; returns { file, code, error, stdout, stderr }.
export function listing(outFile) {
  const file = abs(outFile);
  return { file, ...systemListing(['--out', file]) };
}

// system-listing.mjs --compare: identical only when it exits 0 and prints exactly `identical`; lines = its stdout lines
// (the differing paths otherwise).
export function compareListings(a, b) {
  const r = systemListing(['--compare', abs(a), abs(b)]);
  const lines = r.stdout.split(/\r?\n/).filter((l) => l.trim() !== '');
  if (r.stderr.trim() !== '') lines.push(...r.stderr.split(/\r?\n/).filter((l) => l.trim() !== '').map((l) => `stderr: ${l}`));
  return { identical: r.code === 0 && lines.length === 1 && lines[0].trim() === 'identical', lines };
}

// Both install lines present in the CMake cache, else throws; returns their 1-based line numbers.
export function checkInstallsOff(cacheFile) {
  const file = abs(cacheFile);
  if (!fs.existsSync(file)) throw new Error(`${cacheFile} missing (the phase tree is not configured)`);
  const lines = fs.readFileSync(file, 'utf8').split(/\r?\n/);
  const found = {};
  for (const want of INSTALL_LINES) {
    const index = lines.findIndex((l) => l.trim() === want);
    if (index < 0) throw new Error(`${cacheFile}: line "${want}" missing (the build would install into the system)`);
    found[want] = index + 1;
  }
  return found;
}

// ---- socket sampling (SC-028's method, plan §10 rows P5 / W5) --------------------------------------------------------

const isLoopback = (a) => a === '::1' || /^127\./.test(a) || /^::ffff:127\./.test(a);
const isUnspecified = (a) => a === '0.0.0.0' || a === '::';

// A TCP row is loopback only when its local address is loopback and its remote address is loopback or unspecified (a
// listener); a UDP endpoint only when its local address is loopback. Everything else counts.
function nonLoopbackRows(sample) {
  const rows = [];
  for (const r of sample.tcp) {
    const local = String(r.localAddress).toLowerCase();
    const remote = String(r.remoteAddress).toLowerCase();
    if (!isLoopback(local) || !(isLoopback(remote) || isUnspecified(remote))) rows.push({ kind: 'tcp', t: sample.t, ...r });
  }
  for (const r of sample.udp) {
    if (!isLoopback(String(r.localAddress).toLowerCase())) rows.push({ kind: 'udp', t: sample.t, ...r });
  }
  return rows;
}

// SC-028: no two samples of a process's tables more than periodMs (100 ms) apart. The Get-NetTCPConnection +
// Get-NetUDPEndpoint pair (CIM) cost about 190 ms in one warm pwsh, about 275 ms in each of six at once and about
// 850 ms in each of eight while a lane case ran (records/remediate-e2.md; lane W5's 2026-12-18 record read 449 and
// 462 ms intervals, and its load stretched two ddagrab captures past the adapter's 2 s heartbeat bar). Spec B-16:
// the lane reads the same tables through the Win32 owner-PID API the cmdlets and netstat -ano sit on,
// GetExtendedTcpTable (TCP_TABLE_OWNER_PID_ALL) and GetExtendedUdpTable (UDP_TABLE_OWNER_PID), IPv4 and IPv6, in one
// pwsh process: one read of all four tables costs well under 1 ms, so one sampler keeps absolute deadlines
// SCHEDULE_FRACTION * periodMs apart (50 ms for 100) and a late read never moves a later deadline. The result states
// the bar, the schedule and the measured intervals between consecutive samples while the process was alive.
const SAMPLERS = 1;
const SCHEDULE_FRACTION = 0.5;

// The C# reader (Add-Type): Run(pid, t0, scheduleMs) prints one JSON line per deadline:
// { t, alive, tcp: [{ localAddress, localPort, remoteAddress, remotePort, state }], udp: [{ localAddress, localPort }],
// errors: [...] }. A table read that fails is an error, never an empty table. Row layouts: iphlpapi MIB_TCPROW_OWNER_PID
// (24 bytes), MIB_TCP6ROW_OWNER_PID (56), MIB_UDPROW_OWNER_PID (12), MIB_UDP6ROW_OWNER_PID (28), each table led by a
// DWORD count; ports are in network byte order in the low 16 bits.
const SAMPLER_CSHARP = `
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Net;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
public static class KrateLaneSockets {
  [DllImport("iphlpapi.dll")] static extern uint GetExtendedTcpTable(IntPtr table, ref int size, bool order, int af, int cls, uint reserved);
  [DllImport("iphlpapi.dll")] static extern uint GetExtendedUdpTable(IntPtr table, ref int size, bool order, int af, int cls, uint reserved);
  static readonly string[] States = { "", "Closed", "Listen", "SynSent", "SynReceived", "Established", "FinWait1",
    "FinWait2", "CloseWait", "Closing", "LastAck", "TimeWait", "DeleteTCB" };
  static byte[] Read(bool tcp, int af, List<string> errors) {
    int size = 0;
    for (int attempt = 0; attempt < 8; ++attempt) {
      IntPtr buf = size > 0 ? Marshal.AllocHGlobal(size) : IntPtr.Zero;
      try {
        uint rc = tcp ? GetExtendedTcpTable(buf, ref size, false, af, 5, 0) : GetExtendedUdpTable(buf, ref size, false, af, 1, 0);
        if (rc == 0 && buf != IntPtr.Zero) { byte[] data = new byte[size]; Marshal.Copy(buf, data, 0, size); return data; }
        if (rc != 122 && rc != 0) { errors.Add((tcp ? "GetExtendedTcpTable" : "GetExtendedUdpTable") + " af " + af + ": error " + rc); return null; }
      } finally { if (buf != IntPtr.Zero) Marshal.FreeHGlobal(buf); }
    }
    errors.Add((tcp ? "GetExtendedTcpTable" : "GetExtendedUdpTable") + " af " + af + ": buffer kept growing");
    return null;
  }
  static uint U32(byte[] d, int o) { return BitConverter.ToUInt32(d, o); }
  static int Port(byte[] d, int o) { return (d[o] << 8) | d[o + 1]; }
  static string V4(byte[] d, int o) { return new IPAddress(new byte[] { d[o], d[o + 1], d[o + 2], d[o + 3] }).ToString(); }
  static string V6(byte[] d, int o) { byte[] a = new byte[16]; Array.Copy(d, o, a, 0, 16); return new IPAddress(a).ToString(); }
  static string State(uint s) { return s < States.Length ? States[s] : s.ToString(); }
  static void Tcp(StringBuilder sb, ref bool first, string local, int lport, string remote, int rport, string state) {
    if (!first) sb.Append(','); first = false;
    sb.Append("{\\"localAddress\\":\\"").Append(local).Append("\\",\\"localPort\\":").Append(lport)
      .Append(",\\"remoteAddress\\":\\"").Append(remote).Append("\\",\\"remotePort\\":").Append(rport)
      .Append(",\\"state\\":\\"").Append(state).Append("\\"}");
  }
  static void Udp(StringBuilder sb, ref bool first, string local, int lport) {
    if (!first) sb.Append(','); first = false;
    sb.Append("{\\"localAddress\\":\\"").Append(local).Append("\\",\\"localPort\\":").Append(lport).Append('}');
  }
  public static string Sample(uint pid, bool alive, long t) {
    var errors = new List<string>();
    var sb = new StringBuilder();
    sb.Append("{\\"t\\":").Append(t).Append(",\\"alive\\":").Append(alive ? "true" : "false").Append(",\\"tcp\\":[");
    bool first = true;
    byte[] d = Read(true, 2, errors);
    if (d != null) for (int i = 0, n = (int)U32(d, 0); i < n; ++i) { int o = 4 + i * 24; if (U32(d, o + 20) == pid)
      Tcp(sb, ref first, V4(d, o + 4), Port(d, o + 8), V4(d, o + 12), Port(d, o + 16), State(U32(d, o))); }
    d = Read(true, 23, errors);
    if (d != null) for (int i = 0, n = (int)U32(d, 0); i < n; ++i) { int o = 4 + i * 56; if (U32(d, o + 52) == pid)
      Tcp(sb, ref first, V6(d, o), Port(d, o + 20), V6(d, o + 24), Port(d, o + 44), State(U32(d, o + 48))); }
    sb.Append("],\\"udp\\":[");
    first = true;
    d = Read(false, 2, errors);
    if (d != null) for (int i = 0, n = (int)U32(d, 0); i < n; ++i) { int o = 4 + i * 12; if (U32(d, o + 8) == pid)
      Udp(sb, ref first, V4(d, o), Port(d, o + 4)); }
    d = Read(false, 23, errors);
    if (d != null) for (int i = 0, n = (int)U32(d, 0); i < n; ++i) { int o = 4 + i * 28; if (U32(d, o + 24) == pid)
      Udp(sb, ref first, V6(d, o), Port(d, o + 20)); }
    sb.Append("],\\"errors\\":[");
    for (int i = 0; i < errors.Count; ++i) { if (i > 0) sb.Append(','); sb.Append('"').Append(errors[i]).Append('"'); }
    sb.Append("]}");
    return sb.ToString();
  }
  public static void Run(uint pid, long t0, int scheduleMs) {
    Process proc = null;
    try { proc = Process.GetProcessById((int)pid); } catch (ArgumentException) { }
    long next = t0;
    while (true) {
      long wait = next - DateTimeOffset.UtcNow.ToUnixTimeMilliseconds();
      if (wait > 0) Thread.Sleep((int)wait);
      next += scheduleMs;
      long t = DateTimeOffset.UtcNow.ToUnixTimeMilliseconds();
      bool alive = proc != null && !proc.HasExited;
      Console.Out.WriteLine(Sample(pid, alive, t));
      Console.Out.Flush();
    }
  }
}
`;

// One pwsh process that compiles the reader, warms it with one read of every table, prints READY, reads
// "<pid> <t0 ms since the epoch>" from stdin, then samples on deadlines t0 + phase * scheduleMs + j * SAMPLERS *
// scheduleMs until it is killed.
function samplerScript(phase, scheduleMs) {
  const csharp = Buffer.from(SAMPLER_CSHARP, 'utf8').toString('base64');
  return `
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
Add-Type -TypeDefinition ([Text.Encoding]::UTF8.GetString([Convert]::FromBase64String('${csharp}')))
[KrateLaneSockets]::Sample(0, $false, 0) | Out-Null
[Console]::Out.WriteLine('READY'); [Console]::Out.Flush()
$start = ([Console]::In.ReadLine()).Trim().Split(' ')
[KrateLaneSockets]::Run([uint32]$start[0], [long]$start[1] + ${phase * scheduleMs}, ${SAMPLERS * scheduleMs})
`;
}

// One sampler process; resolves once it is warm: { start(line), stop() }. stop() resolves { samples, errors }.
function spawnSamplerProcess(script) {
  const encoded = Buffer.from(script, 'utf16le').toString('base64');
  const child = spawn('pwsh', ['-NoProfile', '-NonInteractive', '-EncodedCommand', encoded], {
    windowsHide: true, stdio: ['pipe', 'pipe', 'pipe'],
  });
  const samples = [];
  const errors = [];
  let buffer = '';
  let stderr = '';
  let exited = false;
  const exitedPromise = new Promise((resolve) => child.once('close', () => { exited = true; resolve(); }));
  return new Promise((resolve) => {
    let ready = false;
    const api = {
      start(line) { child.stdin.write(`${line}\n`); },
      async stop() {
        if (!exited) child.kill();
        await exitedPromise;
        if (stderr.trim() !== '') errors.push(`stderr: ${stderr.trim()}`);
        return { samples, errors };
      },
    };
    child.stdout.setEncoding('utf8');
    child.stdout.on('data', (chunk) => {
      buffer += chunk;
      let nl;
      while ((nl = buffer.indexOf('\n')) >= 0) {
        const line = buffer.slice(0, nl).trim();
        buffer = buffer.slice(nl + 1);
        if (line === '') continue;
        if (!ready && line === 'READY') { ready = true; resolve(api); continue; }
        try {
          const s = JSON.parse(line);
          samples.push({ t: s.t, alive: s.alive, tcp: s.tcp ?? [], udp: s.udp ?? [], errors: s.errors ?? [] });
        } catch {
          errors.push(`unparsed sampler line: ${line}`);
        }
      }
    });
    child.stderr.setEncoding('utf8');
    child.stderr.on('data', (chunk) => { stderr += chunk; });
    child.once('error', (err) => { errors.push(`pwsh: ${err.message}`); if (!ready) { ready = true; resolve(api); } });
    exitedPromise.then(() => { if (!ready) { ready = true; errors.push('pwsh exited before READY'); resolve(api); } });
  });
}

// Starts the SAMPLERS processes and resolves once all are warm, so a caller starts it BEFORE spawning the process it
// watches: { setPid(pid), stop() }. setPid starts the deadlines at once. stop() resolves { pid, periodMs (the bar),
// scheduleMs, samplers, samples (merged, by time), samplesWhileAlive, firstSampleAfterSpawnMs, measuredIntervalMs
// ({ min, median, mean, max } between consecutive samples while alive), intervalsOverPeriod, nonLoopbackRows (the
// count), nonLoopback (the rows), errors }. A lane fails on samplesWhileAlive 0, intervalsOverPeriod > 0,
// nonLoopbackRows > 0 or any error.
export async function startSampler(periodMs) {
  const scheduleMs = Math.max(1, Math.floor(periodMs * SCHEDULE_FRACTION));
  const processes = await Promise.all(
    Array.from({ length: SAMPLERS }, (_, phase) => spawnSamplerProcess(samplerScript(phase, scheduleMs))));
  let pid = null;
  let pidAt = null;
  return {
    setPid(p) {
      pid = p;
      pidAt = Date.now();
      for (const proc of processes) proc.start(`${p} ${pidAt}`);
    },
    async stop() {
      const parts = await Promise.all(processes.map((proc) => proc.stop()));
      const samples = parts.flatMap((part) => part.samples).sort((a, b) => a.t - b.t);
      const errors = parts.flatMap((part) => part.errors);
      const rows = samples.flatMap(nonLoopbackRows);
      for (const s of samples) for (const e of s.errors ?? []) errors.push(`t=${s.t}: ${e}`);
      const live = samples.filter((s) => s.alive);
      const gaps = live.slice(1).map((s, i) => s.t - live[i].t);
      const sorted = [...gaps].sort((a, b) => a - b);
      return {
        pid,
        periodMs,
        scheduleMs,
        samplers: SAMPLERS,
        samples,
        samplesWhileAlive: live.length,
        firstSampleAfterSpawnMs: samples.length && pidAt !== null ? samples[0].t - pidAt : null,
        measuredIntervalMs: gaps.length
          ? { min: sorted[0], median: sorted[Math.floor(sorted.length / 2)],
            mean: gaps.reduce((a, b) => a + b, 0) / gaps.length, max: sorted[sorted.length - 1] }
          : null,
        intervalsOverPeriod: gaps.filter((g) => g > periodMs).length,
        nonLoopbackRows: rows.length,
        nonLoopback: rows,
        errors,
      };
    },
  };
}

// Samples pid's TCP connections and UDP endpoints until until() is true (startSampler's result). The samplers warm
// before the first read, so a process watched from its spawn needs startSampler itself.
export async function sampleSockets(pid, { periodMs = 100, until }) {
  if (typeof until !== 'function') throw new Error('sampleSockets: until() missing');
  const sampler = await startSampler(periodMs);
  sampler.setPid(pid);
  while (!until()) await new Promise((r) => setTimeout(r, periodMs));
  return sampler.stop();
}

// ---- one Catch2 case by name --------------------------------------------------------------------------------------

// Spawns `<exe> "<caseName>"` (no shell; one case per run) with process.env plus env, writes its stdout and stderr to
// logFile, and resolves { code, log, logFile, signal, timedOut, wallMs, pid, oneCasePassed, sockets }. log is the
// output text. oneCasePassed: exit 0 and Catch2's summary counts exactly one test case (a case that did not run is a
// fail). opts.socketPeriodMs (optional) samples the exe's sockets from its first instant (the sampler is warmed before
// the spawn); sockets is then sampleSockets' result, else null. opts.timeoutMs is a hang guard, not a timing bar.
export async function runCaseByName(exe, caseName, env, logFile, { socketPeriodMs = null, timeoutMs = 30 * 60_000 } = {}) {
  const sampler = socketPeriodMs ? await startSampler(socketPeriodMs) : null;
  const target = abs(logFile);
  fs.mkdirSync(path.dirname(target), { recursive: true });
  const t0 = Date.now();
  let log = '';
  const result = await new Promise((resolve) => {
    const child = spawn(abs(exe), [caseName], {
      cwd: REPO_ROOT, windowsHide: true, env: { ...process.env, ...env }, stdio: ['ignore', 'pipe', 'pipe'],
    });
    if (sampler && child.pid !== undefined) sampler.setPid(child.pid);
    child.stdout.setEncoding('utf8');
    child.stderr.setEncoding('utf8');
    child.stdout.on('data', (c) => { log += c; });
    child.stderr.on('data', (c) => { log += c; });
    let timedOut = false;
    const guard = setTimeout(() => { timedOut = true; child.kill(); }, timeoutMs);
    const finish = (code, signal, error) => {
      clearTimeout(guard);
      resolve({ code, signal, error, timedOut, pid: child.pid ?? null });
    };
    child.once('error', (err) => finish(null, null, err.message));
    child.once('close', (code, signal) => finish(code, signal, null));
  });
  const sockets = sampler ? await sampler.stop() : null;
  if (result.error) log += `\n[lane] spawn error: ${result.error}\n`;
  fs.writeFileSync(target, log);
  const oneCasePassed = result.code === 0
    && log.split(/\r?\n/).some((l) => /^All tests passed \(\d+ assertions? in 1 test case\)/.test(l.trim()));
  return { ...result, log, logFile: target, wallMs: Date.now() - t0, oneCasePassed, sockets };
}
