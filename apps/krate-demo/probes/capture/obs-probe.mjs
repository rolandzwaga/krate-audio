// OBS window-capture probe (specs/krate-demo-phase1, T043; plan §3.6 "`capture/obs-probe.mjs`" steps 1 to 10 and
// "Setting requests only inside the probe profile"; spec FR-050, FR-051, FR-054, FR-055, DS8; SC-022). Probe code,
// never shipped. Run only by the user's lanes L2 and L4 (specs/krate-demo-phase1/evidence/lanes.md); an agent never
// connects it to a recorder.
//
// Exports:
// - obsNotRunningCase({ url }): the "recorder not running" edge case; the connect must fail within 5 s.
// - obsCapture({ window: {title, className, exe}, recordDir, minSeconds, during, log, prompt }): steps 1 to 8, then
//   awaits during(ctx) (the lane uploads its change series and asks the FR-055 questions there), then steps 9 and 10.
//   It returns the record; it never prompts by itself (L4 runs hands-off).
//
// Isolation (DS8): every request that changes a profile or scene-collection setting goes through inProbeProfile(),
// which first sends GetProfileList and refuses (records the reason, sends nothing) unless the current profile is
// "krate-demo-probe". That holds in the restore too. The single exception is RemoveProfile "krate-demo-probe", sent
// after the switch back to the user's profile. The restore writes no setting.
//
// The websocket password is read only by obs-client.mjs, from KRATE_DEMO_OBS_PASSWORD; it never passes through here.
//
// External facts (obs-websocket 5, rpcVersion 1,
// https://raw.githubusercontent.com/obsproject/obs-websocket/master/docs/generated/protocol.md, read 2026-12-13):
// - CreateProfile "Creates a new profile, switching to it in the process"; RemoveProfile "If the current profile is
//   chosen, it will change to a different profile first" (so it is sent only once the user's profile is current).
// - CreateProfile returns before the profile exists: RequestHandler_Config.cpp calls obs_frontend_create_profile and
//   returns Success, and OBSStudioAPI.cpp queues OBSBasic::CreateNewProfile with QMetaObject::invokeMethod (default
//   connection, so queued from the websocket thread). SetCurrentProfile answers ResourceNotFound (600) for a name not
//   in the list, and succeeds without queueing anything when the name is already current (obs-websocket master and
//   obs-studio master frontend/OBSStudioAPI.cpp, read 2026-12-13). Lane L2's first run stopped on exactly that 600,
//   so step 3 waits until GetProfileList lists the probe profile before it switches.
// - CreateSceneCollection and SetCurrentSceneCollection switch and "block until the collection has finished changing".
//   There is no request that removes a scene collection, so "krate-demo-probe" stays behind and is named in the record.
// - CreateInput {sceneName, inputName, inputKind, inputSettings} -> {inputUuid, sceneItemId}; GetSceneItemTransform
//   {sceneName, sceneItemId} -> {sceneItemTransform}; StopRecord -> {outputPath}; GetRecordStatus -> {outputActive,
//   outputPaused, outputTimecode, outputDuration, outputBytes}; RecordStateChanged {outputActive, outputState,
//   outputPath}; GetStats {renderSkippedFrames, renderTotalFrames, outputSkippedFrames, outputTotalFrames, ...}.
// OBS window_capture (https://raw.githubusercontent.com/obsproject/obs-studio/master/plugins/win-capture/window-capture.c,
// read 2026-12-13): id "window_capture" (line 829); method enum 0 auto, 1 BitBlt, 2 WGC (lines 66-69); wc_width /
// wc_height return 0 while no window is captured (lines 411-428), which is how this probe reads "the capture failed".
// The `window` setting is title:class:exe, each field encoded (libobs/util/windows/window-helpers.c,
// ms_build_window_strings; obs-client.mjs encodeWindowField).
import { mkdirSync } from 'node:fs';
import { setTimeout as sleep } from 'node:timers/promises';

import { ObsClient, ObsRequestError, encodeWindowField } from './obs-client.mjs';

const DEFAULT_URL = 'ws://127.0.0.1:4455';
const PROBE = 'krate-demo-probe';
const INPUT_NAME = 'krate-demo-spike-window';
const WINDOW_KIND = 'window_capture';
const METHOD_BITBLT = 1;
const METHOD_WGC = 2;

