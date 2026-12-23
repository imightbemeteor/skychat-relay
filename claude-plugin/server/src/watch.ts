// Usage: node watch.ts [--once] <attach pipe name> <token>
// The pipe name is bare (SkyChat.watch.<hex>); watch adds the \\.\pipe\ prefix. A full path is used as is.
// A {"bye":true} line from the link server is attach-pipe protocol, not a watch event, and is never printed.
// Prints one JSON line per event from the link server, and nothing else on stdout. With --once the link
// server hands over one event of any kind; watch prints it and exits 0.
import net from 'node:net';
import { attachLines, sendLine } from './lines.ts';
import type { JsonObject, WatchEvent } from './protocol.ts';

const TERMINAL = new Set<unknown>([
  'game-closed',
  'refused',
  'replaced',
  'disconnected',
  'game-not-found',
  'not-the-game',
]);
const args = process.argv.slice(2);
const once = args[0] === '--once' ? (args.shift(), true) : false;
const [pipe, token] = args;
const PREFIX = '\\\\.\\pipe\\';

let finished = false;
function finish(code: number, socket?: net.Socket): void {
  if (finished) return;
  finished = true;
  process.exitCode = code;
  socket?.destroy();
}
const print = (event: WatchEvent | JsonObject) => process.stdout.write(JSON.stringify(event) + '\n');
const fail = (text: string, socket?: net.Socket) => {
  if (finished) return;
  print({ event: 'error', text });
  finish(1, socket);
};

if (!pipe || !token) {
  fail('usage: node watch.ts [--once] <attach pipe name> <token>');
} else {
  const socket = net.connect(pipe.startsWith(PREFIX) ? pipe : PREFIX + pipe);
  socket.on('error', (e) => fail(`cannot reach the link server: ${e.message}`, socket));
  socket.on('connect', () => {
    sendLine(socket, once ? { token, once: true } : { token });
    attachLines(
      socket,
      (obj) => {
        if (finished) return;
        if (obj.bye === true) return finish(0, socket); // the session disconnected
        print(obj);
        if (once || TERMINAL.has(obj.event)) finish(0, socket);
      },
      () => fail('the link server sent bad data', socket),
    );
  });
  socket.on('close', () => fail('the link server closed the connection', socket));
}
