// Tests for obs-client.mjs: the minimal obs-websocket 5 client (specs/krate-demo-phase1, T029; plan §3.6, FR-050, DS8).
// No OBS is needed: the client takes an injected WebSocketImpl and these tests drive a fake server side.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';

import { ObsClient, ObsRequestError, authString, encodeWindowField } from './obs-client.mjs';

// A stand-in for the WHATWG WebSocket: records what the client sends and lets the test emit server messages.
class FakeWebSocket {
  static instances = [];

  constructor(url) {
    this.url = url;
    this.sent = [];
    this.closed = false;
    this.listeners = new Map();
    FakeWebSocket.instances.push(this);
  }

  addEventListener(type, fn) {
    if (!this.listeners.has(type)) this.listeners.set(type, []);
    this.listeners.get(type).push(fn);
  }

  send(text) {
    this.sent.push(JSON.parse(text));
  }

  close() {
    this.closed = true;
  }

  emit(type, event) {
    for (const fn of this.listeners.get(type) ?? []) fn(event);
  }

  serverSends(message) {
    this.emit('message', { data: JSON.stringify(message) });
  }

  serverCloses(code, reason) {
    this.emit('close', { code, reason });
  }
}

function lastSocket() {
  return FakeWebSocket.instances[FakeWebSocket.instances.length - 1];
}

const b64sha256 = (s) => createHash('sha256').update(s).digest('base64');

// Connects with a Hello that asks for authentication, then answers Identified.
async function connected(password = 'pw') {
  const pending = ObsClient.connect('ws://127.0.0.1:4455', { password, WebSocketImpl: FakeWebSocket });
  const ws = lastSocket();
  ws.serverSends({ op: 0, d: { obsWebSocketVersion: '5.5.4', rpcVersion: 1, authentication: { challenge: 'c', salt: 's' } } });
  ws.serverSends({ op: 2, d: { negotiatedRpcVersion: 1 } });
  return { client: await pending, ws };
}

test('authString follows the protocol steps: base64(sha256(base64(sha256(password + salt)) + challenge))', () => {
  const secret = b64sha256('pw' + 's');
  const expected = b64sha256(secret + 'c');
  assert.equal(authString('pw', 's', 'c'), expected);
  // Computed once with node:crypto on 2026-12-13: secret = 'GsirwOA0xQNeI6R+OKG4dqnSYaNaNtp59Jw+H1m1lcU=',
  // authentication = 'xMPN4g9M0+1V8ZyBd8LT5TKpVDn9gISLBuOsmcvzsaU='.
  assert.equal(secret, 'GsirwOA0xQNeI6R+OKG4dqnSYaNaNtp59Jw+H1m1lcU=');
  assert.equal(authString('pw', 's', 'c'), 'xMPN4g9M0+1V8ZyBd8LT5TKpVDn9gISLBuOsmcvzsaU=');
});

test('encodeWindowField encodes # first, then :', () => {
  assert.equal(encodeWindowField('a#b:c'), 'a#22b#3Ac');
  assert.equal(encodeWindowField('plain'), 'plain');
});

test('identify: Hello with authentication gets Identify {rpcVersion 1, authString, Outputs}; Identified resolves', async () => {
  const pending = ObsClient.connect('ws://127.0.0.1:4455', { password: 'pw', WebSocketImpl: FakeWebSocket });
  const ws = lastSocket();
  assert.equal(ws.url, 'ws://127.0.0.1:4455');
  assert.equal(ws.sent.length, 0, 'nothing is sent before Hello');

  ws.serverSends({ op: 0, d: { obsWebSocketVersion: '5.5.4', rpcVersion: 1, authentication: { challenge: 'c', salt: 's' } } });
  assert.deepEqual(ws.sent, [
    { op: 1, d: { rpcVersion: 1, authentication: authString('pw', 's', 'c'), eventSubscriptions: 64 } },
  ]);

  ws.serverSends({ op: 2, d: { negotiatedRpcVersion: 1 } });
  const client = await pending;
  assert.ok(client instanceof ObsClient);
  client.close();
  assert.equal(ws.closed, true);
});

