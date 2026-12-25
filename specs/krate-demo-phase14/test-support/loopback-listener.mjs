// Counts the connections made to a port on 127.0.0.1 (Phase 14 SC-006: a playlist reaches no listener).
//
// Started as a child process by apps/krate-demo/tests/narration-real/ffmpeg.real.test.ts. It lives here, outside
// apps/krate-demo/, by decision PD12: it is the one deliberate listener of the phase and is never shipped.
//
//   stdout, first line:       {"port":<n>}
//   stdin ends:               prints {"connections":<n>} and exits 0
//   60 s without that:        prints no count, says so on stderr and exits 1
//
// It closes every connection at once and never connects to anything itself.

import { createServer } from 'node:net';

const MAX_LIFETIME_MS = 60_000;

let connections = 0;

const server = createServer((socket) => {
  connections += 1;
  // A peer that resets the connection must not end the listener.
  socket.on('error', () => {});
  socket.destroy();
});

const lifetime = setTimeout(() => {
  process.stderr.write(`loopback-listener: stdin still open after ${MAX_LIFETIME_MS} ms, giving up\n`);
  process.exit(1);
}, MAX_LIFETIME_MS);

server.listen(0, '127.0.0.1', () => {
  process.stdout.write(`${JSON.stringify({ port: server.address().port })}\n`);

  process.stdin.on('end', () => {
    // One more turn of the event loop, so that a connection already waiting is counted.
    setImmediate(() => {
      clearTimeout(lifetime);
      server.close(() => {
        // No process.exit: the process ends by itself once stdout is written.
        process.stdout.write(`${JSON.stringify({ connections })}\n`);
      });
    });
  });
  process.stdin.resume();
});