const NOT_RUNNING_BOUND_MS = 5000; // FR-050 edge case: fails within 5 s (ObsClient.connect's default timeout).
const CAPTURE_SETTLE_MS = 3000; // a capture that reports no source size within this time counts as failed
const CAPTURE_POLL_MS = 250;
const RECORD_START_TIMEOUT_MS = 15000;
const RECORD_STOP_TIMEOUT_MS = 30000;
const PROFILE_WAIT_MS = 10_000; // steps 3 and 6: the longest wait for a queued profile switch or input removal
const VIDEO = Object.freeze({ fpsNumerator: 60, fpsDenominator: 1, baseWidth: 1920, baseHeight: 1080, outputWidth: 1920, outputHeight: 1080 });
const VIDEO_KEYS = Object.keys(VIDEO);

const now = () => process.hrtime.bigint();
const msBetween = (a, b) => Number(b - a) / 1e6;

/** A stop of the probe with its reason; recorded as `abortReason`. */
class ProbeAbort extends Error {}

function errorEntry(step, requestType, error) {
  if (error instanceof ObsRequestError) return { step, requestType, code: error.code, comment: error.comment ?? null };
  return { step, requestType, message: error instanceof Error ? error.message : String(error) };
}

/** The "recorder not running" case (FR-050 edge case, spec edge-case table): connect must fail within 5 s. */
/**
 * SC-022 "the probe profile removed": RemoveProfile is answered before the removal shows in GetProfileList (L2 read
 * the probe profile right after it, results.md P1-14), so this re-reads GetProfileList every `intervalMs` until
 * `profile` is no longer listed or `timeoutMs` has passed. -> { confirmed, reads, waitedMs, lastList }
 */
export async function waitUntilProfileGone(req, {
  step, profile, timeoutMs = PROFILE_WAIT_MS, intervalMs = 250, sleepFn = sleep, nowMs = () => Date.now(),
}) {
  const start = nowMs();
  let reads = 0;
  for (;;) {
    const lastList = await req(step, 'GetProfileList');
    reads += 1;
    if (!lastList.profiles.includes(profile)) return { confirmed: true, reads, waitedMs: nowMs() - start, lastList };
    if (nowMs() - start >= timeoutMs) return { confirmed: false, reads, waitedMs: nowMs() - start, lastList };
    await sleepFn(intervalMs);
  }
}

export async function obsNotRunningCase({ url = DEFAULT_URL } = {}) {
  const t0 = now();
  try {
    const client = await ObsClient.connect(url);
    const elapsedMs = msBetween(t0, now());
    client.close();
    return { url, connected: true, error: null, elapsedMs, boundMs: NOT_RUNNING_BOUND_MS, pass: false };
  } catch (error) {
    const elapsedMs = msBetween(t0, now());
    return {
      url,
      connected: false,
      error: error instanceof Error ? error.message : String(error),
      elapsedMs,
      boundMs: NOT_RUNNING_BOUND_MS,
      pass: elapsedMs <= NOT_RUNNING_BOUND_MS,
    };
  }
}

