// Usage: node watch.js [--once] <attach pipe name> <token>
// The pipe name is bare (ClaudeChat.watch.<hex>); watch adds the \\.\pipe\ prefix. A full path is used as is.
// A {"bye":true} line from the link server is attach-pipe protocol, not a watch event, and is never printed.
// Prints one JSON line per event from the link server, and nothing else on stdout. With --once the link
// server hands over one event of any kind; watch prints it and exits 0.
import net from 'node:net';
import { attachLines, sendLine } from './lines.js';

const TERMINAL = new Set(['game-closed', 'refused', 'replaced', 'game-not-found', 'not-the-game']);
const args = process.argv.slice(2);
const once = args[0] === '--once' ? (args.shift(), true) : false;
const [pipe, token] = args;
const PREFIX = '\\\\.\\pipe\\';
const path = pipe && (pipe.startsWith(PREFIX) ? pipe : PREFIX + pipe);

let finished = false;
function finish(code, socket) {
  if (finished) return;
  finished = true;
  process.exitCode = code;
  socket?.destroy();
}
const print = (event) => process.stdout.write(JSON.stringify(event) + '\n');
const fail = (text, socket) => {
  if (finished) return;
  print({ event: 'error', text });
  finish(1, socket);
};

if (!pipe || !token) {
  fail('usage: node watch.js [--once] <attach pipe name> <token>');
} else {
  const socket = net.connect(path);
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