test('identify: the default password comes from KRATE_DEMO_OBS_PASSWORD', async () => {
  const saved = process.env.KRATE_DEMO_OBS_PASSWORD;
  process.env.KRATE_DEMO_OBS_PASSWORD = 'from-env';
  try {
    const pending = ObsClient.connect('ws://127.0.0.1:4455', { WebSocketImpl: FakeWebSocket });
    const ws = lastSocket();
    ws.serverSends({ op: 0, d: { rpcVersion: 1, authentication: { challenge: 'c', salt: 's' } } });
    assert.equal(ws.sent[0].d.authentication, authString('from-env', 's', 'c'));
    ws.serverSends({ op: 2, d: { negotiatedRpcVersion: 1 } });
    (await pending).close();
  } finally {
    if (saved === undefined) delete process.env.KRATE_DEMO_OBS_PASSWORD;
    else process.env.KRATE_DEMO_OBS_PASSWORD = saved;
  }
});

test('identify: a Hello without authentication sends no authentication field', async () => {
  const pending = ObsClient.connect('ws://127.0.0.1:4455', { password: undefined, WebSocketImpl: FakeWebSocket });
  const ws = lastSocket();
  ws.serverSends({ op: 0, d: { rpcVersion: 1 } });
  assert.deepEqual(ws.sent, [{ op: 1, d: { rpcVersion: 1, eventSubscriptions: 64 } }]);
  ws.serverSends({ op: 2, d: { negotiatedRpcVersion: 1 } });
  (await pending).close();
});

test('request ok: GetVersion resolves the responseData of its op 7', async () => {
  const { client, ws } = await connected();
  const pending = client.request('GetVersion');
  const req = ws.sent[ws.sent.length - 1];
  assert.equal(req.op, 6);
  assert.equal(req.d.requestType, 'GetVersion');
  assert.equal(typeof req.d.requestId, 'string');
  assert.deepEqual(req.d.requestData, {});

  const responseData = { obsVersion: '33.0.3', rpcVersion: 1 };
  ws.serverSends({
    op: 7,
    d: { requestType: 'GetVersion', requestId: req.d.requestId, requestStatus: { result: true, code: 100 }, responseData },
  });
  assert.deepEqual(await pending, responseData);
  client.close();
});

test('request error: requestStatus result false rejects ObsRequestError with its code and comment', async () => {
  const { client, ws } = await connected();
  const pending = client.request('GetInputSettings', { inputName: 'nope' });
  const req = ws.sent[ws.sent.length - 1];
  assert.deepEqual(req.d.requestData, { inputName: 'nope' });
  ws.serverSends({
    op: 7,
    d: {
      requestType: 'GetInputSettings',
      requestId: req.d.requestId,
      requestStatus: { result: false, code: 600, comment: 'x' },
    },
  });
  await assert.rejects(pending, (err) => {
    assert.ok(err instanceof ObsRequestError);
    assert.equal(err.code, 600);
    assert.equal(err.comment, 'x');
    return true;
  });
  client.close();
});

test('requests answered out of order each resolve their own response', async () => {
  const { client, ws } = await connected();
  const a = client.request('GetRecordDirectory');
  const idA = ws.sent[ws.sent.length - 1].d.requestId;
  const b = client.request('GetVideoSettings');
  const idB = ws.sent[ws.sent.length - 1].d.requestId;
  assert.notEqual(idA, idB);
  const ok = { result: true, code: 100 };
  ws.serverSends({ op: 7, d: { requestType: 'GetVideoSettings', requestId: idB, requestStatus: ok, responseData: { fpsNumerator: 60 } } });
  ws.serverSends({ op: 7, d: { requestType: 'GetRecordDirectory', requestId: idA, requestStatus: ok, responseData: { recordDirectory: 'F:/tmp' } } });
  assert.deepEqual(await a, { recordDirectory: 'F:/tmp' });
  assert.deepEqual(await b, { fpsNumerator: 60 });
  client.close();
});

