// The local pipe a session's `watch` script attaches to. One watcher at a time; the first line it sends
// must be {"token":"<token>"} (with "once":true for `watch --once`), anything else closes it without a reply.
import net from 'node:net';
import { randomBytes } from 'node:crypto';
import { attachLines, sendLine } from './lines.js';

// A {"bye":true} line from here is attach-pipe protocol, not a watch event: it tells watch to exit quietly
// (on disconnect, and to a watcher a newer one replaces). onAttach(write, { once }) returns detach().
// write(event) throws when the watcher is gone, so the relay does not count the event as delivered.
// Known gap: a watcher killed after write() returns but before the bytes arrive loses that one event.
export async function startAttach({ onAttach }) {
  const name = `ClaudeChat.watch.${randomBytes(6).toString('hex')}`;
  const path = `\\\\.\\pipe\\${name}`;
  const token = randomBytes(16).toString('hex');
  const sockets = new Set();
  let current = null; // { socket, detach }

  function release(entry) {
    if (current === entry) current = null;
    const detach = entry.detach;
    entry.detach = null;
    detach?.();
  }

  function sendBye(entry) {
    release(entry);
    sendLine(entry.socket, { bye: true });
    entry.socket.end();
  }

  function dropWatcher() {
    if (current) sendBye(current);
  }

  const server = net.createServer((socket) => {
    sockets.add(socket);
    socket.on('error', () => {});
    let entry = null;
    socket.on('close', () => {
      sockets.delete(socket);
      if (entry) release(entry);
    });
    attachLines(
      socket,
      (obj) => {
        if (entry) return; // lines after the token are ignored
        if (obj.token !== token) {
          socket.destroy();
          return;
        }
        if (current) sendBye(current);
        entry = { socket, detach: null };
        current = entry;
        const write = (event) => {
          if (socket.destroyed || !socket.writable) throw new Error('watcher is gone');
          sendLine(socket, event);
        };
        entry.detach = onAttach(write, { once: obj.once === true });
      },
      () => {},
    );
  });
  await new Promise((resolve, reject) => {
    server.once('error', reject);
    server.listen(path, resolve);
  });

  return {
    path,
    name, // the bare name: it and the token contain only [A-Za-z0-9.], so a shell needs no quoting
    token,
    dropWatcher,
    close() {
      for (const s of sockets) s.destroy();
      server.close();
    },
  };
}
