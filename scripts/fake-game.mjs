// Stands in for Skyrim + devbench so the gamechat channel can be tried with the game closed.
// Serves the fake devbench on 127.0.0.1:8920 (FAKE_GAME_PORT overrides), prints what the server posts,
// and sends each line typed on stdin as a claudechat.message event.
// `/choose N` picks the Nth option of the last assistant line (sent as a choice). Closing stdin exits.
import readline from 'node:readline';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import { startFakeDevbench } from '../server/test/fake-devbench.js';

const port = Number(process.env.FAKE_GAME_PORT) || 8920;
const SILENCE_MS = 10_000;

const out = (line) => process.stdout.write(`${line}\n`);

let fake;
try {
  fake = await startFakeDevbench({ port });
} catch (e) {
  if (e.code === 'EADDRINUSE') {
    console.error(`Port ${port} is already in use. The real game (devbench) may be running; close it, or stop whatever holds the port.`);
  } else {
    console.error(`Cannot start the fake game: ${e.message}`);
  }
  process.exit(1);
}

let lastStatus = null;
let connected = false;
let lastBeat = 0;
let nextId = 1;
let accepted = null;
let options = [];

fake.setToolResult((args) => {
  lastBeat = Date.now();
  if (!connected) {
    connected = true;
    out('[session] connected');
  }
  // Like the plugin: the first server heard from is the accepted one.
  if (accepted === null) accepted = args.server;
  if (args.server !== accepted) return { accepted };
  if (args.role === 'status') {
    if (args.text !== lastStatus) {
      lastStatus = args.text;
      out(`[status] ${args.text}`);
    }
  } else if (args.role === 'assistant') {
    out(`[assistant] ${args.text}`);
    options = Array.isArray(args.options) ? args.options : [];
    if (options.length) out(`[options] ${options.map((o, i) => `${i + 1}) ${o}`).join(' | ')}`);
  }
  if (args.ackId !== undefined) out(`[ack] ${args.ackId}`);
  return { accepted };
});

const watchdog = setInterval(() => {
  if (connected && Date.now() - lastBeat > SILENCE_MS) {
    connected = false;
    accepted = null;
    lastStatus = null;
    out('[no session] no heartbeat for 10 s');
  }
}, 1000);

const rl = readline.createInterface({ input: process.stdin });
rl.on('line', (line) => {
  if (!line.trim()) return;
  const choose = /^\/choose\s+(\S+)\s*$/.exec(line.trim());
  if (choose) {
    const n = Number(choose[1]);
    if (!Number.isInteger(n) || n < 1 || n > options.length) {
      out(`[fake-game] no option ${choose[1]}`);
    } else {
      fake.emit('claudechat.message', { id: nextId++, text: options[n - 1], sentAt: Date.now(), choice: true });
    }
    return;
  }
  fake.emit('claudechat.message', { id: nextId++, text: line, sentAt: Date.now() });
});
rl.on('close', async () => {
  clearInterval(watchdog);
  await fake.close();
  process.exit(0);
});
