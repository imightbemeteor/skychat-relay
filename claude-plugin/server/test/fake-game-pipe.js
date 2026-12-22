// A stand-in for the game plugin's pipe server, with the same gate rules the plugin's LinkGate has, and the
// same hello checks: protocol 1 and a string name (else the connection is closed as a bad line), cut to 60.
import net from 'node:net';
import { randomBytes } from 'node:crypto';
import { attachLines, sendLine } from '../src/lines.js';

const MAX_NAME = 60;

export async function startFakeGame({ path, confirm = true, pid = 1000 } = {}) {
  path ??= `\\\\.\\pipe\\ClaudeChat.test.${randomBytes(6).toString('hex')}`;
  const sockets = new Set();
  const posts = [];
  let allowed = null; // { socket, name }
  let pending = null; // { socket, name, replaces }
  let nextId = 1;

  const hello = (socket, state) => sendLine(socket, { type: 'hello', protocol: 1, state, gamePid: pid });
  const end = (socket) => socket.end();

  function admit(entry) {
    if (allowed) {
      hello(allowed.socket, 'replaced');
      end(allowed.socket);
    }
    allowed = { socket: entry.socket, name: entry.name };
    hello(entry.socket, 'allowed');
  }

  function onHello(socket, msg) {
    if (msg.protocol !== 1 || typeof msg.name !== 'string') return socket.destroy(); // a bad line
    if (allowed?.socket === socket) return; // a second hello from the allowed connection
    if (pending?.socket === socket) return;
    const name = msg.name.slice(0, MAX_NAME);
    if (!confirm) return admit({ socket, name });
    if (pending) {
      hello(pending.socket, 'refused');
      end(pending.socket);
    }
    pending = { socket, name, replaces: allowed ? allowed.name : '' };
    hello(socket, 'waiting');
  }

  function onObject(socket, msg) {
    if (msg.type === 'hello') onHello(socket, msg);
    else if (msg.type === 'post') {
      if (allowed?.socket === socket) posts.push(msg);
    } else if (msg.type === 'bye') end(socket);
  }

  const server = net.createServer((socket) => {
    sockets.add(socket);
    socket.on('error', () => {});
    socket.on('close', () => {
      sockets.delete(socket);
      if (allowed?.socket === socket) {
        allowed = null;
        if (pending) pending.replaces = ''; // nothing left to take over
      }
      if (pending?.socket === socket) pending = null;
    });
    attachLines(
      socket,
      (o) => onObject(socket, o),
      () => {},
    );
  });
  await new Promise((resolve, reject) => {
    server.once('error', reject);
    server.listen(path, resolve);
  });

  return {
    path,
    posts,
    pending: () => (pending ? { name: pending.name, replaces: pending.replaces } : null),
    allow() {
      if (!pending) return;
      const p = pending;
      pending = null;
      admit(p);
    },
    refuse() {
      if (!pending) return;
      const p = pending;
      pending = null;
      hello(p.socket, 'refused');
      end(p.socket);
    },
    emit(text, { choice } = {}) {
      const id = nextId++;
      if (allowed)
        sendLine(allowed.socket, {
          type: 'message',
          id,
          text,
          sentAt: Date.now(),
          ...(choice ? { choice: true } : {}),
        });
      return id;
    },
    connections: () => sockets.size,
    crash() {
      for (const s of sockets) s.destroy();
      server.close();
    },
    async close() {
      for (const s of sockets) {
        sendLine(s, { type: 'closing' });
        s.end();
      }
      await new Promise((r) => server.close(() => r()));
    },
  };
}
