// Client side of the game pipe: the game plugin serves it, this server connects to it.
import net from 'node:net';
import { attachLines, sendLine } from './lines.js';

export const PIPE = process.env.CLAUDECHAT_PIPE || '\\\\.\\pipe\\ClaudeChat.v1';

// Resolves { send(object), close() } once connected. Rejects with err.code 'GAME_NOT_FOUND' when no game serves the pipe.
export function connectGame({ path = PIPE, onLine, onClose } = {}) {
  return new Promise((resolve, reject) => {
    const socket = net.connect(path);
    let connected = false;
    socket.once('error', (err) => {
      if (connected) return; // after connect, the close event reports it
      const e = new Error(`no game on ${path}: ${err.message}`);
      e.code = 'GAME_NOT_FOUND';
      reject(e);
    });
    socket.once('connect', () => {
      connected = true;
      attachLines(socket, (o) => onLine?.(o), () => {});
      socket.on('error', () => {});
      socket.once('close', () => onClose?.());
      resolve({
        send: (object) => sendLine(socket, object),
        close: () => socket.destroy(),
      });
    });
  });
}
