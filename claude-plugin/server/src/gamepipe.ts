// Client side of the game pipe: the game plugin serves it, this server connects to it.
import net from 'node:net';
import { attachLines, sendLine } from './lines.ts';
import { codeOf, messageOf, type JsonObject, type ToGame } from './protocol.ts';

export interface GameConnection {
  send(object: ToGame): boolean; // false if the line could not be written
  close(): void;
}
export interface GameHandlers {
  onLine?: (line: JsonObject) => void;
  onClose?: () => void;
}

export const PIPE = process.env.CLAUDECHAT_PIPE || '\\\\.\\pipe\\ClaudeChat.v1';

// The error connectGame rejects with when the pipe cannot be opened: no pipe of that name (ENOENT) is
// GAME_NOT_FOUND; any other error (EACCES, EPERM, ...) is passed on as it is, with its reason.
export function openError(err: Error, path: string): Error {
  if (codeOf(err) !== 'ENOENT') return err;
  return Object.assign(new Error(`no game on ${path}: ${messageOf(err)}`), { code: 'GAME_NOT_FOUND' });
}

// Resolves once connected. Rejects as openError says when the pipe cannot be opened.
export function connectGame({
  path = PIPE,
  onLine,
  onClose,
}: GameHandlers & { path?: string } = {}): Promise<GameConnection> {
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
