// Client side of the game pipe: the game plugin serves it, this server connects to it.
import net from 'node:net';
import { attachLines, sendLine } from './lines.js';

export const PIPE = process.env.CLAUDECHAT_PIPE || '\\\\.\\pipe\\ClaudeChat.v1';

// The error connectGame rejects with when the pipe cannot be opened: no pipe of that name (ENOENT) is
// GAME_NOT_FOUND; any other error (EACCES, EPERM, ...) is passed on as it is, with its reason.
export function openError(err, path) {
  if (err?.code !== 'ENOENT') return err;
  const e = new Error(`no game on ${path}: ${err.message}`);
  e.code = 'GAME_NOT_FOUND';
  return e;
}

// Resolves { send(object), close() } once connected; send returns false if the line could not be written.
// Rejects as openError says when the pipe cannot be opened.
export function connectGame({ path = PIPE, onLine, onClose } = {}) {
  return new Promise((resolve, reject) => {
    const socket = net.connect(path);
    let connected = false;
    socket.once('error', (err) => {
      if (connected) return; // after connect, the close event reports it
      reject(openError(err, path));
    });
    socket.once('connect', () => {
      connected = true;
      attachLines(
        socket,
        (o) => onLine?.(o),
        () => {},
      );
      socket.on('error', () => {});
      socket.once('close', () => onClose?.());
      resolve({
        send: (object) => sendLine(socket, object),
        close: () => socket.destroy(),
      });
    });
  });
}