test('event: on(RecordStateChanged) receives the eventData of an op 5 event', async () => {
  const { client, ws } = await connected();
  const got = [];
  client.on('RecordStateChanged', (data) => got.push(data));
  const eventData = { outputActive: true, outputState: 'OBS_WEBSOCKET_OUTPUT_STARTED', outputPath: 'F:/tmp/x.mkv' };
  ws.serverSends({ op: 5, d: { eventType: 'RecordStateChanged', eventIntent: 64, eventData } });
  ws.serverSends({ op: 5, d: { eventType: 'StreamStateChanged', eventIntent: 64, eventData: { outputActive: false } } });
  assert.deepEqual(got, [eventData]);
  client.close();
});

test('no Hello in 5 s: connect rejects with a timeout and closes the socket', async (t) => {
  t.mock.timers.enable({ apis: ['setTimeout'] });
  const pending = ObsClient.connect('ws://127.0.0.1:4455', { password: 'pw', WebSocketImpl: FakeWebSocket });
  const ws = lastSocket();
  let settled = false;
  pending.then(() => { settled = true; }, () => { settled = true; });
  t.mock.timers.tick(4999);
  await Promise.resolve();
  assert.equal(settled, false, 'still waiting at 4999 ms');
  assert.equal(ws.closed, false);
  t.mock.timers.tick(1);
  await assert.rejects(pending, /timeout/);
  assert.equal(ws.closed, true);
});

test('the password never appears in any thrown message', async (t) => {
  const secret = 'hunter2-Kr4te-secret';
  const messages = [];
  const capture = async (promise) => {
    try {
      await promise;
      assert.fail('expected a rejection');
    } catch (err) {
      messages.push(String(err && err.message), String(err && err.stack), String(err));
    }
  };

  // The server refuses the authentication by closing (WebSocketCloseCode::AuthenticationFailed 4009).
  {
    const pending = ObsClient.connect('ws://127.0.0.1:4455', { password: secret, WebSocketImpl: FakeWebSocket });
    const ws = lastSocket();
    ws.serverSends({ op: 0, d: { rpcVersion: 1, authentication: { challenge: 'c', salt: 's' } } });
    ws.serverCloses(4009, 'Authentication failed.');
    await capture(pending);
  }
  // A request error and a request cut off by the connection closing.
  {
    const { client, ws } = await connected(secret);
    const failing = client.request('GetVersion');
    const id = ws.sent[ws.sent.length - 1].d.requestId;
    ws.serverSends({ op: 7, d: { requestType: 'GetVersion', requestId: id, requestStatus: { result: false, code: 207, comment: 'not ready' } } });
    await capture(failing);
    const cut = client.request('GetVersion');
    ws.serverCloses(1006, '');
    await capture(cut);
  }
  // A Hello that asks for authentication when no password is set.
  {
    const pending = ObsClient.connect('ws://127.0.0.1:4455', { password: undefined, WebSocketImpl: FakeWebSocket });
    lastSocket().serverSends({ op: 0, d: { rpcVersion: 1, authentication: { challenge: 'c', salt: 's' } } });
    await capture(pending);
  }
  // A timeout.
  {
    t.mock.timers.enable({ apis: ['setTimeout'] });
    const pending = ObsClient.connect('ws://127.0.0.1:4455', { password: secret, WebSocketImpl: FakeWebSocket });
    t.mock.timers.tick(5000);
    await capture(pending);
  }

  assert.equal(messages.length, 15);
  for (const m of messages) assert.ok(!m.includes(secret), `password leaked into: ${m}`);
});
