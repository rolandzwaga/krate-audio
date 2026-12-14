// Minimal obs-websocket 5 client for the capture probes (specs/krate-demo-phase1, T029; plan §3.6 `ObsClient`, FR-050,
// DS8). Node built-ins only: the global WebSocket (Node v24; stable since v22.4.0,
// https://nodejs.org/docs/latest-v24.x/api/globals.html#websocket) and node:crypto.
//
// Protocol: obs-websocket 5.x (tags up to 5.7.6), rpcVersion 1, JSON over text frames (the default encoding),
// https://raw.githubusercontent.com/obsproject/obs-websocket/master/docs/generated/protocol.md (read 2026-12-13):
// - OpCodes: Hello 0, Identify 1, Identified 2, Event 5, Request 6, RequestResponse 7.
// - The server sends Hello at once; an `authentication` object in it means a password is required, answered by
//   base64(sha256(base64(sha256(password + salt)) + challenge)) in Identify; a wrong one closes with 4009.
// - eventSubscriptions: Outputs = 1 << 6 (RecordStateChanged lives there).
// - RequestResponse carries requestStatus {result, code, comment?}; result false is a failure (e.g. 600
//   ResourceNotFound, 207 NotReady).
//
// The password defaults to process.env.KRATE_DEMO_OBS_PASSWORD. It is never logged, never written, and never put in an
// error message (DS8).
import { createHash } from 'node:crypto';

const OP_HELLO = 0;
const OP_IDENTIFY = 1;
const OP_IDENTIFIED = 2;
const OP_EVENT = 5;
const OP_REQUEST = 6;
const OP_REQUEST_RESPONSE = 7;

const RPC_VERSION = 1;
const EVENT_SUBSCRIPTION_OUTPUTS = 1 << 6;

const b64sha256 = (text) => createHash('sha256').update(text).digest('base64');

/** The obs-websocket authentication string for a Hello's salt and challenge. */
export function authString(password, salt, challenge) {
  return b64sha256(b64sha256(password + salt) + challenge);
}

/**
 * Encodes one field of an OBS window-capture `window` string (`title:class:exe`): '#' -> '#22' first, then ':' -> '#3A',
 * as libobs does (https://raw.githubusercontent.com/obsproject/obs-studio/master/libobs/util/windows/window-helpers.c,
 * `encode_dstr`; plan §1.2).
 */
export function encodeWindowField(s) {
  return s.replaceAll('#', '#22').replaceAll(':', '#3A');
}

/** A request whose requestStatus.result was false. */
export class ObsRequestError extends Error {
  constructor(requestType, code, comment) {
    super(`OBS request ${requestType} failed: code ${code}${comment ? ` (${comment})` : ''}`);
    this.name = 'ObsRequestError';
    this.requestType = requestType;
    this.code = code;
    this.comment = comment;
  }
}

function closeText(event) {
  const code = event && event.code !== undefined ? event.code : 'unknown';
  const reason = event && event.reason ? ` ${event.reason}` : '';
  return `code ${code}${reason}`;
}

export class ObsClient {
  #ws;
  #nextRequestId = 1;
  #pending = new Map(); // requestId -> { requestType, resolve, reject }
  #handlers = new Map(); // eventType -> Set<fn>
  #closed = false;

  constructor(ws) {
    this.#ws = ws;
  }

  /**
   * Opens the connection, answers Hello with Identify and resolves once Identified arrives. Rejects within timeoutMs
   * when no Identified comes (OBS not running, no Hello), when the server closes first, or when it asks for a password
   * and none is set.
   */
  static async connect(
    url = 'ws://127.0.0.1:4455',
    { password = process.env.KRATE_DEMO_OBS_PASSWORD, timeoutMs = 5000, WebSocketImpl = globalThis.WebSocket } = {},
  ) {
    const ws = new WebSocketImpl(url);
    const client = new ObsClient(ws);
    return new Promise((resolve, reject) => {
      let identified = false;
      let settled = false;
      const fail = (message) => {
        if (settled) return;
        settled = true;
        clearTimeout(timer);
        client.#closed = true;
        ws.close();
        reject(new Error(message));
      };
      const timer = setTimeout(() => fail(`OBS connect timeout: no Identified from ${url} within ${timeoutMs} ms`), timeoutMs);

      ws.addEventListener('message', (event) => {
        let message;
        try {
          message = JSON.parse(String(event.data));
        } catch {
          fail(`OBS sent a message that is not JSON (${url})`);
          return;
        }
        if (settled && !identified) return;
        if (!identified && message.op === OP_HELLO) {
          const d = { rpcVersion: RPC_VERSION };
          const auth = message.d && message.d.authentication;
          if (auth) {
            if (!password) {
              fail('OBS asks for a password: set KRATE_DEMO_OBS_PASSWORD');
              return;
            }
            d.authentication = authString(password, auth.salt, auth.challenge);
          }
          d.eventSubscriptions = EVENT_SUBSCRIPTION_OUTPUTS;
          ws.send(JSON.stringify({ op: OP_IDENTIFY, d }));
        } else if (!identified && message.op === OP_IDENTIFIED) {
          identified = true;
          settled = true;
          clearTimeout(timer);
          resolve(client);
        } else if (identified) {
          client.#dispatch(message);
        }
      });
      ws.addEventListener('close', (event) => {
        if (!identified) fail(`OBS closed the connection before Identified (${closeText(event)})`);
        else client.#onClosed(event);
      });
      ws.addEventListener('error', () => fail(`OBS connection to ${url} failed`));
    });
  }

  /** Sends one request; resolves its responseData ({} when absent), rejects ObsRequestError on a failed status. */
  request(requestType, requestData = {}) {
    if (this.#closed) return Promise.reject(new Error(`OBS request ${requestType}: the connection is closed`));
    const requestId = String(this.#nextRequestId++);
    return new Promise((resolve, reject) => {
      this.#pending.set(requestId, { requestType, resolve, reject });
      this.#ws.send(JSON.stringify({ op: OP_REQUEST, d: { requestType, requestId, requestData } }));
    });
  }

  /** Calls fn(eventData) for every event of eventType (subscribed: the Outputs category). */
  on(eventType, fn) {
    if (!this.#handlers.has(eventType)) this.#handlers.set(eventType, new Set());
    this.#handlers.get(eventType).add(fn);
  }

  close() {
    if (this.#closed) return;
    this.#ws.close();
    this.#onClosed({ code: 1000, reason: 'closed by client' });
  }

  #dispatch(message) {
    const d = message.d || {};
    if (message.op === OP_REQUEST_RESPONSE) {
      const entry = this.#pending.get(d.requestId);
      if (!entry) return;
      this.#pending.delete(d.requestId);
      const status = d.requestStatus || {};
      if (status.result === true) entry.resolve(d.responseData ?? {});
      else entry.reject(new ObsRequestError(entry.requestType, status.code, status.comment));
    } else if (message.op === OP_EVENT) {
      for (const fn of this.#handlers.get(d.eventType) ?? []) fn(d.eventData ?? {});
    }
  }

  #onClosed(event) {
    this.#closed = true;
    for (const { requestType, reject } of this.#pending.values()) {
      reject(new Error(`OBS request ${requestType}: the connection closed (${closeText(event)})`));
    }
    this.#pending.clear();
  }
}
