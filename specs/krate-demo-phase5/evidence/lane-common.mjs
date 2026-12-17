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

// One pwsh process that warms the NetTCPIP cmdlets, prints READY, reads the PID from stdin, then prints one JSON line per
// period: { t, alive, tcp: [...], udp: [...], errors: [...] }. "No matching object" (ObjectNotFound) is an empty table;
// any other error is reported, so a sampler that cannot read the tables never reads as "no sockets".
function samplerScript(periodMs) {
  return `
$ErrorActionPreference = 'Continue'
$ProgressPreference = 'SilentlyContinue'
Get-NetTCPConnection -OwningProcess 0 -ErrorAction SilentlyContinue | Out-Null
Get-NetUDPEndpoint -OwningProcess 0 -ErrorAction SilentlyContinue | Out-Null
[Console]::Out.WriteLine('READY'); [Console]::Out.Flush()
$target = [int]([Console]::In.ReadLine())
while ($true) {
  $t = [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
  $errs = @()
  $tcpErr = $null; $udpErr = $null
  $tcp = @(Get-NetTCPConnection -OwningProcess $target -ErrorAction SilentlyContinue -ErrorVariable tcpErr | ForEach-Object {
    [ordered]@{ localAddress = [string]$_.LocalAddress; localPort = [int]$_.LocalPort; remoteAddress = [string]$_.RemoteAddress; remotePort = [int]$_.RemotePort; state = [string]$_.State } })
  $udp = @(Get-NetUDPEndpoint -OwningProcess $target -ErrorAction SilentlyContinue -ErrorVariable udpErr | ForEach-Object {
    [ordered]@{ localAddress = [string]$_.LocalAddress; localPort = [int]$_.LocalPort } })
  foreach ($e in @($tcpErr) + @($udpErr)) { if ($e -and [string]$e.CategoryInfo.Category -ne 'ObjectNotFound') { $errs += [string]$e } }
  $alive = [bool](Get-Process -Id $target -ErrorAction SilentlyContinue)
  $line = ConvertTo-Json -Compress -Depth 5 ([ordered]@{ t = $t; alive = $alive; tcp = $tcp; udp = $udp; errors = $errs })
  [Console]::Out.WriteLine($line); [Console]::Out.Flush()
  Start-Sleep -Milliseconds ${Math.max(1, Math.round(periodMs))}
}
`;
}

// Starts the sampler and resolves once it is warm: { setPid(pid), stop() }. stop() resolves the result object.
function startSampler(periodMs) {
  const encoded = Buffer.from(samplerScript(periodMs), 'utf16le').toString('base64');
  const child = spawn('pwsh', ['-NoProfile', '-NonInteractive', '-EncodedCommand', encoded], {
    windowsHide: true, stdio: ['pipe', 'pipe', 'pipe'],
  });
  const samples = [];
  const errors = [];
  let pid = null;
  let pidAt = null;
  let buffer = '';
  let stderr = '';
  let exited = false;
  const exitedPromise = new Promise((resolve) => child.once('close', () => { exited = true; resolve(); }));
  return new Promise((resolve) => {
    let ready = false;
    const api = {
      setPid(p) { pid = p; pidAt = Date.now(); child.stdin.write(`${p}\n`); },
      async stop() {
        if (!exited) child.kill();
        await exitedPromise;
        if (stderr.trim() !== '') errors.push(`stderr: ${stderr.trim()}`);
        const rows = samples.flatMap(nonLoopbackRows);
        for (const s of samples) for (const e of s.errors ?? []) errors.push(`t=${s.t}: ${e}`);
        const live = samples.filter((s) => s.alive);
        const gaps = samples.slice(1).map((s, i) => s.t - samples[i].t);
        return {
          pid,
          periodMs,
          samples,
          samplesWhileAlive: live.length,
          firstSampleAfterSpawnMs: samples.length && pidAt !== null ? samples[0].t - pidAt : null,
          measuredIntervalMs: gaps.length ? { mean: gaps.reduce((a, b) => a + b, 0) / gaps.length, max: Math.max(...gaps) } : null,
          nonLoopbackRows: rows.length,
          nonLoopback: rows,
          errors,
        };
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

// Samples pid's TCP connections and UDP endpoints every periodMs until until() is true. Resolves { pid, periodMs,
// samples, samplesWhileAlive, firstSampleAfterSpawnMs, measuredIntervalMs, nonLoopbackRows (the count),
// nonLoopback (the rows), errors }. A lane fails on nonLoopbackRows > 0 or any error.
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