/** Steps 1 to 10 of plan §3.6 on the running OBS; returns the record (JSON-safe: hrtime values are decimal ns strings). */
export async function obsCapture({
  window: target,
  recordDir,
  minSeconds = 60,
  during = async () => {},
  log = (line) => console.log(line),
  prompt,
} = {}) {
  for (const key of ['title', 'className', 'exe']) {
    if (!target || typeof target[key] !== 'string' || target[key] === '') {
      throw new TypeError(`obsCapture: window.${key} must be a non-empty string`);
    }
  }
  if (typeof recordDir !== 'string' || recordDir === '') throw new TypeError('obsCapture: recordDir must be a non-empty string');
  if (typeof during !== 'function') throw new TypeError('obsCapture: during must be a function');

  const record = {
    ok: false,
    abortReason: null,
    versions: null,
    isolation: {
      before: null,
      after: null,
      profilePreexisted: false,
      collectionPreexisted: false,
      scenePreexisted: false,
      inputReplaced: false,
      profileCheck: null,
      restore: [],
      removedProfile: false,
      restoredProfile: null,
      restoredCollection: null,
      videoSettingsEqual: null,
      recordDirectoryEqual: null,
      leftoverCollection: null,
    },
    settingRefusals: [],
    probeSettings: null,
    inputKinds: null,
    windowKind: null,
    windowSetting: null,
    sceneItemId: null,
    captureAttempts: [],
    captureMethod: null,
    transform: null,
    statsStart: null,
    statsStop: null,
    t_send: null,
    t_active: null,
    startDelayMs: null,
    recordEvents: [],
    outputPath: null,
    stopEvent: null,
    recordStatus: null,
    stoppedOnError: false,
    errors: [],
  };

  let client;
  try {
    client = await ObsClient.connect(DEFAULT_URL);
  } catch (error) {
    record.errors.push(errorEntry('connect', null, error));
    record.abortReason = `connect: ${error instanceof Error ? error.message : String(error)}`;
    return record;
  }

  const req = async (step, requestType, requestData = {}) => {
    try {
      return await client.request(requestType, requestData);
    } catch (error) {
      record.errors.push(errorEntry(step, requestType, error));
      throw error;
    }
  };

  // The only path for a setting request (plan §3.6, DS8).
  const inProbeProfile = async (step, fn) => {
    const list = await req(step, 'GetProfileList');
    if (list.currentProfileName !== PROBE) {
      const reason = `${step}: the current profile is "${list.currentProfileName}", not "${PROBE}"; no setting request sent (DS8)`;
      record.settingRefusals.push({ step, currentProfileName: list.currentProfileName, reason });
      throw new ProbeAbort(reason);
    }
    return fn();
  };

  // RecordStateChanged: every event is recorded with its arrival time; waiters match on it.
  const waiters = new Set();
  client.on('RecordStateChanged', (d) => {
    const event = { t: now(), outputActive: d.outputActive === true, outputState: d.outputState ?? null, outputPath: d.outputPath ?? null };
    record.recordEvents.push({ ...event, t: String(event.t) });
    for (const w of waiters) {
      if (w.match(event)) {
        waiters.delete(w);
        w.resolve(event);
      }
    }
  });
  const waitForRecordState = (outputActive, timeoutMs, what) => {
    let waiter;
    const promise = new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        waiters.delete(waiter);
        reject(new ProbeAbort(`${what}: no RecordStateChanged{outputActive:${outputActive}} within ${timeoutMs} ms`));
      }, timeoutMs);
      waiter = {
        match: (e) => e.outputActive === outputActive,
        resolve: (e) => {
          clearTimeout(timer);
          resolve(e);
        },
      };
      waiters.add(waiter);
    });
    promise.catch(() => {}); // awaited later; never an unhandled rejection if the request before it fails
    return promise;
  };

  const snapshot = async (step) => ({
    profiles: await req(step, 'GetProfileList'),
    sceneCollections: await req(step, 'GetSceneCollectionList'),
    recordDirectory: (await req(step, 'GetRecordDirectory')).recordDirectory,
    videoSettings: await req(step, 'GetVideoSettings'),
  });

  // Step 6's settle: poll the item's transform until the source reports a size (window-capture.c wc_width / wc_height).
  const settle = async (method) => {
    const t0 = now();
    let transform = null;
    for (;;) {
      transform = (await req('6-settle', 'GetSceneItemTransform', { sceneName: PROBE, sceneItemId: record.sceneItemId })).sceneItemTransform ?? {};
      const ok = transform.sourceWidth > 0 && transform.sourceHeight > 0;
      const elapsedMs = msBetween(t0, now());
      if (ok || elapsedMs >= CAPTURE_SETTLE_MS) {
        return { method, ok, elapsedMs, sourceWidth: transform.sourceWidth ?? null, sourceHeight: transform.sourceHeight ?? null };
      }
      await sleep(CAPTURE_POLL_MS);
    }
  };

  let userProfile = null;
  let userCollection = null;
  let profileSwitched = false;
  let collectionSwitched = false;
  let startSent = false;

  try {
    // 1. Versions.
    const version = await req('1', 'GetVersion');
    record.versions = {
      obsVersion: version.obsVersion,
      obsWebSocketVersion: version.obsWebSocketVersion,
      rpcVersion: version.rpcVersion,
      platform: version.platform,
      platformDescription: version.platformDescription,
    };
    log(`obs-probe: OBS ${version.obsVersion}, obs-websocket ${version.obsWebSocketVersion}, rpc ${version.rpcVersion}`);

    // 2. Isolation snapshot of the user's profile and collection.
    record.isolation.before = await snapshot('2');
    userProfile = record.isolation.before.profiles.currentProfileName;
    userCollection = record.isolation.before.sceneCollections.currentSceneCollectionName;
    if (userProfile === PROBE || userCollection === PROBE) {
      throw new ProbeAbort(`2: the current profile or scene collection is already "${PROBE}"; switch OBS to your own first (DS8)`);
    }

    // 3. The probe profile. A "krate-demo-probe" profile already listed was left by an earlier probe run.
    if (record.isolation.before.profiles.profiles.includes(PROBE)) {
      record.isolation.profilePreexisted = true;
    } else {
      await req('3', 'CreateProfile', { profileName: PROBE }); // switches to it (protocol.md)
    }
    profileSwitched = true;
    // CreateProfile is queued in OBS (see the external facts above): wait until the profile is listed.
    const waitStart = Date.now();
    for (;;) {
      const list = await req('3-wait', 'GetProfileList');
      if (list.profiles.includes(PROBE)) break;
      if (Date.now() - waitStart > PROFILE_WAIT_MS) {
        throw new ProbeAbort(`3: "${PROBE}" not listed ${PROFILE_WAIT_MS} ms after CreateProfile`);
      }
      await new Promise((resolve) => setTimeout(resolve, 100));
    }
    record.isolation.profileListedAfterMs = Date.now() - waitStart;
    await req('3', 'SetCurrentProfile', { profileName: PROBE });
    // SetCurrentProfile may be queued too: wait until the probe profile is current before any setting request.
    for (;;) {
      const list = await req('3-wait', 'GetProfileList');
      if (list.currentProfileName === PROBE) break;
      if (Date.now() - waitStart > PROFILE_WAIT_MS) {
        throw new ProbeAbort(`3: "${PROBE}" not current ${PROFILE_WAIT_MS} ms after CreateProfile`);
      }
      await new Promise((resolve) => setTimeout(resolve, 100));
    }
    await inProbeProfile('3-check', async () => {
      record.isolation.profileCheck = `current profile is "${PROBE}"`;
    });
    log(`obs-probe: profile "${PROBE}" is current`);

    // 4. The probe scene collection and scene. A listed "krate-demo-probe" collection was left by an earlier run.
    collectionSwitched = true;
    if (record.isolation.before.sceneCollections.sceneCollections.includes(PROBE)) {
      record.isolation.collectionPreexisted = true;
      await inProbeProfile('4', () => req('4', 'SetCurrentSceneCollection', { sceneCollectionName: PROBE }));
    } else {
      await inProbeProfile('4', () => req('4', 'CreateSceneCollection', { sceneCollectionName: PROBE }));
    }
    const scenes = await req('4', 'GetSceneList');
    if ((scenes.scenes ?? []).some((s) => s.sceneName === PROBE)) {
      record.isolation.scenePreexisted = true;
    } else {
      await inProbeProfile('4', () => req('4', 'CreateScene', { sceneName: PROBE }));
    }
    await inProbeProfile('4', () => req('4', 'SetCurrentProgramScene', { sceneName: PROBE }));

    // 5. Canvas, output and record directory, inside the probe profile only.
    await inProbeProfile('5', () => req('5', 'SetVideoSettings', { ...VIDEO }));
    mkdirSync(recordDir, { recursive: true });
    await inProbeProfile('5', () => req('5', 'SetRecordDirectory', { recordDirectory: recordDir }));
    record.probeSettings = {
      videoSettings: await req('5', 'GetVideoSettings'),
      recordDirectory: (await req('5', 'GetRecordDirectory')).recordDirectory,
    };

    // 6. The window capture input; its kind is discovered, never assumed (FR-050 item 1).
    record.inputKinds = (await req('6', 'GetInputKindList')).inputKinds ?? [];
    if (!record.inputKinds.includes(WINDOW_KIND)) {
      throw new ProbeAbort(`6: GetInputKindList has no "${WINDOW_KIND}" kind (FR-050 item 1 fails)`);
    }
    record.windowKind = WINDOW_KIND;
    const inputs = (await req('6', 'GetInputList')).inputs ?? [];
    if (inputs.some((i) => i.inputName === INPUT_NAME)) {
      record.isolation.inputReplaced = true; // left by an earlier run in the probe's own collection
      await inProbeProfile('6', () => req('6', 'RemoveInput', { inputName: INPUT_NAME }));
      // OBS releases a removed source in the background: CreateInput right after RemoveInput answered 601
      // ("A source already exists by that input name") in lane L4's first run. Wait until the name is gone.
      const removeStart = Date.now();
      for (;;) {
        const left = (await req('6-wait', 'GetInputList')).inputs ?? [];
        if (!left.some((i) => i.inputName === INPUT_NAME)) break;
        if (Date.now() - removeStart > PROFILE_WAIT_MS) {
          throw new ProbeAbort(`6: "${INPUT_NAME}" still listed ${PROFILE_WAIT_MS} ms after RemoveInput`);
        }
        await new Promise((resolve) => setTimeout(resolve, 100));
      }
      record.isolation.inputGoneAfterMs = Date.now() - removeStart;
    }
    record.windowSetting = [target.title, target.className, target.exe].map(encodeWindowField).join(':');
    const created = await inProbeProfile('6', () =>
      req('6', 'CreateInput', {
        sceneName: PROBE,
        inputName: INPUT_NAME,
        inputKind: WINDOW_KIND,
        inputSettings: { window: record.windowSetting, method: METHOD_WGC, cursor: false, client_area: true },
      }),
    );
    record.sceneItemId = created.sceneItemId;
    const wgc = await settle(METHOD_WGC);
    record.captureAttempts.push(wgc);
    record.captureMethod = METHOD_WGC;
    if (!wgc.ok) {
      // WGC failed: BitBlt once (expected to miss DirectComposition content, PD6); both results are recorded.
      await inProbeProfile('6', () => req('6', 'SetInputSettings', { inputName: INPUT_NAME, inputSettings: { method: METHOD_BITBLT } }));
      const bitblt = await settle(METHOD_BITBLT);
      record.captureAttempts.push(bitblt);
      record.captureMethod = METHOD_BITBLT;
    }
    log(`obs-probe: capture attempts ${JSON.stringify(record.captureAttempts)}`);

    // 7. The transform, for the rect mapping (FR-035).
    record.transform = (await req('7', 'GetSceneItemTransform', { sceneName: PROBE, sceneItemId: record.sceneItemId })).sceneItemTransform ?? null;

    // 8. Start (FR-051, FR-054 origin).
    record.statsStart = await req('8', 'GetStats');
    const started = waitForRecordState(true, RECORD_START_TIMEOUT_MS, '8');
    const tSend = now();
    record.t_send = String(tSend);
    startSent = true;
    await req('8', 'StartRecord');
    const activeEvent = await started;
    record.t_active = String(activeEvent.t);
    record.startDelayMs = msBetween(tSend, activeEvent.t);
    log(`obs-probe: recording, StartRecord -> outputActive ${record.startDelayMs.toFixed(3)} ms`);

    // 9. The lane's change series and FR-055 prompts, at least minSeconds of recording, then stop.
    await during({
      t_send: record.t_send,
      t_active: record.t_active,
      sceneItemId: record.sceneItemId,
      transform: record.transform,
      recordDir,
      log,
      prompt,
    });
    const remainingMs = minSeconds * 1000 - msBetween(activeEvent.t, now());
    if (remainingMs > 0) await sleep(remainingMs);
    record.statsStop = await req('9', 'GetStats');
    const stopped = waitForRecordState(false, RECORD_STOP_TIMEOUT_MS, '9');
    record.outputPath = (await req('9', 'StopRecord')).outputPath ?? null;
    startSent = false;
    try {
      const stopEvent = await stopped;
      record.stopEvent = { ...stopEvent, t: String(stopEvent.t) };
    } catch (error) {
      record.errors.push(errorEntry('9', 'RecordStateChanged', error));
    }
    record.recordStatus = await req('9', 'GetRecordStatus');
    log(`obs-probe: stopped, ${record.outputPath}`);
    record.ok = true;
  } catch (error) {
    record.abortReason = error instanceof Error ? error.message : String(error);
    log(`obs-probe: stopped early: ${record.abortReason}`);
  } finally {
    await restore();
    client.close();
  }
  if (record.abortReason !== null) record.ok = false;
  return record;

  // 10. Restore. Writes no setting: the switches back run inside the probe profile, RemoveProfile runs after them.
  async function restore() {
    const step = (name, outcome) => record.isolation.restore.push({ step: name, ...outcome });
    if (record.isolation.before === null) return; // nothing was changed

    if (startSent) {
      // Edge case: a request failed while recording; stop the active recording.
      try {
        const status = await req('10-stop', 'GetRecordStatus');
        if (status.outputActive) {
          const stopped = waitForRecordState(false, RECORD_STOP_TIMEOUT_MS, '10-stop');
          record.outputPath = (await req('10-stop', 'StopRecord')).outputPath ?? null;
          record.stoppedOnError = true;
          await stopped.catch((error) => record.errors.push(errorEntry('10-stop', 'RecordStateChanged', error)));
        }
        step('stop-recording', { ok: true, wasActive: status.outputActive === true });
      } catch (error) {
        step('stop-recording', { ok: false, error: error instanceof Error ? error.message : String(error) });
      }
    }

    if (collectionSwitched) {
      try {
        await inProbeProfile('10-collection', () => req('10-collection', 'SetCurrentSceneCollection', { sceneCollectionName: userCollection }));
        step('collection', { ok: true, sceneCollectionName: userCollection });
      } catch (error) {
        step('collection', { ok: false, error: error instanceof Error ? error.message : String(error) });
      }
    }
    if (profileSwitched) {
      try {
        await inProbeProfile('10-profile', () => req('10-profile', 'SetCurrentProfile', { profileName: userProfile }));
        step('profile', { ok: true, profileName: userProfile });
      } catch (error) {
        step('profile', { ok: false, error: error instanceof Error ? error.message : String(error) });
      }
    }

    // The single exception to inProbeProfile (DS8): remove the probe's own profile once the user's is current again.
    // Only after a switch to the probe profile: never when step 2 stopped because the user's own profile is "krate-demo-probe".
    if (profileSwitched) {
      try {
        const list = await req('10-remove', 'GetProfileList');
        if (list.currentProfileName !== userProfile) {
          step('remove-profile', { ok: false, reason: `the current profile is "${list.currentProfileName}", not the user's "${userProfile}"; not removed` });
        } else if (list.profiles.includes(PROBE)) {
          await req('10-remove', 'RemoveProfile', { profileName: PROBE });
          // Removed only once a re-read profile list no longer names it (SC-022); the list read is recorded.
          const gone = await waitUntilProfileGone(req, { step: '10-remove', profile: PROBE });
          record.isolation.removedProfile = gone.confirmed;
          record.isolation.profileListAfterRemove = gone.lastList;
          step('remove-profile', { ok: gone.confirmed, reads: gone.reads, waitedMs: gone.waitedMs });
        } else {
          step('remove-profile', { ok: true, reason: `no "${PROBE}" profile listed` });
        }
      } catch (error) {
        step('remove-profile', { ok: false, error: error instanceof Error ? error.message : String(error) });
      }
    }

    // Re-read the user's settings and compare with step 2 (SC-022).
    try {
      const after = await snapshot('10-after');
      const before = record.isolation.before;
      record.isolation.after = after;
      record.isolation.restoredProfile = after.profiles.currentProfileName === userProfile;
      record.isolation.restoredCollection = after.sceneCollections.currentSceneCollectionName === userCollection;
      record.isolation.videoSettingsEqual = VIDEO_KEYS.every((k) => before.videoSettings[k] === after.videoSettings[k]);
      record.isolation.recordDirectoryEqual = before.recordDirectory === after.recordDirectory;
      record.isolation.leftoverCollection = after.sceneCollections.sceneCollections.includes(PROBE) ? PROBE : null;
    } catch (error) {
      step('after-snapshot', { ok: false, error: error instanceof Error ? error.message : String(error) });
    }
  }
}
